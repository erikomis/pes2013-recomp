/*
 * ps3recomp game project -- entry point template.
 *
 * This is the runner. It boots a lifted title through the toolkit's PPU
 * scaffold: allocate the flat guest VM, load the PPU ELF named on the command
 * line, register the lifted function table and the HLE NID handlers, start a
 * frame clock, and dispatch the entry OPD.
 *
 * The scaffold does the work; nothing below reimplements it. ppu_load_elf,
 * ppu_recomp_register, ppu_hle_init, ppu_sysprx_register, ppu_fs_register,
 * lv2_init_syscalls and ppu_run all come from the toolkit, compiled into this
 * project from PS3RECOMP_DIR (see CMakeLists.txt). What is left here is the
 * part a port owns: which backend to present through, how the frame clock is
 * paced, and whatever diagnostics the title turns out to need.
 *
 * runtime/ppu/tests/boot_main.cpp in the toolkit is the same boot in its
 * fully-instrumented form -- crash filter, hang watchdog, guest-PC sampling
 * profiler. Read it when a boot goes wrong; copy from it what the title
 * needs. It is deliberately not what a fresh project starts with.
 *
 * The one part that IS duplicated from it is the frame clock below, because a
 * port is expected to change its pacing and a shared one would be the wrong
 * shape for that. It was copied faithfully, comments and all. If a pacing bug
 * is fixed in one of the two, look at the other.
 *
 * This builds on Windows, macOS and Linux. On Windows the PES 2013 port builds
 * with clang-cl and the Vulkan backend (tools/windows/build.ps1).
 */

/* The lifter's generated header, which declares ppu_context and the function
 * table. It comes first: everything below is written against that struct. */
#include <algorithm>
#ifndef _WIN32
#include <pthread.h>
#endif
#include <time.h>
#include "ppu_recomp.h"

/* The Win32 names -- Sleep, GetTickCount64, CreateThread, InterlockedIncrement,
 * VirtualAlloc, the scalar typedefs -- from one place. On Windows this is a
 * passthrough to <windows.h>; off Windows the toolkit's shim supplies the same
 * names over pthreads and mmap, so the call sites below are written once. */
#include "win32_compat.h"
#include "ps3emu/thread_name.h"   /* names host threads for top/ps */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/mman.h>   /* mmap: the guest arena, see alloc_guest_vm */
#endif

#if defined(__APPLE__)
#include <pthread.h>
#include <pthread/qos.h>
#include <CoreFoundation/CoreFoundation.h>   /* the main thread's run loop */
#endif

#ifdef _WIN32
/* timeBeginPeriod: <windows.h> arrives with WIN32_LEAN_AND_MEAN set, which
 * excludes the multimedia timer API, so it is asked for by name -- and after
 * windows.h, since timeapi.h uses UINT. No shim exists off Windows because
 * there is nothing to shim: the 15.6 ms default timer granularity this works
 * around is a Windows problem. */
#include <timeapi.h>
#endif

/* ---------------------------------------------------------------------------
 * What the scaffold gives this file
 * -----------------------------------------------------------------------*/
extern "C" {
uint32_t ppu_load_elf(const char* path);      /* ELF -> guest RAM, returns entry OPD */
void     ppu_recomp_register(void);           /* generated: lifted table -> address map */
void     ppu_hle_init(void);                  /* firmware import NID -> HLE handler */
void     ppu_sysprx_register(void);           /* boot-critical CRT (sys_initialize_tls, ...) */
void     ppu_fs_register(void);               /* cellFs over the real game directory */
void     lv2_init_syscalls(void);             /* the lv2 syscall table */

/* libs/system/cellGame.c: title id / category / version out of PARAM.SFO.
 * Without it cellGame answers cellGameBootCheck with the placeholder
 * 'BLES00000', and every /dev_hdd0/game/<title>_INSTALL path the title builds
 * from that id names a directory that cannot exist. */
void     cellGame_init_from_paramsfo(const char* sfo_path);
int      ppu_run(uint32_t entry_opd, uint32_t stack_top);

/* This project's own: load whatever real system PRX modules the title needs
 * into guest RAM and register their exports. stubs.cpp has the empty version
 * a game with no lifted PRX wants. */
void     ps3_load_prx_modules(void);

extern const char* ppu_vfs_root;              /* host dir the PS3 mount points map into */

/* The status the guest handed to sys_process_exit. A title that exits that way
 * never returns through ppu_run, so this is only read on the path where the
 * entry function unwound instead. */
extern int     g_sys_process_exit_called;
extern int32_t g_sys_process_exit_code;

/* Host-provided symbols the runtime and the HLE libraries link against. */
uint8_t* vm_base = nullptr;
extern uint32_t ppu_vm_size;                  /* ppu_loader.cpp: the OOB guard */

/* Guest-callback dispatch. g_ps3_guest_caller is the hook the HLE runtime
 * calls back into recompiled code through -- cellSysutil events and the GCM
 * vblank/flip handlers. ppu_guest_call does the OPD -> dispatch. */
typedef void (*ps3_guest_caller_fn)(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                    uint64_t, uint64_t, uint64_t, uint64_t);
extern ps3_guest_caller_fn g_ps3_guest_caller;
uint64_t ppu_guest_call(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                        uint64_t, uint64_t, uint64_t, uint64_t);

/* The GCM half of the frame clock. */
void     cellGcmTickVBlank(void);
void     cellGcmTickFlip(void);
int      cellGcm_take_flip_pending(void);
void     cellGcm_rsx_process_fifo(void);      /* drain get -> put */
unsigned cellGcm_flip_request_count(void);
}

/* ---------------------------------------------------------------------------
 * RSX present backend
 * -----------------------------------------------------------------------*/
