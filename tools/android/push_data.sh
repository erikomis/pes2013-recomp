#!/bin/zsh
# Copies the owner's own game into the Android app's internal storage over adb,
# streamed as tar straight from the mounted ISO and game/ (nothing is staged on
# the Mac's disk). Needs the debug APK installed (run-as).
#
#   tools/android/push_data.sh            everything that is missing
#   tools/android/push_data.sh disc       only the disc (PS3_GAME, ~7.5 GB)
#   parts: disc update pack saves flash   (any of them, in any order)
#
# Layout on the device: see port/pes_android.cpp.
export PATH=/opt/homebrew/bin:$PATH
here=${0:A:h}; source "$here/../env.sh"
PKG=io.github.pes13recomp
FLASH=${PS3_DEV_FLASH:-$HOME/Library/Application Support/rpcs3/dev_flash}
SAVES=${PES_SAVES:-$PES_ROOT/rpcs3/dev_hdd0/home/00000001/savedata}
parts=(${@:-disc update pack saves flash})

die() { print -u2 "push: $*"; exit 1; }
adb get-state >/dev/null 2>&1 || die "no device on adb (USB debugging, then Allow)"
adb shell run-as $PKG true 2>/dev/null || die "$PKG is not installed as a debug APK (tools/android/package_apk.sh --install)"

on_dev() { adb shell run-as $PKG sh -c "'$1'"; }
# tar from a host directory into files/<dest> on the device
send() {
    local from=$1 dest=$2; shift 2
    echo "push: $from -> files/$dest"
    on_dev "mkdir -p files/$dest"
    python3 -I "$here/tar_stream.py" "$from" "$@" \
        | adb exec-in run-as $PKG sh -c "tar -xf - -C files/$dest" || die "copy of $from failed"
}

free_kb=$(adb shell df -k /data | awk 'NR==2{print $4}')
echo "push: device has $((free_kb / 1024 / 1024)) GB free in /data"

for p in $parts; do
    case $p in
    disc)
        if [ ! -d "$PES_MOUNT/PS3_GAME" ]; then
            iso=("$PES_ISO_DIR"/*.iso(N))
            [ -f "$iso[1]" ] || die "ISO not found under $PES_ISO_DIR"
            mkdir -p "$PES_MOUNT"
            hdiutil attach -readonly -nobrowse -mountpoint "$PES_MOUNT" "$iso[1]" >/dev/null || die "mount failed"
        fi
        need=$(du -sk "$PES_MOUNT/PS3_GAME" | cut -f1)
        [ "$free_kb" -gt $((need + 2*1024*1024)) ] || die "not enough space on the device for the disc"
        items=(PS3_DISC.SFB PS3_GAME); [ -d "$PES_MOUNT/PS3_UPDATE" ] && items+=(PS3_UPDATE)
        send "$PES_MOUNT" disc $items ;;
    update)
        send "$PES_GAME" update EBOOT.elf EBOOT.BIN PARAM.SFO ICON0.PNG ;;
    pack)
        [ -d "$PES_ROOT/${PES_TITLE_ID}_DOWNLOAD/USRDIR" ] && \
            send "$PES_ROOT" . "${PES_TITLE_ID}_DOWNLOAD" || echo "push: no Data Pack, skipped" ;;
    saves)
        [ -d "$SAVES" ] && send "$SAVES" rpcs3/dev_hdd0/home/00000001/savedata . \
            || echo "push: no saves at $SAVES, skipped" ;;
    flash)
        [ -d "$FLASH/sys" ] && send "$FLASH" dev_flash data sys || echo "push: no dev_flash, skipped" ;;
    *) die "unknown part $p (disc update pack saves flash)" ;;
    esac
done
on_dev "du -sh files/* 2>/dev/null"
