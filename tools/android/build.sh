#!/bin/zsh
# The Android native build (libSDL2.so + libmain.so, arm64-v8a), with the same
# guards as tools/build.sh: one build at a time (the same lock), stop on low
# memory, refuse low disk. Never run ninja or cmake --build directly (AGENTS.md).
#
#   tools/android/build.sh                 configure if needed, build libmain.so
#   tools/android/build.sh --configure     configure only
#   tools/android/build.sh --check         say what would be rebuilt
#   BUILD_TARGET="a b" ...                 build these targets (e.g. ps3recomp_runtime first)
#
#   ANDROID_NDK      the NDK (default: the r27d image mounted at ~/mnt_ndk)
#   PES_RECOMP       the lift (default: this tree's, else ../pes13-up's)
#   PES_SPU_DIR      the lifted SPU images (default: beside the lift's port/spu)
#   PES_ANDROID_SRC  SDL2 and glslang sources (default ~/Android/src)
#   BUILD_JOBS=n     parallel compiles (default 2)
#   BUILD_KEEP_GOING=1  do not stop at the first failed file (ninja -k 0)
#   BUILD_ALLOW_FULL=1  allow compiling more than MAX_CHUNKS lifted chunks
#
# Exit codes: 0 built, 1 failed, 2 refused (nothing started), 99 memory guard.
export PATH=/opt/homebrew/bin:$PATH
here=${0:A:h}; source "$here/../env.sh"
LOCK=$PES_ROOT/cache/build.lock
MIN_DISK_GB=${MIN_DISK_GB:-4} MIN_MEM_PCT=15 MAX_CHUNKS=0
JOBS=${BUILD_JOBS:-2} OWNER=${BUILD_OWNER:-$USER}
TARGET=${BUILD_TARGET:-PES2013Recomp}
ABUILD=${PES_ANDROID_BUILD:-$PES_ROOT/build/android-arm64}
SRC=${PES_ANDROID_SRC:-$HOME/Android/src}

refuse() { print -u2 "android build: REFUSED: $*"; exit 2; }

if [ -z "$ANDROID_NDK" ]; then
    ANDROID_NDK=$(print -l $HOME/mnt_ndk/AndroidNDK*.app/Contents/NDK(N) | head -1)
fi
[ -f "$ANDROID_NDK/build/cmake/android.toolchain.cmake" ] || \
    refuse "no NDK (mount it: hdiutil attach -readonly -nobrowse -mountpoint ~/mnt_ndk ~/Android/dl/ndk-r27d.dmg)"

if [ -z "${PES_RECOMP_SET:-}" ] && [ ! -f "$PES_RECOMP/ppu_recomp.h" ] && \
   [ -f "$PES_ROOT/../pes13-up/recompiled/BLUS31029/ppu_recomp.h" ]; then
    PES_RECOMP=${PES_ROOT:h}/pes13-up/recompiled/BLUS31029
fi
[ -f "$PES_RECOMP/ppu_recomp.h" ] || refuse "no lift at $PES_RECOMP (tools/rebuild.sh lift)"
PES_SPU_DIR=${PES_SPU_DIR:-${PES_RECOMP:h:h}/port/spu}
SDL2=$(print -l $SRC/SDL2-2.*(N/) | tail -1)
GLSLANG=$(print -l $SRC/glslang-*(N/) | tail -1)
[ -n "$SDL2" ] && [ -n "$GLSLANG" ] || refuse "SDL2/glslang sources missing under $SRC"

mkdir -p "$PES_ROOT/cache"
others=$(pgrep -x ninja | while read p; do ps -o pid=,etime=,command= -p $p; done)
[ -n "$others" ] && refuse "another ninja is running, wait for it:
$others"
free_gb=$(df -g "$PES_ROOT" | awk 'NR==2{print $4}')
[ "$free_gb" -lt $MIN_DISK_GB ] && refuse "only ${free_gb} GB free on disk (minimum $MIN_DISK_GB)"