/* Vulkan on Windows (built with -DPS3RECOMP_RSX_VULKAN=ON, as
 * tools/windows/build.ps1 does), D3D12 on Windows without it, Metal on Apple,
 * and the null backend's headless software path anywhere else. All of them
 * expose the same three entry points, so the frame clock below is
 * backend-agnostic. D3D12 does not run the shared register-file draw engine
 * this title needs (the screen stays black), so a Windows build without Vulkan
 * only boots. */
#if (defined(_WIN32) || defined(__ANDROID__)) && defined(PS3RECOMP_RSX_VULKAN)
extern "C" int  rsx_vulkan_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_vulkan_backend_present(void);
extern "C" int  rsx_vulkan_backend_pump_messages(void);
#  define rsx_backend_init    rsx_vulkan_backend_init
#  define rsx_backend_present rsx_vulkan_backend_present
#  define rsx_backend_pump    rsx_vulkan_backend_pump_messages
#  define RSX_BACKEND_NAME    "Vulkan"
/* The present in two halves (rsx_vulkan_backend.h): begin submits the copy of
 * the flipped surface and returns; finish waits for it and shows the frame. */
extern "C" void rsx_vulkan_backend_present_begin(void);
extern "C" void rsx_vulkan_backend_present_finish(void);
#  define PES_SPLIT_PRESENT 1
#elif defined(_WIN32)
extern "C" int  rsx_d3d12_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_d3d12_backend_present(void);
extern "C" int  rsx_d3d12_backend_pump_messages(void);
#  define rsx_backend_init    rsx_d3d12_backend_init
#  define rsx_backend_present rsx_d3d12_backend_present
#  define rsx_backend_pump    rsx_d3d12_backend_pump_messages
#  define RSX_BACKEND_NAME    "D3D12"
#elif defined(__APPLE__)
extern "C" int  rsx_metal_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_metal_backend_present(void);
extern "C" int  rsx_metal_backend_pump_messages(void);
#  define rsx_backend_init    rsx_metal_backend_init
#  define rsx_backend_present rsx_metal_backend_present
#  define rsx_backend_pump    rsx_metal_backend_pump_messages
#  define RSX_BACKEND_NAME    "Metal"
#else
extern "C" int  rsx_null_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_null_backend_present(void);
extern "C" int  rsx_null_backend_pump_messages(void);
#  define rsx_backend_init    rsx_null_backend_init
#  define rsx_backend_present rsx_null_backend_present
#  define rsx_backend_pump    rsx_null_backend_pump_messages
#  define RSX_BACKEND_NAME    "null (headless software)"
#endif

/* ---------------------------------------------------------------------------
 * Configuration
 * -----------------------------------------------------------------------*/
/* The flat VM must span every region the PS3 memory map uses, not just the
 * game image: sys_ppu_thread_create puts thread stacks at 0xD0000000, so a
 * smaller arena makes every spawned thread's stack access out of bounds. */
#define VM_SIZE       0x100010000ull   /* the full 32-bit guest space + a 64K guard */
#define STACK_TOP     0x0FF00000u      /* main-thread stack, below the 0x10000000 segment */
#define WINDOW_WIDTH  1280
#define WINDOW_HEIGHT 720

/* ---------------------------------------------------------------------------
 * Frame clock
 * -----------------------------------------------------------------------*/
/* On real hardware the RSX raises a vblank interrupt about 60 times a second
 * and that is what drives the game's frame loop. With no RSX it is synthesized
 * here: a host thread calls cellGcmTickVBlank/TickFlip, which invoke the
 * handlers the guest registered, and drains the GCM FIFO. Without this the
 * title initialises, registers its handlers and then waits forever.
 *
 * The ticks are driven off real elapsed time rather than off how long present()
 * took. A hidden or occluded window makes present block hard, and pacing the
 * ticks behind it paces the whole game behind it. */
static volatile LONG g_frames_presented = 0;

/* Frames handed to the backend at a guest FLIP boundary -- one per frame the
 * guest actually finished. The presents made before the guest's first flip, so
 * a fresh window is not left blank through a long boot, carry no guest frame
 * and are deliberately not counted. */
extern "C" unsigned ppu_boot_frames_presented(void)
{
    return (unsigned)g_frames_presented;
}

/* Monotonic microseconds. GetTickCount64 has only 1 ms steps, too coarse to pace a
 * 16.683 ms vblank or to see a frame that came 3 ms late. */
static unsigned long long mono_us(void)
{
#ifdef _WIN32
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (unsigned long long)(c.QuadPart / f.QuadPart) * 1000000ull +
           (unsigned long long)(c.QuadPart % f.QuadPart) * 1000000ull / (unsigned long long)f.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000ull + (unsigned long long)ts.tv_nsec / 1000u;
#endif
}

/* RSX_PACE_LOG=<seconds>: frame pacing, which an average frame rate hides. Each line
 * has the time between presents (median, 95th and 99th percentile, worst), how many
 * were late against 60 Hz (> 20 ms) and against 30 Hz (> 37 ms), and the worst time
 * the present call itself blocked this thread, which also drains the FIFO. */
