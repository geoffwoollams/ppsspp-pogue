#!/bin/bash
# Lay a copy of upstream/ppsspp into build/, with patches/ over it. Changes made there are lost: scripts/save-patches.sh keeps them.
# scripts/build.sh does this if there is no copy yet, or patches/ or upstream.txt changed since.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
new=$(mktemp -d "$PWD/build/prepare.XXXXXX")
trap 'rm -rf "${new:?}"' EXIT
cp -r upstream/ppsspp "$new/"
for p in patches/*.patch; do
    [ -e "$p" ] || continue
    echo "== $p"
    # (as in a folder of its own: git apply passes over files outside the repository it is in without a word)
    GIT_CEILING_DIRECTORIES=$PWD/build git -C "$new/ppsspp" apply --whitespace=nowarn "$PWD/$p"
done
# only files that changed, so that what is built from the others stays
rsync -rlEc --delete "$new/ppsspp/" build/ppsspp/
touch build/prepared
