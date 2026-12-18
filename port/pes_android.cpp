/* Android: what tools/run.sh (macOS) and tools/windows/run.ps1 do before the
 * game starts, done inside the app.
 *
 * Everything lives in the app's internal storage (filesDir), where symlinks
 * work and reads do not go through the shared-storage FUSE layer:
 *
 *   <root>/disc/PS3_DISC.SFB, disc/PS3_GAME/...   the disc, copied from the ISO
 *   <root>/disc/PS3_UPDATE/                        optional
 *   <root>/update/EBOOT.elf, EBOOT.BIN, PARAM.SFO  the 01.04 update (game/ on the Mac)
 *   <root>/BLUS31029_DOWNLOAD/                     optional: Data Pack 6
 *   <root>/dev_flash/                              optional: system fonts
 *   <root>/env.txt                                 optional: VAR=value per line, wins
 *
 * and the app makes, as run.sh does:
 *
 *   <root>/vfs/...                                 the disc VFS, symlinks only
 *   <root>/rpcs3/dev_hdd0/home/00000001/savedata   saves
 *   <root>/rpcs3/dev_hdd1/cache                    the title's cache partition
 *   <root>/cache/{spirv,edat}, <root>/mods
 *   <root>/log/boot-last.log                       the whole stdout/stderr (also logcat, tag PES2013)
 *
 * tools/android/push_data.sh fills the inputs from the Mac. */
#ifdef __ANDROID__

#include <SDL2/SDL.h>
#include <android/log.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>

static std::string s_root;
static FILE* s_logf = nullptr;
static int s_log_pipe[2] = { -1, -1 };

static void* log_pump(void*)
{
    char buf[4096];
    std::string line;
    for (;;) {
        const ssize_t n = read(s_log_pipe[0], buf, sizeof buf);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            break;
        }
        if (s_logf) { fwrite(buf, 1, (size_t)n, s_logf); fflush(s_logf); }
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] == '\n') {
                __android_log_write(ANDROID_LOG_INFO, "PES2013", line.c_str());
                line.clear();
            } else if (line.size() < 2000) {
                line.push_back(buf[i]);
            }
        }
    }
    return nullptr;
}

/* stdout and stderr go nowhere in an app: send both through a pipe to logcat
 * and to <root>/log/boot-last.log (the previous one is kept as boot-prev.log). */
static void log_start(void)
{
    const std::string dir = s_root + "/log";
    mkdir(dir.c_str(), 0755);
    rename((dir + "/boot-last.log").c_str(), (dir + "/boot-prev.log").c_str());
    s_logf = fopen((dir + "/boot-last.log").c_str(), "w");
    if (pipe(s_log_pipe) != 0) return;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    dup2(s_log_pipe[1], STDOUT_FILENO);
    dup2(s_log_pipe[1], STDERR_FILENO);
    pthread_t th;
    pthread_create(&th, nullptr, log_pump, nullptr);
    pthread_detach(th);
}

static void mkdirs(const std::string& path)
{
    std::string cur;
    size_t i = 0;
    while (i <= path.size()) {
        const size_t j = path.find('/', i);
        cur = path.substr(0, j == std::string::npos ? path.size() : j);
        if (!cur.empty()) mkdir(cur.c_str(), 0755);
        if (j == std::string::npos) break;
        i = j + 1;
    }
}

static bool exists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

/* ln -sfn target link */
static void link_to(const std::string& target, const std::string& link)
{
    const size_t slash = link.rfind('/');
    if (slash != std::string::npos) mkdirs(link.substr(0, slash));
    char cur[4096];
    const ssize_t n = readlink(link.c_str(), cur, sizeof cur - 1);
    if (n >= 0) {
        cur[n] = 0;
        if (target == cur) return;
    }
    unlink(link.c_str());
    if (symlink(target.c_str(), link.c_str()) != 0)
        fprintf(stderr, "[android] symlink %s -> %s failed: %s\n", link.c_str(), target.c_str(),
                strerror(errno));
}

static void set_default(const char* name, const std::string& value)
{
    setenv(name, value.c_str(), 0);
}

/* <root>/env.txt: VAR=value per line, # comments; these override the defaults. */
static void read_env_file(void)
{
    FILE* f = fopen((s_root + "/env.txt").c_str(), "r");
    if (!f) return;
    char line[2048];
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* v = eq + 1;
        size_t len = strlen(v);
        while (len && (v[len - 1] == '\n' || v[len - 1] == '\r')) v[--len] = 0;
        setenv(p, v, 1);
        printf("[android] env.txt: %s=%s\n", p, v);
    }
    fclose(f);
}

static const char* const kTitleId = "BLUS31029";