static void pace_note(unsigned long long t0, unsigned long long t1)
{
    enum { CAP = 4096 };
    static long secs = -1;
    static unsigned iv[CAP];
    static unsigned n, worst_present;
    static unsigned long long last, window_start;
    if (secs < 0) { const char* e = getenv("RSX_PACE_LOG"); secs = e ? atol(e) : 0; }
    if (!secs) return;
    /* The title's display mode: +0x18 of the frame timer at [0x01B506A0], odd for the
     * scenes it paces at 30. One line per change, with the time and frames spent in it. */
    {
        static unsigned mode = ~0u, frames;
        static unsigned long long since;
        const unsigned char* g = vm_base + 0x01B506A0u;
        const unsigned obj = (unsigned)g[0] << 24 | (unsigned)g[1] << 16 | (unsigned)g[2] << 8 | g[3];
        const unsigned now = obj ? vm_base[obj + 0x1Bu] : 0;
        frames++;
        if (now != mode) {
            if (mode != ~0u)
                fprintf(stderr, "[pace] display mode %u -> %u after %.2f s, %u frames (%.1f fps)\n", mode, now,
                        (t1 - since) / 1e6, frames, frames * 1e6 / (double)(t1 - since));
            mode = now; frames = 0; since = t1;
        }
    }
    if (last && n < CAP) iv[n++] = (unsigned)(t1 - last);
    last = t1;
    if (t1 - t0 > worst_present) worst_present = (unsigned)(t1 - t0);
    if (!window_start) window_start = t1;
    if (t1 - window_start < (unsigned long long)secs * 1000000ull || !n) return;
    std::sort(iv, iv + n);
    unsigned late60 = 0, late30 = 0;
    for (unsigned i = 0; i < n; i++) { late60 += iv[i] > 20000u; late30 += iv[i] > 37000u; }
    fprintf(stderr, "[pace] %.1f fps | p50 %.1f p95 %.1f p99 %.1f max %.1f ms | >20ms %u >37ms %u | present max %.1f ms\n",
            n * 1000000.0 / (double)(t1 - window_start), iv[n / 2] / 1000.0, iv[n * 95 / 100] / 1000.0,
            iv[n * 99 / 100] / 1000.0, iv[n - 1] / 1000.0, late60, late30, worst_present / 1000.0);
    n = 0; worst_present = 0; window_start = t1;
}

/* PES_SPIKE_MS=<ms>: for every presented frame whose interval exceeds <ms>,
 * one line splitting that interval: time inside the FIFO drain (and its longest
 * single call), inside present, inside the window pump, and the rest, which is
 * this thread sleeping because the guest had not moved `put` or asked for a flip
 * yet (a CPU-side stall in the title). With wall-clock time, so a stall can be
 * lined up with the [fs] / [audio] lines around it. */
static unsigned long long s_spk_drain, s_spk_drain_max, s_spk_present, s_spk_pump, s_spk_calls;
static long s_spike_ms = -1;
static void drain_fifo(void)
{
    const unsigned long long t0 = mono_us();
    cellGcm_rsx_process_fifo();
    const unsigned long long d = mono_us() - t0;
    s_spk_drain += d;
    s_spk_calls++;
    if (d > s_spk_drain_max) s_spk_drain_max = d;
}
static void spike_note(unsigned long long t0, unsigned long long t1)
{
    static unsigned long long last;
    if (s_spike_ms < 0) { const char* e = getenv("PES_SPIKE_MS"); s_spike_ms = e ? atol(e) : 0; }
    if (s_spike_ms > 0 && last) {
        const unsigned long long iv = t1 - last;
        if (iv > (unsigned long long)s_spike_ms * 1000ull) {
            const unsigned long long present = s_spk_present + (t1 - t0);
            const unsigned long long busy = s_spk_drain + present + s_spk_pump;
            time_t now = time(nullptr);
            struct tm tmv;
#ifdef _WIN32
            localtime_s(&tmv, &now);
#else
            localtime_r(&now, &tmv);
#endif
            fprintf(stderr, "[spike] %02d:%02d:%02d frame %.1f ms = drain %.1f (%llu calls, max %.1f) + present %.1f + pump %.1f + waiting for the guest %.1f\n",
                    tmv.tm_hour, tmv.tm_min, tmv.tm_sec, iv / 1000.0, s_spk_drain / 1000.0, s_spk_calls,
                    s_spk_drain_max / 1000.0, present / 1000.0, s_spk_pump / 1000.0,
                    (iv > busy ? iv - busy : 0) / 1000.0);
        }
    }
    last = t1;
    s_spk_drain = s_spk_drain_max = s_spk_present = s_spk_pump = s_spk_calls = 0;
}

#ifdef PES_SPLIT_PRESENT
/* Vulkan: a guest flip starts its present and the frame clock goes on draining
 * the next frame's commands; the present is finished (waited for, shown) when
 * the next flip comes, or after 30 ms without one. The GPU then draws frame N while
 * this thread walks frame N+1, where a whole present used to wait for the GPU
 * on every flip -- most of the frame at a raised internal resolution.
 * Opt-in (PES_SPLIT_PRESENT=1): with it and VK_DRAW_BATCH_ASYNC on, kits broke
 * in about half the matches at 4K internal (see rsx_vulkan_backend.c). */
static int s_present_pending;
static unsigned long long s_present_begin_us;
static int split_present_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("PES_SPLIT_PRESENT"); on = e && e[0] == '1'; }
    return on;
}
static void present_finish_pending(void)
{
    if (!s_present_pending) return;
    s_present_pending = 0;
    const unsigned long long tp = mono_us();
    rsx_vulkan_backend_present_finish();
    s_spk_present += mono_us() - tp;
}
/* No flip for 30 ms (a load, a pause): show what is pending anyway. */
static void present_finish_stale(unsigned long long now)
{
    if (s_present_pending && now - s_present_begin_us >= 30000) present_finish_pending();
}
#else
static void present_finish_pending(void) {}
static void present_finish_stale(unsigned long long) {}
#endif

