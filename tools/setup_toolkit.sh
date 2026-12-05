#!/bin/sh
# Prepare the ps3recomp toolkit this port builds against.
#
#   tools/setup_toolkit.sh            # -> ../ps3recomp-pes-up (what tools/env.sh expects)
#   tools/setup_toolkit.sh DIR
#
# This branch (toolkit-e85647a) tries the port on upstream ps3recomp at the
# commit below, plus this repository's toolkit changes, all in one patch: the
# Metal work merged from the daily toolkit, 60 fps scenes, NEON VMX float ops and
# PS3_RES_SCALE=auto. main stays on the fork at 675ed394. A checkout that already
# has changes of its own is never touched.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
dest="${1:-${PS3RECOMP_DIR:-$here/../ps3recomp-pes-up}}"
FORK_URL=https://github.com/sp00nznet/ps3recomp.git
FORK_BRANCH=main
FORK_COMMIT=e85647a3
PATCH="$here/patches/ps3recomp-e85647a-pes13.patch"

if [ ! -d "$dest/.git" ]; then
    git clone --branch "$FORK_BRANCH" "$FORK_URL" "$dest"
fi
cd "$dest"
if git apply --reverse --check "$PATCH" 2>/dev/null; then
    echo "toolkit already patched: $dest"
    exit 0
fi
if [ -n "$(git status --porcelain)" ]; then
    echo "$dest has local changes and the patch is not applied: not touching it" >&2
    exit 1
fi
git checkout --quiet "$FORK_COMMIT"
git apply "$PATCH"
echo "toolkit ready: $dest ($FORK_COMMIT + patches/$(basename "$PATCH"))"