static void make_vfs(void)
{
    const std::string disc = s_root + "/disc";
    const std::string upd  = s_root + "/update";
    const std::string vfs  = s_root + "/vfs";
    const std::string tid  = kTitleId;
    mkdirs(vfs);
    link_to(disc + "/PS3_DISC.SFB", vfs + "/PS3_DISC.SFB");
    link_to(disc + "/PS3_GAME", vfs + "/PS3_GAME");
    if (exists(disc + "/PS3_UPDATE")) link_to(disc + "/PS3_UPDATE", vfs + "/PS3_UPDATE");
    /* The title wants its "installed game data"; the disc USRDIR holds the same files. */
    link_to(disc + "/PS3_GAME/USRDIR", vfs + "/game/" + tid + "_INSTALL/USRDIR");
    /* The download slot is Data Pack 6 when it is there (its dt0f.img replaces the disc's). */
    const std::string pack = s_root + "/" + tid + "_DOWNLOAD";
    if (exists(pack + "/USRDIR")) {
        link_to(pack + "/USRDIR", vfs + "/game/" + tid + "_DOWNLOAD/USRDIR");
        link_to(pack + "/PARAM.SFO", vfs + "/game/" + tid + "_DOWNLOAD/PARAM.SFO");
    } else {
        link_to(disc + "/PS3_GAME/USRDIR", vfs + "/game/" + tid + "_DOWNLOAD/USRDIR");
    }
    /* The 1.04 update, where its PKG installs it on a console. */
    link_to(upd + "/PARAM.SFO", vfs + "/game/" + tid + "/PARAM.SFO");
    link_to(upd + "/EBOOT.BIN", vfs + "/game/" + tid + "/USRDIR/EBOOT.BIN");
}

void pes_android_setup(int* argc, char*** argv)
{
    const char* internal = SDL_AndroidGetInternalStoragePath();
    s_root = internal ? internal : "/data/local/tmp/pes2013";
    if (const char* r = getenv("PES_ROOT"); r && *r) s_root = r;
    mkdirs(s_root);
    log_start();
    printf("[android] root %s\n", s_root.c_str());

    read_env_file();
    make_vfs();

    const std::string r = s_root;
    mkdirs(r + "/rpcs3/dev_hdd0/home/00000001/savedata");
    mkdirs(r + "/rpcs3/dev_hdd1/cache");
    mkdirs(r + "/cache/spirv");
    mkdirs(r + "/cache/edat");
    mkdirs(r + "/cache/pipeguard");
    mkdirs(r + "/mods");

    setenv("PES_ROOT", r.c_str(), 1);
    set_default("PS3_VFS_ROOT", r + "/vfs");
    set_default("PS3_HDD1_ROOT", r + "/rpcs3/dev_hdd1");
    set_default("PS3_GAMEDATA_ROOT", r + "/rpcs3");
    set_default("PS3_EDAT_CACHE", r + "/cache/edat");
    set_default("PS3RECOMP_SPIRV_CACHE", r + "/cache/spirv");
    /* Adreno's shader compiler can crash in vkCreateGraphicsPipelines: the
     * pair that killed a run is skipped on the next one (rsx_vulkan_backend.c). */
    set_default("PS3RECOMP_VK_PIPE_GUARD", r + "/cache/pipeguard");
    set_default("PS3RECOMP_VK_PIPELINE_CACHE", r + "/cache/vk_pipelines.bin");
    set_default("PS3_MODS_DIR", r + "/mods");
    if (exists(r + "/dev_flash/sys")) set_default("PS3_DEV_FLASH", r + "/dev_flash");
    /* tools/run.sh */
    set_default("PS3_TITLE", "PES 2013");
    set_default("PS3_LANG", "PT");
    set_default("PS3_VERBOSE", "0");
    set_default("AUDIO_ELASTIC", "16");
    /* Linux: the boost is a nice of PS3_BOOST_NICE (default -16, Android's
     * THREAD_PRIORITY_AUDIO). 610 adds SdProcessThread (607) and
     * cri_adxm_vsync (500) to the mixer threads; 101 boosts the CRI sound SPU group. */
    set_default("PS3_PPU_BOOST_BELOW", "610");
    set_default("PS3_SPU_BOOST_BELOW", "101");
    set_default("PS3_RES_SCALE_SMALL", "native");
    set_default("PS3_RES_SCALE_NEAREST", "linear");
    set_default("PS3_ANISO", "8");
    set_default("PS3_AA", "smaa");      /* 720p internal, SMAA, 8x anisotropic: the owner's choice */
    /* tools/windows/run.ps1: the Vulkan backend with a window and the guest's
     * own programs (the shared draw engine), draws batched per submission. */
    set_default("PS3RECOMP_VK_WINDOW", "1");
    set_default("PS3RECOMP_FULLSCREEN", "1");
    set_default("PS3RECOMP_VK_GUEST_PROGRAMS", "1");
    set_default("VK_DRAW_BATCH", "1");
    set_default("SPU_MFC_LOOKUP_CACHE", "1");
    /* SPU single precision as native NEON ops under round toward zero with
     * flush-to-zero (spu_channels.c): bit-identical to the exact forms
     * (test_spu_float_exact), the CriSr mix 1.7x faster, about 8% less CPU. */
    set_default("SPU_FLOAT_RZ", "1");
    /* No keyboard on a tablet: SDL controllers only. */
    set_default("PAD_NO_KEYBOARD", "1");

    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    /* The tablet's accelerometer is not a pad: SDL would list it as joystick 0. */
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");

    static std::string eboot = r + "/update/EBOOT.elf";
    if (const char* e = getenv("PES_EBOOT"); e && *e) eboot = e;
    if (!exists(eboot))
        fprintf(stderr, "[android] %s is missing: push the game with tools/android/push_data.sh\n",
                eboot.c_str());
    static char arg0[] = "PES2013Recomp";
    static char* av[3] = { arg0, (char*)eboot.c_str(), nullptr };
    *argc = 2;
    *argv = av;
}

#endif /* __ANDROID__ */