static void present_guest_frame(void)
{
    const unsigned long long t0 = mono_us();
#ifdef PES_SPLIT_PRESENT
    if (split_present_on()) {
        present_finish_pending();
        rsx_vulkan_backend_present_begin();
        s_present_pending = 1;
        s_present_begin_us = mono_us();
    } else
#endif
    rsx_backend_present();
    pace_note(t0, mono_us());
    spike_note(t0, mono_us());
    /* This thread increments and guest threads read, so interlocked rather
     * than a volatile ++, which on arm64 is neither atomic nor a fence. */
    InterlockedIncrement(&g_frames_presented);
}

/* ---------------------------------------------------------------------------
 * Quitting: window closed, SIGTERM, SIGINT, SIGHUP
 * -----------------------------------------------------------------------*/
/* The launcher (tools/host_window) closes its window by setting `closed` in
 * the control page and sending SIGTERM, and kills the game 3 s later if it is
 * still there. It always was: SDL (cellPad's game-controller init, cellAudio's
 * audio init) installs its own SIGINT/SIGTERM handlers whenever they are at
 * SIG_DFL, and those only post an SDL_QUIT event that nothing here reads, so
 * the signal did nothing. The window closing only stopped the frame clock's
 * FIFO drain, so the guest spun on its RSX fence ("GPU sit and spin timeout")
 * until the SIGKILL. Every session ended that way, with the stdout buffer
 * (the [cellFs]/[cellSaveData]/... printf lines) lost.
 *
 * PS3_CLEAN_EXIT (default 1; =0 restores the old behaviour): the handlers are installed here first (and SDL is told to
 * keep out), and a close, from the window or from a signal, ends the process
 * at once: wait for a save in progress (cellSaveData, at most 2 s), flush the
 * logs, _exit(0). exit() would run the C++ static destructors and the Metal
 * and SDL teardown under guest threads that are still running.
 *
 * PS3_EXIT_REQUEST_MS=<ms> (default 0, off): first deliver
 * CELL_SYSUTIL_REQUEST_EXITGAME to the title's sysutil callbacks, as the XMB's
 * "Quit Game" does, keep the RSX running, and give it that long to call
 * sys_process_exit itself before the process is ended anyway. */
#ifndef PS3_CLEAN_EXIT_DEFAULT
#define PS3_CLEAN_EXIT_DEFAULT 1
#endif
#ifndef _WIN32
#include <signal.h>
#include <unistd.h>
#include <time.h>
#else
#include <process.h>   /* _exit */
#endif
extern "C" void cellSysutilQueueEvent(int slot, uint32_t status, uint32_t param);
extern "C" int  cellSaveData_busy(void);
static int g_clean_exit = -1;            /* resolved in quit_install() */
#ifndef _WIN32
static int g_quit_pipe[2] = { -1, -1 };
static volatile int g_quit_started = 0;
#else
static volatile LONG g_quit_started = 0;
#endif

static bool clean_exit_on(void)
{
    if (g_clean_exit < 0) {
        const char* e = getenv("PS3_CLEAN_EXIT");
        g_clean_exit = e && *e ? (e[0] != '0') : PS3_CLEAN_EXIT_DEFAULT;
    }
    return g_clean_exit != 0;
}

static void quit_sleep_ms(int ms)
{
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, nullptr);
#endif
}

/* Runs once, on the quit thread. Never returns. */
static void quit_now(const char* why)
{
    fprintf(stderr, "[boot] quit (%s)\n", why);
    const char* req = getenv("PS3_EXIT_REQUEST_MS");
    const int req_ms = req ? atoi(req) : 0;
    if (req_ms > 0) {
        /* 0x0101 = CELL_SYSUTIL_REQUEST_EXITGAME; slots the title never
         * registered are skipped by cellSysutilCheckCallback. */
        for (int slot = 0; slot < 4; slot++) cellSysutilQueueEvent(slot, 0x0101, 0);
        fprintf(stderr, "[boot] quit: REQUEST_EXITGAME sent; %d ms for the title to exit\n", req_ms);
        for (int t = 0; t < req_ms; t += 10) quit_sleep_ms(10);
        fprintf(stderr, "[boot] quit: the title did not exit in %d ms\n", req_ms);
    }
    int waited = 0;
    while (cellSaveData_busy() && waited < 2000) { quit_sleep_ms(10); waited += 10; }
    if (waited)
        fprintf(stderr, "[boot] quit: waited %d ms for a save in progress%s\n", waited,
                cellSaveData_busy() ? " (still busy)" : "");
    fflush(stdout);
    fflush(stderr);
    _exit(0);
}

#ifndef _WIN32
static void* quit_thread(void*)
{
    for (;;) {
        unsigned char c = 0;
        const ssize_t n = read(g_quit_pipe[0], &c, 1);
        if (n == 1) {
            const char* why = c == SIGTERM ? "SIGTERM" : c == SIGINT ? "SIGINT"
                            : c == SIGHUP ? "SIGHUP" : "window closed";
            quit_now(why);
        }
        if (n == 0) return nullptr;
    }
}

static void quit_signal(int sig)
{
    const unsigned char c = (unsigned char)sig;
    const ssize_t r = write(g_quit_pipe[1], &c, 1);   /* async-signal-safe */
    (void)r;
}

/* From the frame clock: the window is gone. */
static void quit_request_window_closed(void)
{
    if (g_quit_started) return;
    g_quit_started = 1;
    const unsigned char c = 0;
    const ssize_t r = write(g_quit_pipe[1], &c, 1);
    (void)r;
}

/* Before anything initialises SDL. */
static void quit_install(void)
{
    if (!clean_exit_on()) return;
    if (pipe(g_quit_pipe) != 0) { g_clean_exit = 0; return; }
    setenv("SDL_NO_SIGNAL_HANDLERS", "1", 0);
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &attr, quit_thread, nullptr) != 0) {
        pthread_attr_destroy(&attr);
        g_clean_exit = 0;
        return;
    }
    pthread_attr_destroy(&attr);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = quit_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
}
#else
/* Windows: the window closing (the Vulkan backend's pump reports it) and
 * Ctrl+C / Ctrl+Break / closing the console end the process the same way, on
 * a thread of their own so the frame clock is not held while a save finishes.
 * Before this the window closing only stopped the FIFO drain and the title kept
 * running, invisible, until it was killed. */
