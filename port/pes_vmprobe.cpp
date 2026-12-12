/*
 * PES_VMPROBE=<seconds>: the guest arena's real footprint, sampled while the
 * game runs. This is the measurement docs/PORTES_ANDROID_SWITCH.md §5.1 asks
 * for before any mobile backend is written: how much of the 3.5 GiB flat arena
 * the title actually touches, how much it touches at once, and the highest
 * address it ever reaches. Those three numbers decide the RSS budget on
 * Android and whether the arena fits in the Switch's committed memory.
 *
 * The arena is one anonymous MAP_NORESERVE mapping (port/main.cpp,
 * alloc_guest_vm), so a page is resident exactly when the title touched it.
 * mincore() reports that per host page without faulting anything in. The probe
 * keeps a cumulative map on top of the instantaneous one, because the worst
 * case for memory is the peak while the worst case for address span is the
 * union over a whole session.
 *
 * Output, once per sample:
 *
 *   [vmp] t=245s now=431.2MB ever=512.6MB low=0x00010000 high=0xDF3FC000
 *         span=3571.9MB main=388.1MB rsx=24.2MB inject=3.1MB spu=0.4MB
 *         heap=81.3MB audio=1.2MB sysvm=9.0MB stack=0.9MB other=0.1MB page=16384 scan=11ms
 *
 *   now   resident right now              ever  touched at some point
 *   low/high  the lowest/highest address ever touched, span = high - low
 *   main/rsx/stack  the "ever" bytes by region of the PS3 map
 *   inject  the GCM window at 0x20000000   spu  the raw SPU windows at 0x30000000
 *   heap    VM_HLE_HEAP_BASE, 128 MB       audio  VM_AUDIO_BASE, 16 MB
 *   sysvm   VM_SYS_VM_BASE, 256 MB         other  anything else in the arena
 *
 * PES_VMPROBE_OUT=<file> appends the same lines to a file, so the last one
 * survives a kill. Off unless PES_VMPROBE is set; nothing else uses it.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <sys/mman.h>
#include <unistd.h>
#endif

extern "C" uint8_t* vm_base;

namespace {

/* The mapped arena. port/main.cpp maps 0xE0000000 bytes on POSIX and reserves
 * VM_SIZE on Windows; the guest itself never uses anything above 0xE0000000. */
constexpr size_t   kArena     = 0xE0000000u;
constexpr uint32_t kMainEnd   = 0x10000000u;   /* 256 MB main memory */
constexpr uint32_t kRsxEnd    = 0x20000000u;   /* 256 MB RSX */
constexpr uint32_t kInjectEnd = 0x21000000u;   /* GCM window, 16 MB at 0x20000000 */
constexpr uint32_t kSpuBase   = 0x30000000u;   /* 6 raw SPU windows of 256 KB */
constexpr uint32_t kSpuEnd    = 0x30200000u;
constexpr uint32_t kHeapBase  = 0x50000000u;   /* VM_HLE_HEAP_BASE, 128 MB */
constexpr uint32_t kHeapEnd   = 0x58000000u;
constexpr uint32_t kAudioEnd  = 0x59000000u;   /* VM_AUDIO_BASE + 16 MB */
constexpr uint32_t kSysVmEnd  = 0x70000000u;   /* VM_SYS_VM_BASE + 256 MB */
constexpr uint32_t kStackBase = 0xD0000000u;   /* VM_STACK_BASE */

FILE* g_out = nullptr;

void emit(const char* line)
{
    fputs(line, stderr);
    fflush(stderr);
    if (g_out) {
        fputs(line, g_out);
        fflush(g_out);
    }
}