if ! mkdir "$LOCK" 2>/dev/null; then
    holder=$(cat "$LOCK/pid" 2>/dev/null)
    if [ -n "$holder" ] && kill -0 "$holder" 2>/dev/null; then
        refuse "held by $(cat "$LOCK/owner" 2>/dev/null) (pid $holder)"
    fi
    rm -rf "$LOCK"; mkdir "$LOCK" || refuse "cannot take $LOCK"
fi
echo $$ > "$LOCK/pid"; echo "$OWNER (android)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT

if [ ! -f "$ABUILD/build.ninja" ] || [ "$1" = "--configure" ]; then
    echo "android build: configuring $ABUILD"
    echo "  NDK     $ANDROID_NDK"
    echo "  toolkit $PS3RECOMP_DIR"
    echo "  lift    $PES_RECOMP"
    echo "  spu     $PES_SPU_DIR"
    cmake -S "$PES_ROOT/android" -B "$ABUILD" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-31 \
        -DANDROID_STL=c++_shared \
        -DCMAKE_BUILD_TYPE=Release \
        -DPS3RECOMP_DIR="$PS3RECOMP_DIR" -DRECOMP_DIR="$PES_RECOMP" -DSPU_DIR="$PES_SPU_DIR" \
        -DPES_SDL2_SOURCE="$SDL2" -DPES_GLSLANG_SOURCE="$GLSLANG" \
        -DPython3_EXECUTABLE="$PY" \
        > "$PES_ROOT/cache/android-configure.log" 2>&1 \
        || { tail -30 "$PES_ROOT/cache/android-configure.log"; exit 1; }
    grep -E "SDL2:|Vulkan:|Shaders:|Lifted|HLE NID|fiber|Fiber" "$PES_ROOT/cache/android-configure.log"
    [ "$1" = "--configure" ] && exit 0
fi

cd "$ABUILD" || exit 2
ninja build.ninja > /dev/null || { print -u2 "android build: regenerating build.ninja failed"; exit 1; }
tmp=dry_$$.ninja plan=$(mktemp)
cp build.ninja $tmp; ninja -f $tmp -n ${=TARGET} > "$plan" 2>&1; rm -f $tmp
steps=$(grep -c '^\[' "$plan"); chunks=$(grep -o 'ppu_recomp_[0-9]*\.cpp\.o' "$plan" | sort -u | wc -l | tr -d ' ')
rm -f $plan
echo "android build: $TARGET, $steps steps, $chunks lifted chunks, ${free_gb} GB free on disk"
[ "$1" = "--check" ] && exit 0
[ "$chunks" -gt $MAX_CHUNKS ] && [ -z "$BUILD_ALLOW_FULL" ] && \
    refuse "$chunks lifted chunks would compile (about 20 min at 2 jobs); set BUILD_ALLOW_FULL=1"

log=$PES_ROOT/cache/android-build-last.log
keep=(); [ -n "${BUILD_KEEP_GOING:-}" ] && keep=(-k 0)
ninja -j$JOBS $keep ${=TARGET} > "$log" 2>&1 &
pid=$!
low=100
while kill -0 $pid 2>/dev/null; do
    f=$(memory_pressure 2>/dev/null | awk -F': ' '/free percentage/{print int($2)}')
    [ -n "$f" ] && [ "$f" -lt "$low" ] && low=$f
    if [ -n "$f" ] && [ "$f" -lt $MIN_MEM_PCT ]; then
        print -u2 "android build: GUARD: ${f}% memory free, stopping this build"
        kill $pid; wait $pid; exit 99
    fi
    d=$(df -g "$PES_ROOT" | awk 'NR==2{print $4}')
    if [ "$d" -lt 2 ]; then
        print -u2 "android build: GUARD: ${d} GB free on disk, stopping this build"
        kill $pid; wait $pid; exit 99
    fi
    sleep 5
done
wait $pid; rc=$?
echo "android build: ninja rc=$rc, lowest free memory ${low}%, log $log"
[ $rc -eq 0 ] || { grep -E "error:|FAILED" "$log" | cut -c1-240 | head -${BUILD_ERRORS:-30}; exit 1; }
tail -1 "$log" | cut -c1-120
