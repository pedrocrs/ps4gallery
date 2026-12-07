#!/usr/bin/env bash
set -euo pipefail

toolchain_dir="${PS4GALLERY_TOOLCHAIN_DIR:-$HOME/.local/share/ps4gallery-toolchain}"
export OO_PS4_TOOLCHAIN="${OO_PS4_TOOLCHAIN:-$toolchain_dir/openorbis}"
export PATH="$toolchain_dir/llvm/bin:$PATH"
export LD_LIBRARY_PATH="$toolchain_dir/llvm/lib:$toolchain_dir/compat${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
cd "$(dirname "$0")/.."
if (( $# == 0 )); then set -- ps4; fi
exec make "$@"
