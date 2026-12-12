#!/bin/zsh
# Packs build/android-arm64 into a debug-signed APK, without Gradle:
# javac (SDL's Java + PESActivity) -> d8 -> aapt2 link -> native libraries
# stored uncompressed -> zipalign (16 KB pages) -> apksigner.
#
#   tools/android/package_apk.sh            writes build/android-arm64/pes2013.apk
#   tools/android/package_apk.sh --install  and installs it on the connected device
#   PES_APK_PLACEHOLDER=1 ...               Java only, no native libraries: an APK with the
#                                           same package and key, so push_data.sh (run-as) can
#                                           copy the game while libmain.so is still building
#
#   ANDROID_SDK   default ~/Android/sdk (platforms;android-35 and build-tools;35.0.0)
#   ANDROID_NDK   default the NDK mounted at ~/mnt_ndk
#
# The APK carries no game data and no keys.
export PATH=/opt/homebrew/bin:$PATH
here=${0:A:h}; source "$here/../env.sh"
SDK=${ANDROID_SDK:-$HOME/Android/sdk}
[ -z "$ANDROID_NDK" ] && ANDROID_NDK=$(print -l $HOME/mnt_ndk/AndroidNDK*.app/Contents/NDK(N) | head -1)
ABUILD=${PES_ANDROID_BUILD:-$PES_ROOT/build/android-arm64}
SRC=${PES_ANDROID_SRC:-$HOME/Android/src}
SDL2=$(print -l $SRC/SDL2-2.*(N/) | tail -1)
JAVA_HOME=${JAVA_HOME:-/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home}
export JAVA_HOME PATH=$JAVA_HOME/bin:$PATH
BT=$(print -l $SDK/build-tools/*(N/) | tail -1)
JAR=$(print -l $SDK/platforms/android-*/android.jar(N) | tail -1)
LLVM=$ANDROID_NDK/toolchains/llvm/prebuilt/darwin-x86_64
APP=$PES_ROOT/android/app

die() { print -u2 "package: $*"; exit 1; }
[ -n "$BT" ] && [ -f "$JAR" ] || die "no build-tools/platform in $SDK (accept the licences, then: sdkmanager 'platforms;android-35' 'build-tools;35.0.0')"
PH=${PES_APK_PLACEHOLDER:-}
if [ -z "$PH" ]; then
    [ -f "$ABUILD/port/libmain.so" ] || die "no $ABUILD/port/libmain.so (tools/android/build.sh)"
    [ -f "$ABUILD/sdl2/libSDL2.so" ] || die "no libSDL2.so"
fi
[ -d "$SDL2/android-project/app/src/main/java/org/libsdl/app" ] || die "no SDL2 Java sources under $SRC"

out=$ABUILD/apk; rm -rf "$out"; mkdir -p "$out/classes" "$out/stage/lib/arm64-v8a"

echo "package: java"
javac -nowarn --release 11 -encoding UTF-8 -cp "$JAR" -d "$out/classes" \
    $SDL2/android-project/app/src/main/java/org/libsdl/app/*.java \
    $APP/java/io/github/pes13recomp/*.java 2> "$out/javac.log" || { cat "$out/javac.log"; die "javac failed"; }
"$BT/d8" --release --min-api 31 --lib "$JAR" --output "$out/stage" $(find "$out/classes" -name '*.class') \
    || die "d8 failed"

echo "package: resources"
"$BT/aapt2" compile --dir "$APP/res" -o "$out/res.zip" || die "aapt2 compile failed"
"$BT/aapt2" link -o "$out/base.apk" -I "$JAR" --manifest "$APP/AndroidManifest.xml" \
    --min-sdk-version 31 --target-sdk-version 35 --debug-mode "$out/res.zip" || die "aapt2 link failed"

if [ -z "$PH" ]; then
    echo "package: native libraries (stripped copies; the unstripped ones stay in $ABUILD for ndk-stack)"
    "$LLVM/bin/llvm-strip" --strip-unneeded -o "$out/stage/lib/arm64-v8a/libmain.so" "$ABUILD/port/libmain.so" || die "strip libmain.so failed"
    "$LLVM/bin/llvm-strip" --strip-unneeded -o "$out/stage/lib/arm64-v8a/libSDL2.so" "$ABUILD/sdl2/libSDL2.so" || die "strip libSDL2.so failed"
    cp "$LLVM/sysroot/usr/lib/aarch64-linux-android/libc++_shared.so" "$out/stage/lib/arm64-v8a/"
else
    echo "package: PLACEHOLDER (no native libraries; it cannot run the game)"
fi

cp "$out/base.apk" "$out/unaligned.apk"
( cd "$out/stage" && zip -q "$out/unaligned.apk" classes.dex && \
  { [ -n "$(ls lib/arm64-v8a)" ] && zip -q -0 -r "$out/unaligned.apk" lib || true; } ) \
    || die "zip failed"
"$BT/zipalign" -P 16 -f 4 "$out/unaligned.apk" "$out/aligned.apk" || die "zipalign failed"

ks=$HOME/.android/debug.keystore
if [ ! -f "$ks" ]; then
    mkdir -p "$HOME/.android"
    keytool -genkeypair -keystore "$ks" -storepass android -keypass android -alias androiddebugkey \
        -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1 \
        || die "keytool failed"
fi
apk=$ABUILD/pes2013${PH:+-placeholder}.apk
"$BT/apksigner" sign --ks "$ks" --ks-pass pass:android --key-pass pass:android --out "$apk" "$out/aligned.apk" \
    || die "apksigner failed"
"$BT/apksigner" verify "$apk" || die "the signed APK does not verify"
"$BT/zipalign" -c -P 16 4 "$apk" || die "the APK is not 16 KB aligned"
echo "package: $apk ($(du -h "$apk" | cut -f1))"

if [ "$1" = "--install" ]; then
    adb install -r -g "$apk" || die "adb install failed"
    echo "package: installed io.github.pes13recomp"
fi
