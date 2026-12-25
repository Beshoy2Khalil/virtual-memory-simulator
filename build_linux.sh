#!/usr/bin/env sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUILD_DIR=${VM_BUILD_DIR:-"$ROOT/build"}
SOURCE_DIR="$ROOT/engine/src"
mkdir -p "$BUILD_DIR"

gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -I"$SOURCE_DIR" \
  "$SOURCE_DIR/core/vm.c" \
  "$SOURCE_DIR/algorithms/fifo.c" \
  "$SOURCE_DIR/algorithms/lru.c" \
  "$SOURCE_DIR/algorithms/optimal.c" \
  "$SOURCE_DIR/algorithms/clock.c" \
  "$SOURCE_DIR/main.c" \
  -o "$BUILD_DIR/vm_sim"

gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -I"$SOURCE_DIR" \
  "$SOURCE_DIR/core/vm.c" \
  "$SOURCE_DIR/algorithms/fifo.c" \
  "$SOURCE_DIR/algorithms/lru.c" \
  "$SOURCE_DIR/algorithms/optimal.c" \
  "$SOURCE_DIR/algorithms/clock.c" \
  "$SOURCE_DIR/gui_bridge.c" \
  -o "$BUILD_DIR/vm_gui"

gcc -std=c11 -O2 -Wall -Wextra -Wpedantic \
  "$SOURCE_DIR/linux/mmap_probe.c" \
  -o "$BUILD_DIR/mmap_probe"

printf 'Command-line simulator: %s\n' "$BUILD_DIR/vm_sim"
printf 'GUI engine: %s\n' "$BUILD_DIR/vm_gui"
printf 'Linux memory probe: %s\n' "$BUILD_DIR/mmap_probe"
