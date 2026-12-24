#!/bin/bash
# Print the licences of everything linked into ppsspp-pogue or built into it: a release's THIRD-PARTY.
# usage: scripts/licences.sh TAG [FOLDER...]    after scripts/build.sh, of build/release and build/release-aarch64 or of others
# Fails if one is missing. Adding a library: a line that shows its licence below, and its folder in "known".
set -euo pipefail
cd "$(dirname "$0")/.."
tag=$1; shift
[ $# -gt 0 ] || set -- build/release build/release-aarch64
ext=upstream/ppsspp/ext
show() {
    local text; text=$(cat)
    [ -n "$text" ] || { echo "nothing to show for $1" >&2; exit 1; }
    printf '\n======== %s\n\n%s\n' "$1" "$text"
}
comment() { awk '/\/\*/ {on = 1} on {print} /\*\// {if (on) exit}' "$1"; } # a file's first comment
around() { awk -v what="$2" '/\/\*/ {text = ""; on = 1} on {text = text $0 "\n"} /\*\// {if (on && text ~ what) {printf "%s", text; exit} on = 0}' "$1"; } # the comment with it
# (one container for all that is asked of it)
work=$(mktemp -d)
trap 'rm -rf "${work:?}"' EXIT
docker run --rm --init --network none -u "$(id -u):$(id -g)" -v "$PWD:$PWD:ro" -v "$work:/work" -w "$PWD" ppsspp-pogue-build sh -ec '
    cat /usr/share/doc/libstdc++-11-dev/copyright > /work/libstdc++ && cat /usr/share/common-licenses/Apache-2.0 > /work/apache &&
    for each; do ninja -C "$each" -t deps; done > /work/deps' sh "$@"

echo "What is in ppsspp-pogue besides its own code, and the licences it comes under. ppsspp-pogue is under the GNU General Public
License, version 3 (LICENSE). Its own work has an attribution that must be kept (NOTICE). The source of all of it, as it is
built here, is ppsspp-pogue-source.tar.xz in the same release, and https://github.com/geoffwoollams/ppsspp-pogue at $tag."
printf '\n======== PPSSPP\n\nBy Henrik Rydgård and the PPSSPP project, with parts by the Dolphin project.
https://github.com/hrydgard/ppsspp, under the GNU General Public License, version 2 (below) or any later version.\n'
show "PPSSPP: LICENSE.TXT" < upstream/ppsspp/LICENSE.TXT
comment $ext/libkirk/kirk_engine.h | show "libkirk: kirk_engine.h (GNU General Public License, version 3 or later: LICENSE)"
{ comment <(sed 1d $ext/libkirk/AES.c); head -4 $ext/libkirk/ec.c; } | show "libkirk: AES.c, ec.c, bn.c"
sed '/^\/\* h files/,$d' $ext/libkirk/SHA1.c | show "libkirk: SHA1.c"
{ comment upstream/ppsspp/Common/Crypto/md5.cpp; comment upstream/ppsspp/Common/Crypto/sha256.cpp; } | show "XySSL and PolarSSL: md5.cpp, sha1.cpp, sha256.cpp"
for each in client/postoffice_client.h adhocctl/client/adhocctl.h; do sed '/^$/,$d' src/left-out/ext/aemu_postoffice/$each; done | show "aemu_postoffice (GNU General Public License, version 3 only: LICENSE)"
sed '/^$/,$d' src/left-out/Core/RetroAchievements.h | show "RetroAchievements.h (GNU General Public License, version 3 only: LICENSE)"
comment src/left-out/ext/armips/Core/Assembler.h | show "armips: Assembler.h"
grep '^// \*' $ext/xbrz/xbrz.h | show "xBRZ: xbrz.h (GNU General Public License, version 3: LICENSE)"
show "FFmpeg, and at3_standalone, which is taken from it: LICENSE.md" < $ext/ffmpeg/LICENSE.md
show "FFmpeg: COPYING.LGPLv2.1" < $ext/ffmpeg/COPYING.LGPLv2.1
comment $ext/ffmpeg/libavutil/fixed_dsp.h | show "MIPS Technologies, in FFmpeg: fixed_dsp.h"
around $ext/ffmpeg/libavutil/libm.h "Permission is hereby" | show "Boost, in FFmpeg: libm.h"
{ sed -n '1,/^#pragma once/p' $ext/basis_universal/basisu_transcoder.h | grep '^//'; cat "$work/apache"; } | show "Basis Universal: basisu_transcoder.h, and the Apache License 2.0"
show "cpu_features: LICENSE" < $ext/cpu_features/LICENSE
show "CityHash: COPYING" < $ext/cityhash/COPYING
show "gason: LICENSE" < $ext/gason/LICENSE
sed '/^#ifndef __glew_h__/,$d' $ext/glew/GL/glew.h | show "GLEW, with parts of Mesa and Khronos: glew.h"
{ head -3 $ext/jpge/jpge.h; head -3 $ext/jpge/jpgd.h; } | show "jpge, jpgd: jpge.h, jpgd.h"
sed '/^#ifdef/,$d' $ext/jpge/jpgd_idct.h | show "Intel's part of jpgd: jpgd_idct.h"
show "libchdr: LICENSE.txt" < $ext/libchdr/LICENSE.txt
comment $ext/libchdr/include/libchdr/chd.h | show "MAME, in libchdr: chd.h"
sed -n '/^This software is available as a choice/,$p' $ext/libchdr/include/dr_libs/dr_flac.h | show "dr_flac, in libchdr: dr_flac.h"
show "lzma: LICENSE" < $ext/libchdr/deps/lzma-26.02/LICENSE
head -2 $ext/lzma-sdk/7zTypes.h | show "LZMA SDK: 7zTypes.h"
show "libdeflate: COPYING" < $ext/libdeflate/COPYING
sed -n '/^ \* COPYRIGHT NOTICE, DISCLAIMER, and LICENSE/,/^ \*\//p' $ext/libpng17/png.h | show "libpng: png.h"
comment $ext/libzip/zip.h | show "libzip: zip.h"
{ sed -n '1,/\*\//p' $ext/pugixml/pugixml.hpp; tail -24 $ext/pugixml/pugixml.hpp; } | show "pugixml: pugixml.hpp"
{ comment $ext/sfmt19937/SFMT.h; sed -e '1,/^Redistribution and use/{/^Redistribution and use/!d}' -e 's/Neither the name of Google Inc. nor/Neither the names of Hiroshima University, The University of Tokyo nor/' $ext/snappy/COPYING | sed '/^===/,$d'; } | show "SFMT: SFMT.h"
show "Snappy: COPYING" < $ext/snappy/COPYING
show "udis86: LICENSE" < $ext/udis86/LICENSE
comment $ext/xxhash.c | show "xxHash: xxhash.c"
show "zlib: LICENSE" < $ext/zlib/LICENSE
show "zstd: LICENSE" < $ext/zstd/LICENSE
comment $ext/zstd/lib/dictBuilder/divsufsort.c | show "libdivsufsort, in zstd: divsufsort.c"
show "The Noto fonts: OFL.txt" < src/assets/font/OFL.txt
scripts/sdl-licences.sh upstream/SDL3
show "pogue-overlay: THIRD-PARTY.md" < upstream/pogue-overlay/THIRD-PARTY.md
show "pogue-overlay's fonts: OFL.txt" < upstream/pogue-overlay/core/fonts/OFL.txt
show "pogue-overlay: COPYING.LIB" < upstream/pogue-overlay/COPYING.LIB
show "pogue-overlay: NOTICE" < upstream/pogue-overlay/NOTICE
show "libstdc++: copyright" < "$work/libstdc++"

# everything that went into the build is shown above
known=' at3_standalone basis_universal cityhash cpu_features ffmpeg ffmpeg-build gason glew jpge libchdr libdeflate libkirk libpng17 libzip lzma-26.02 lzma-sdk pugixml sfmt19937 snappy udis86 xbrz zlib zstd '
files=$(grep -oP 'build/ppsspp/ext/\K[^/ ]+\.(c|cpp)(?=\s|$)' "$work/deps" | sort -u)
[ "$files" = xxhash.c ] || { echo "no licence listed for one of $files" >&2; exit 1; }
used=$(grep -oP 'build/ppsspp/ext/(libchdr/deps/)?\K[^/ ]+(?=/)' "$work/deps" | sort -u | grep -vx deps)
[ -n "$used" ]
for d in $used; do [[ $known == *" $d "* ]] || { echo "no licence listed for $d" >&2; exit 1; }; done
# pogue-overlay has the crates' licences
for c in upstream/crates/*/; do
    c=$(basename "$c")
    grep -qF "| ${c%-*} | ${c##*-} |" upstream/pogue-overlay/THIRD-PARTY.md || { echo "no licence listed for the crate $c" >&2; exit 1; }
done
if grep -rIlE 'CC[- ]BY-NC|NonCommercial' upstream >&2; then echo "code under a licence the GPL doesn't allow" >&2; exit 1; fi