static DWORD WINAPI quit_thread_win(LPVOID why)
{
    quit_now((const char*)why);
    return 0;
}

static void quit_request_window_closed(void)
{
    if (!clean_exit_on() || InterlockedExchange(&g_quit_started, 1)) return;
    HANDLE t = CreateThread(NULL, 0, quit_thread_win, (LPVOID)"window closed", 0, NULL);
    if (t) CloseHandle(t);
    else quit_now("window closed");
}

static BOOL WINAPI quit_console(DWORD type)
{
    if (InterlockedExchange(&g_quit_started, 1)) return TRUE;
    quit_now(type == CTRL_C_EVENT ? "Ctrl+C" : type == CTRL_BREAK_EVENT ? "Ctrl+Break"
                                             : "console closed");
    return TRUE;
}

static void quit_install(void)
{
    if (!clean_exit_on()) return;
    SetConsoleCtrlHandler(quit_console, TRUE);
}
#endif

/* The frame clock sleeps on this between passes; an SPU storing the RSX `put` rings
 * it (g_gcm_put_doorbell) so the drain runs within microseconds of the move instead
 * of up to a pass later. Everything still runs on this thread. */
extern "C" void (*g_gcm_put_doorbell)(void);
#ifdef _WIN32
static SRWLOCK            s_db_mtx = SRWLOCK_INIT;
static CONDITION_VARIABLE s_db_cv  = CONDITION_VARIABLE_INIT;
static int s_db_rung = 0;
static void put_doorbell(void)
{
    AcquireSRWLockExclusive(&s_db_mtx);
    s_db_rung = 1;
    WakeConditionVariable(&s_db_cv);
    ReleaseSRWLockExclusive(&s_db_mtx);
}
/* timeBeginPeriod(1) below makes a 1 ms wait about 1 ms; a shorter one waits
 * that millisecond too, unless the doorbell rings first. */
static void frame_clock_wait(int us)
{
    AcquireSRWLockExclusive(&s_db_mtx);
    if (!s_db_rung) {
        const DWORD ms = (DWORD)((us + 999) / 1000);
        SleepConditionVariableSRW(&s_db_cv, &s_db_mtx, ms ? ms : 1, 0);
    }
    s_db_rung = 0;
    ReleaseSRWLockExclusive(&s_db_mtx);
}
#else
static pthread_mutex_t s_db_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  s_db_cv  = PTHREAD_COND_INITIALIZER;
static int s_db_rung = 0;
static void put_doorbell(void)
{
    pthread_mutex_lock(&s_db_mtx);
    s_db_rung = 1;
    pthread_cond_signal(&s_db_cv);
    pthread_mutex_unlock(&s_db_mtx);
}
static void frame_clock_wait(int us)
{
    pthread_mutex_lock(&s_db_mtx);
    if (!s_db_rung) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += (long)us * 1000;
        ts.tv_sec += ts.tv_nsec / 1000000000L;
        ts.tv_nsec %= 1000000000L;
        pthread_cond_timedwait(&s_db_cv, &s_db_mtx, &ts);
    }
    s_db_rung = 0;
    pthread_mutex_unlock(&s_db_mtx);
}
#endif

