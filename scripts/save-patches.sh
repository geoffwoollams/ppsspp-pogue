#!/bin/bash
# Write the changes made in build/ppsspp back to patches/ (scripts/prepare.sh throws them away otherwise).
set -euo pipefail
cd "$(dirname "$0")/.."
# upstream/ppsspp in a repository that is gone again after this, to compare with
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
export GIT_DIR=$work/git GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
git init -q --bare "$GIT_DIR"
echo '* -text' > "$GIT_DIR/info/attributes"
git --work-tree=upstream/ppsspp add -Af
git --work-tree=build/ppsspp add -AfN
changes() { git --work-tree="$PWD/build/ppsspp" -C build/ppsspp -c core.abbrev=10 diff --no-color "$@"; }
mkdir -p patches
save() { # <patch> <path>...
    changes -- "${@:2}" > "patches/$1"
}
# what the program is built without
save 01-parts.patch CMakeLists.txt ext/CMakeLists.txt Common/CMakeLists.txt Core/CMakeLists.txt GPU/CMakeLists.txt GPU/GPU.cpp Common/GPU/Shader.cpp Core/Config.cpp git-version.cmake Core/Util/PathUtil.cpp
# playing together without a server
save 02-network.patch Core/HLE/sceNetAdhoc.cpp Core/HLE/proAdhoc.cpp Core/HLE/proAdhocServer.cpp Core/HLE/proAdhocServer.h Core/HLE/AdhocTransportRelay.cpp
# a save that is broken off keeps the one before
save 03-saves.patch Core/Dialog/SavedataParam.cpp
# the console's own windows written with the same fonts games get
save 04-text.patch Core/Font/PGF.cpp Core/Font/PGF.h Common/Render/Text/draw_text.cpp
# the list of shaders is written when it has changed, and whole
save 05-shader-cache.patch GPU/GLES/ShaderManagerGLES.cpp GPU/GLES/ShaderManagerGLES.h
# PPSSPP's own fixes from after this version (the one for the list of saves is in 03)
save 06-later-fixes.patch ext/jpge/jpgd.cpp Core/HLE/sceNetAdhocMatching.cpp Core/PSPLoaders.cpp assets/compat.ini
# content that stays where the player has it
save 07-content.patch Core/FileSystems/LooseContent.cpp Core/FileSystems/LooseContent.h Core/FileSystems/DirectoryFileSystem.cpp Core/FileSystems/DirectoryFileSystem.h
# nothing left out
left=$(comm -23 <(changes --name-only | sort) <(sed -n 's|^diff --git a/.* b/||p' patches/*.patch | sort))
[ -z "$left" ] || { echo "in no patch: $left" >&2; exit 1; }
