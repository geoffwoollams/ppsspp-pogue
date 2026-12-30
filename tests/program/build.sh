#!/bin/bash
# Compiles the console's program the tests run, in a container of its own. usage: build.sh OUTPUT.elf [OPTION-FOR-THE-COMPILER]... (inside the repository)
set -e
cd "$(dirname "$0")/../.."
docker build -q -t ppsspp-pogue-tests docker/tests > /dev/null
docker run --rm --network none -u "$(id -u):$(id -g)" -v "$PWD:/work" -w /work ppsspp-pogue-tests mipsel-linux-gnu-gcc -mabi=eabi -march=mips2 -msoft-float \
    -mno-abicalls -mno-check-zero-division -fno-pic -G0 -O2 -ffreestanding -fno-builtin -fno-asynchronous-unwind-tables -nostdlib -static -s -Wall -Wextra \
    -Wl,--build-id=none -T tests/program/program.ld "${@:2}" -o "$1" tests/program/program.c