void* loop(void*)
{
    const char* secs = getenv("PES_VMPROBE");
    const int period = (secs && atoi(secs) > 0) ? atoi(secs) : 10;

    long page = 0;
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    page = (long)si.dwPageSize;
#else
    page = sysconf(_SC_PAGESIZE);
#endif
    if (page <= 0) page = 4096;

    const size_t pages = kArena / (size_t)page;
    std::vector<unsigned char> live(pages, 0);
    std::vector<unsigned char> ever(pages, 0);

    const auto t0 = std::chrono::steady_clock::now();
    auto next = t0 + std::chrono::seconds(period);
    bool header = false;

    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if (!vm_base) continue;                 /* alloc_guest_vm() not done */
        if (std::chrono::steady_clock::now() < next) continue;
        next += std::chrono::seconds(period);

        if (!header) {
            /* Darwin splits the 3.5 GiB NORESERVE mapping into 128 MB vmmap
             * regions, so a reader cannot find "the arena" by size alone;
             * print where it actually landed. */
            char msg[192];
            snprintf(msg, sizeof msg,
                     "[vmp] arena host base=0x%llx size=%.1fMB page=%ld\n",
                     (unsigned long long)(uintptr_t)vm_base,
                     (double)kArena / (1024.0 * 1024.0), page);
            emit(msg);
            header = true;
        }

        const auto scan0 = std::chrono::steady_clock::now();
#ifdef _WIN32
        for (size_t i = 0; i < pages; i++) {
            MEMORY_BASIC_INFORMATION mbi;
            live[i] = VirtualQuery(vm_base + i * (size_t)page, &mbi, sizeof mbi) &&
                      mbi.State == MEM_COMMIT;
        }
#else
        #if defined(__APPLE__)
        if (mincore((void*)vm_base, kArena, (char*)live.data()) != 0) {
#else   /* Linux/Android: unsigned char* */
        if (mincore((void*)vm_base, kArena, (unsigned char*)live.data()) != 0) {
#endif
            char msg[192];
            snprintf(msg, sizeof msg, "[vmp] mincore failed: %s\n", strerror(errno));
            emit(msg);
            return nullptr;
        }
        for (size_t i = 0; i < pages; i++) live[i] &= 1;
#endif
        const long scan_ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - scan0).count();

        size_t now = 0, ev = 0, main_b = 0, rsx_b = 0, stack_b = 0, other_b = 0;
        size_t heap_b = 0, audio_b = 0, sysvm_b = 0, spu_b = 0, inject_b = 0;
        long long low = -1, high = -1;
        for (size_t i = 0; i < pages; i++) {
            const size_t addr = i * (size_t)page;
            if (live[i]) {
                now++;
                ever[i] = 1;
            }
            if (!ever[i]) continue;
            ev++;
            if (low < 0) low = (long long)addr;
            high = (long long)addr;
            if (addr < kMainEnd)           main_b++;
            else if (addr < kRsxEnd)       rsx_b++;
            else if (addr < kInjectEnd)    inject_b++;
            else if (addr >= kSpuBase && addr < kSpuEnd) spu_b++;
            else if (addr >= kHeapBase && addr < kHeapEnd) heap_b++;
            else if (addr >= kHeapEnd && addr < kAudioEnd) audio_b++;
            else if (addr >= kAudioEnd && addr < kSysVmEnd) sysvm_b++;
            else if (addr >= kStackBase)   stack_b++;
            else                           other_b++;
        }
        const double mb = (double)page / (1024.0 * 1024.0);
        const double t = std::chrono::duration<double>(
                             std::chrono::steady_clock::now() - t0).count();
        const double span_mb = (high < 0 || low < 0)
                                   ? 0.0
                                   : ((double)(high - low) + (double)page) / (1024.0 * 1024.0);
        char line[512];
        snprintf(line, sizeof line,
                 "[vmp] t=%.0fs now=%.1fMB ever=%.1fMB low=0x%08llX high=0x%08llX "
                 "span=%.1fMB main=%.1fMB rsx=%.1fMB inject=%.1fMB spu=%.1fMB "
                 "heap=%.1fMB audio=%.1fMB sysvm=%.1fMB stack=%.1fMB other=%.1fMB "
                 "page=%ld scan=%ldms\n",
                 t, now * mb, ev * mb,
                 (unsigned long long)(low < 0 ? 0 : low),
                 (unsigned long long)(high < 0 ? 0 : high),
                 span_mb, main_b * mb, rsx_b * mb, inject_b * mb, spu_b * mb,
                 heap_b * mb, audio_b * mb, sysvm_b * mb, stack_b * mb, other_b * mb,
                 page, scan_ms);
        emit(line);
    }
    return nullptr;
}

struct Start {
    Start()
    {
        const char* e = getenv("PES_VMPROBE");
        if (!e || !*e || atoi(e) <= 0) return;
        const char* out = getenv("PES_VMPROBE_OUT");
        if (out && *out) g_out = fopen(out, "a");
        std::thread(loop, nullptr).detach();
    }
} s_start;

}  // namespace
