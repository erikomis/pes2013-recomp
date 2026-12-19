#!/bin/sh
# Prepare the ps3recomp toolkit this port builds against.
#
#   tools/setup_toolkit.sh            # -> ../ps3recomp-pes-up (what tools/env.sh expects)
#   tools/setup_toolkit.sh DIR
#
# The port uses upstream ps3recomp at the commit below plus this repository's
# toolkit changes, all in one patch: the Metal work, 60 fps scenes, NEON VMX
# float ops and PS3_RES_SCALE=auto. A checkout that already has changes of its
# own is never touched, with one exception: a toolkit set up by an earlier
# release whose patch comes off cleanly is moved to this one (0.1.6 or earlier:
# the erikomis fork at 675ed394 with the older patch; 0.1.7 to 0.1.10: e85647a3
# with that release's patch; 0.1.11 to 0.1.13 likewise).
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
dest="${1:-${PS3RECOMP_DIR:-$here/../ps3recomp-pes-up}}"
FORK_URL=https://github.com/sp00nznet/ps3recomp.git
FORK_COMMIT=e85647a33ce5f9391788f0e3f52ab395a7fe6a89
PATCH="$here/patches/ps3recomp-e85647a-pes13.patch"
OLD_PATCHES="$here/patches/ps3recomp-e85647a-pes13-0.1.13.patch $here/patches/ps3recomp-e85647a-pes13-0.1.12.patch $here/patches/ps3recomp-e85647a-pes13-0.1.11.patch $here/patches/ps3recomp-e85647a-pes13-0.1.8.patch $here/patches/ps3recomp-e85647a-pes13-0.1.7.patch $here/patches/ps3recomp-675ed39-pes13.patch"

if [ ! -d "$dest/.git" ]; then
    git clone "$FORK_URL" "$dest"
fi
cd "$dest"
if git apply --reverse --check "$PATCH" 2>/dev/null; then
    echo "toolkit already patched: $dest"
    exit 0
fi
for old in $OLD_PATCHES; do
    if [ -f "$old" ] && git apply --reverse --check "$old" 2>/dev/null; then
        git apply --reverse "$old"
        echo "took off the earlier patch ($(basename "$old"))"
        break
    fi
done
if [ -n "$(git status --porcelain)" ]; then
    echo "$dest has local changes and the patch is not applied: not touching it" >&2
    exit 1
fi
if ! git cat-file -e "$FORK_COMMIT^{commit}" 2>/dev/null; then
    git fetch --quiet "$FORK_URL" "$FORK_COMMIT"
fi
git checkout --quiet "$FORK_COMMIT"
git apply "$PATCH"
echo "toolkit ready: $dest (e85647a3 + patches/$(basename "$PATCH"))"