static DWORD WINAPI frame_clock(LPVOID)
{
    ps3_thread_name("rsx clock");
    const char* title = getenv("PS3_TITLE");
    if (!title || !*title) title = "ps3recomp";

    int rsx_ok = (rsx_backend_init(WINDOW_WIDTH, WINDOW_HEIGHT, title) == 0);
    fprintf(stderr, "[rsx] %s backend init %s\n", RSX_BACKEND_NAME,
            rsx_ok ? "OK -- window open" : "FAILED");

    /* PS3_FRAMECLOCK_US: the sleep between passes. The title fences every render pass
     * on a label the drain writes, and it moves `put` from the PPU too, which rings no
     * doorbell, so this is added to each of those waits. A pass with nothing to do is
     * cheap. */
    int clock_us = 1000;
    { const char* e = getenv("PS3_FRAMECLOCK_US"); if (e && atoi(e) > 0) clock_us = atoi(e); }
    /* PS3_VBLANK_US: 59.94 Hz, as the console and a 60 Hz display. The whole 16 ms this
     * used to be is 62.5 Hz, which runs the title 4% fast and drifts against the display:
     * a repeated or dropped frame about every half second. */
    unsigned long long vblank_us = 16683;
    { const char* e = getenv("PS3_VBLANK_US"); if (e && atoi(e) > 0) vblank_us = (unsigned)atoi(e); }
    unsigned long long next_tick = mono_us(), last_pump = 0;
    /* PES_TEST_CLOCK_STALL=<s>:<ms> or <ms>@<file>: a test, not an option.
     * Once, <s> seconds after the window opens or as soon as <file> exists,
     * this thread stops for <ms>, as it does when a present or the window
     * pump is held up by the system. The title keeps writing commands
     * meanwhile when it is loading, which is what the ring recycle has to
     * survive. */
    unsigned long long stall_at = 0, stall_us = 0;
    static char stall_file[1024];
    { const char* e = getenv("PES_TEST_CLOCK_STALL");
      unsigned s = 0, ms = 0;
      if (e && sscanf(e, "%u@%1023s", &ms, stall_file) == 2 && ms) {
          stall_at = ~0ull;
          stall_us = (unsigned long long)ms * 1000ull;
      } else if (e && sscanf(e, "%u:%u", &s, &ms) == 2 && ms) {
          stall_file[0] = 0;
          stall_at = next_tick + (unsigned long long)s * 1000000ull;
          stall_us = (unsigned long long)ms * 1000ull;
      } }

    for (;;) {
        frame_clock_wait(clock_us);
        if (stall_us && stall_file[0] && stall_at == ~0ull) {
            FILE* f = fopen(stall_file, "rb");
            if (f) { fclose(f); stall_at = 0; }
        }
        if (stall_us && mono_us() >= stall_at) {
            fprintf(stderr, "[test] frame clock stopped for %llu ms (PES_TEST_CLOCK_STALL)\n", stall_us / 1000ull);
            const unsigned long long until = mono_us() + stall_us;
            while (mono_us() < until) frame_clock_wait(1000);
            stall_us = 0;
        }
        const unsigned long long now = mono_us();

        int fired = 0;
        while ((long long)(now - next_tick) >= 0 && fired < 240) {
            cellGcmTickVBlank();
            cellGcmTickFlip();
            /* Present a pending flip BEFORE draining any further. The flip
             * fires at a get==put frame boundary on the guest thread, so the
             * batch held right now is exactly the completed frame; presenting
             * after the drain races the guest's next-frame writes and shows a
             * mixed one. */
            if (rsx_ok && cellGcm_take_flip_pending())
                present_guest_frame();
            /* Drain the FIFO every tick. This is what writes the RSX sync-fence
             * labels the game's per-frame logic blocks on, so it has to keep
             * advancing at 60 Hz even while present() throttles. */
            if (rsx_ok) drain_fifo();
            next_tick += vblank_us;
            fired++;
        }
        if (fired >= 240) next_tick = now;   /* fell too far behind -- resync */

        /* Drain at the outer cadence too, not only on the tick: titles fence every
         * render pass on a label the drain writes, and one wave of those at 16 ms
         * apiece paces the guest into single-figure frame rates. The real RSX writes
         * them in microseconds. */
        if (rsx_ok) {
            if (cellGcm_take_flip_pending())
                present_guest_frame();
            drain_fifo();

            /* Window events at most every 4 ms: a windowed pump is a dispatch_sync to
             * the main thread, and this loop runs far more often than that. */
            const int pump_due = now - last_pump >= 4000;
            if (pump_due) {
                last_pump = now;
                present_finish_stale(now);
                const unsigned long long tp = mono_us();
                const int pumped = rsx_backend_pump();
                s_spk_pump += mono_us() - tp;
                if (pumped != 0) {
                    rsx_ok = 0;              /* window closed */
                    quit_request_window_closed();
                    continue;
                }
            }
            /* Present a flip the drain just reached. Before the first flip present
             * at the pump's cadence, so the window is not blank during boot. */
            if (cellGcm_take_flip_pending())
                present_guest_frame();
            else if (pump_due && cellGcm_flip_request_count() == 0) {
                const unsigned long long tp = mono_us();
                rsx_backend_present();
                s_spk_present += mono_us() - tp;
            }
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * VFS root
 * -----------------------------------------------------------------------*/
/* Derive the directory holding PS3_GAME from the EBOOT path
 * <root>/PS3_GAME/USRDIR/EBOOT.elf -> <root>. $PS3_VFS_ROOT overrides. */
static char s_vfs_root[1024];

static void derive_vfs_root(const char* eboot)
{
    const char* env = getenv("PS3_VFS_ROOT");
    if (env && *env) { ppu_vfs_root = env; return; }

    strncpy(s_vfs_root, eboot, sizeof s_vfs_root - 1);
    for (char* p = s_vfs_root; *p; p++) if (*p == '\\') *p = '/';
    /* strip EBOOT.elf, USRDIR and PS3_GAME */
    for (int i = 0; i < 3; i++) { char* s = strrchr(s_vfs_root, '/'); if (s) *s = 0; }
    if (!s_vfs_root[0]) strcpy(s_vfs_root, ".");
    ppu_vfs_root = s_vfs_root;
}

/* ---------------------------------------------------------------------------
 * Guest VM
 * -----------------------------------------------------------------------*/
#ifdef _WIN32
/* Demand-paging for the flat VM: reserve the whole 4 GB guest space, which
 * costs no commit, and commit each 64 KB page on first access. Every 32-bit
 * guest offset is then valid, so a garbage guest pointer reads zero instead of
 * killing the process. Faults outside the arena fall through untouched. */
static LONG WINAPI vm_commit_veh(EXCEPTION_POINTERS* ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        ULONG_PTR fault = ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t base  = (uintptr_t)vm_base;
        if (vm_base && fault >= base && fault < base + VM_SIZE) {
            void* page = (void*)(fault & ~(uintptr_t)0xFFFF);
            if (VirtualAlloc(page, 0x10000, MEM_COMMIT, PAGE_READWRITE))
                return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

static bool alloc_guest_vm(void)
{
#ifdef _WIN32
    AddVectoredExceptionHandler(1, vm_commit_veh);
    vm_base = (uint8_t*)VirtualAlloc(NULL, VM_SIZE, MEM_RESERVE, PAGE_READWRITE);
    ppu_vm_size = 0;              /* the whole space is backed; no OOB guard needed */
#else
    /* No vectored exception handlers off Windows, so the arena is mapped up
     * front and lazily backed by the OS: only pages the title touches cost
     * anything. It stops below the 0xE0000000 mark, so ppu_vm_size arms the
     * loader's bounds check for what is left.
     *
     * mmap, not calloc: vm_commit() hands vm_base + addr to mprotect, which
     * takes page-aligned addresses only. glibc serves an allocation this big
     * from its own mmap chunk and returns a pointer 16 bytes past the page
     * start, so every commit failed with EINVAL and sys_memory_allocate
     * answered ENOMEM to every call. mmap's base is page-aligned and zeroed. */
    void* p = mmap(NULL, 0xE0000000u, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    vm_base = (p == MAP_FAILED) ? nullptr : (uint8_t*)p;
    ppu_vm_size = 0xE0000000u;
#endif
    return vm_base != nullptr;
}

/* ---------------------------------------------------------------------------
 * Main
 * -----------------------------------------------------------------------*/
static void harness_guest_caller(uint32_t opd, uint64_t a0, uint64_t a1,
                                 uint64_t a2, uint64_t a3, uint64_t a4,
                                 uint64_t a5, uint64_t a6, uint64_t a7)
{
    ppu_guest_call(opd, a0, a1, a2, a3, a4, a5, a6, a7);
}

/* 60 fps everywhere. The title keeps a display mode per scene and a table of the
 * present interval each one uses, at 0x01940730: {5, 2, 5, 2}, where 5 is every vblank
 * (60 fps) and 2 is every second one (30 fps, replays and cutscenes). Its logic runs at
 * 60 steps a second in both: the main loop (func_00457330) does as many steps per drawn
 * frame as the interval's divisor (func_00E7816C). With 5 in all four entries a 30 fps
 * scene does one step per frame and draws each, so it keeps its speed and draws twice as
 * often. PES_FPS60=0 leaves the title's table alone.
 *
 * PES_FPS=30 is the other way round, for a device that cannot hold 60: 2 in all four
 * entries, so matches draw every second vblank and do two steps per drawn frame, as the
 * title's replays already do. Below 60 the game then keeps its speed (and the commentary
 * and crowd their sync) instead of slowing down with the frame rate. PES_FPS=60 is the
 * default above, PES_FPS=title the same as PES_FPS60=0. */
static void fps60_table(void)
{
    const char* f = getenv("PES_FPS");
    const char* e = getenv("PES_FPS60");
    const bool fps30 = f && strcmp(f, "30") == 0;
    if (f && strcmp(f, "title") == 0) return;
    if (!fps30 && e && e[0] == '0') return;
    static const unsigned char want[16] = { 0,0,0,5, 0,0,0,2, 0,0,0,5, 0,0,0,2 };
    unsigned char* t = vm_base + 0x01940730u;
    if (memcmp(t, want, sizeof want) != 0) {
        fprintf(stderr, "[fps60] the mode table is not the 01.04 one; left alone\n");
        return;
    }
    if (fps30) {
        t[3] = t[7] = t[11] = t[15] = 2;
        printf("[fps60] every scene at 30 fps, two steps per frame (PES_FPS=30)\n");
        return;
    }
    t[7] = 5;
    t[15] = 5;
    printf("[fps60] 30 fps scenes drawn at 60 (PES_FPS60=0 for the title's own pacing)\n");
}

#ifdef __ANDROID__
/* SDLActivity enters libmain.so through SDL_main (C linkage). pes_android.cpp
 * makes the folders, the log and the environment tools/run.sh makes elsewhere,
 * and hands back the argv run.sh would pass. */
extern "C" int SDL_main(int argc, char** argv);
void pes_android_setup(int* argc, char*** argv);
#define main SDL_main
#endif

int main(int argc, char** argv)
{
#ifdef __ANDROID__
    pes_android_setup(&argc, &argv);
#endif
#ifdef __APPLE__
    /* A game, not background work: new threads inherit this. By default macOS lets a
     * thread that is not saturating a core drift to the efficiency cores and low clocks,
     * which here took one frame's RSX work from about 10 ms to about 24 ms, and the frame
     * from 60 fps to 30. PS3_QOS=0 leaves the default. */
    if (!getenv("PS3_QOS") || getenv("PS3_QOS")[0] != '0')
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    if (argc < 2) {
        printf("usage: %s <PPU ELF>\n", argv[0]);
        return 2;
    }

#ifdef _WIN32
#pragma comment(lib, "winmm.lib")
    /* 1 ms timer resolution. The default granularity is about 15.6 ms, which
     * inflates every shorter wait the title makes and throttles the whole
     * thing. POSIX timers are already fine-grained. */
    timeBeginPeriod(1);
    setvbuf(stdout, NULL, _IONBF, 0);   /* unbuffered: do not lose prints on a kill */
#endif

    quit_install();   /* before anything starts SDL, which takes SIGINT/SIGTERM */
    printf("=== ps3recomp game runner ===\n");

    if (!alloc_guest_vm()) {
        fprintf(stderr, "ERROR: could not allocate the guest address space\n");
        return 1;
    }

    uint32_t entry = ppu_load_elf(argv[1]);
    if (!entry) {
        fprintf(stderr, "ERROR: could not load %s\n", argv[1]);
        return 1;
    }

    fps60_table();

    derive_vfs_root(argv[1]);
    printf("[boot] VFS root: %s\n", ppu_vfs_root);

    /* Tell cellGame who we are before the guest can ask. Two candidates: the
     * disc's own copy under the mounted image, then the one staged beside the
     * ELF. PES 2013 builds "%s_INSTALL"/"%s_DOWNLOAD" from the id it reads
     * back out of cellGameBootCheck, so a placeholder id sends it looking for
     * a game-data directory that can never be there. */
    {
        static const char* const cand[] = { "/PS3_GAME/PARAM.SFO", "/game/PARAM.SFO" };
        char sfo[1024];
        for (unsigned i = 0; i < sizeof cand / sizeof cand[0]; i++) {
            snprintf(sfo, sizeof sfo, "%s%s", ppu_vfs_root, cand[i]);
            FILE* f = fopen(sfo, "rb");
            if (!f) continue;
            fclose(f);
            cellGame_init_from_paramsfo(sfo);
            break;
        }
    }

    ppu_recomp_register();   /* lifted function table -> address map */
    ps3_load_prx_modules();  /* this game's lifted system PRX, if it has any */
    ppu_hle_init();          /* firmware import NID -> HLE handlers */
    ppu_sysprx_register();   /* boot-critical CRT */
    ppu_fs_register();       /* cellFs over the game directory */
    lv2_init_syscalls();     /* the lv2 syscall table */
#ifdef _WIN32
    /* PS3_SAMPLE=<ms>: the toolkit's guest-PC sampler (runtime/ppu/ppu_loader.cpp),
     * a periodic report of where every guest thread is, for a boot that stalls. */
    { extern void ps3_sampler_start(void); ps3_sampler_start(); }
#endif

    /* Install the guest-callback hook, then start the frame clock. It no-ops
     * until the title registers its vblank and flip handlers during init. */
    g_ps3_guest_caller = harness_guest_caller;
    if (!getenv("GCM_PUT_DOORBELL") || getenv("GCM_PUT_DOORBELL")[0] != '0')
        g_gcm_put_doorbell = put_doorbell;
    CreateThread(NULL, 4u * 1024 * 1024, frame_clock, NULL, 0, NULL);

    printf("\n[boot] dispatching entry OPD 0x%08X (stack top 0x%08X)\n\n",
           entry, STACK_TOP);

    int rc;
#if defined(__APPLE__)
    /* The Metal backend pumps the window's events with dispatch_sync onto the
     * main queue. With the guest on the main thread nothing ever services
     * that queue, so the frame clock blocks in its first event pump, the FIFO
     * never drains, and the guest spins for ever waiting for get to reach its
     * put (the first boot died exactly there: "GCM control spin", get stuck
     * at 0). The guest runs on its own thread instead (256 MB host stack,
     * like every other guest thread) and the main thread turns the run loop.
     * Same fix as the Deadpool, Resistance 2 and inFAMOUS 2 ports. */
    {
        struct boot_args { uint32_t entry; uint32_t stack_top; int rc; volatile int done; };
        static boot_args ba;
        ba.entry = entry; ba.stack_top = STACK_TOP; ba.rc = 0; ba.done = 0;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 256u * 1024u * 1024u);
        pthread_t th;
        auto body = [](void* a) -> void* {
            boot_args* b = (boot_args*)a;
            b->rc = ppu_run(b->entry, b->stack_top);
            __atomic_store_n(&b->done, 1, __ATOMIC_RELEASE);
            CFRunLoopStop(CFRunLoopGetMain());
            return nullptr;
        };
        if (pthread_create(&th, &attr, body, &ba) != 0) {
            fprintf(stderr, "[boot] could not start the guest thread\n");
            return 1;
        }
        pthread_attr_destroy(&attr);
        while (!__atomic_load_n(&ba.done, __ATOMIC_ACQUIRE))
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        pthread_join(th, nullptr);
        rc = ba.rc;
    }
#elif defined(_WIN32)
    /* The guest's main thread runs lifted code, which recurses on the host
     * stack as deep as the guest does: the process's 1 MB main stack is far too
     * small. Its own thread, with the 256 MB reservation every other guest
     * thread gets (sys_ppu_thread.c), committed only as it is used. */
    {
        struct boot_args { uint32_t entry; uint32_t stack_top; int rc; };
        static boot_args ba;
        ba.entry = entry; ba.stack_top = STACK_TOP; ba.rc = 0;
        auto body = [](LPVOID a) -> DWORD {
            boot_args* b = (boot_args*)a;
            b->rc = ppu_run(b->entry, b->stack_top);
            return 0;
        };
        HANDLE th = CreateThread(NULL, 256u * 1024u * 1024u, body, &ba,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
        if (!th) {
            fprintf(stderr, "[boot] could not start the guest thread (error %lu)\n", GetLastError());
            return 1;
        }
        WaitForSingleObject(th, INFINITE);
        CloseHandle(th);
        rc = ba.rc;
    }
#elif defined(__ANDROID__)
    /* SDL_main runs on a Java thread with a small stack; lifted code recurses
     * on the host stack as deep as the guest does. Its own thread, with the
     * 256 MB every other guest thread gets (mapped, committed as used). */
    {
        struct boot_args { uint32_t entry; uint32_t stack_top; int rc; };
        static boot_args ba;
        ba.entry = entry; ba.stack_top = STACK_TOP; ba.rc = 0;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 256u * 1024u * 1024u);
        pthread_t th;
        auto body = [](void* a) -> void* {
            ps3_thread_name("ppu boot");
            boot_args* b = (boot_args*)a;
            b->rc = ppu_run(b->entry, b->stack_top);
            return nullptr;
        };
        if (pthread_create(&th, &attr, body, &ba) != 0) {
            fprintf(stderr, "[boot] could not start the guest thread\n");
            return 1;
        }
        pthread_attr_destroy(&attr);
        pthread_join(th, nullptr);
        rc = ba.rc;
    }
#else
    rc = ppu_run(entry, STACK_TOP);
#endif
    printf("\n[boot] ppu_run returned %d (entry function unwound)\n", rc);

    /* A title that called sys_process_exit never reaches this line: that path
     * ends in the host exit(). Getting here means the entry function returned
     * instead, so hand back the status the guest published if it published
     * one. Returning a hardcoded 0 would report success for a run that never
     * got anywhere. */
    return g_sys_process_exit_called ? (int)g_sys_process_exit_code : 0;
}
