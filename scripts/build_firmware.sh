#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if command -v arm-none-eabi-gcc >/dev/null 2>&1; then
    :
elif [[ -x "$HOME/.local/arm-none-eabi/usr/bin/arm-none-eabi-gcc" ]]; then
    export PATH="$HOME/.local/arm-none-eabi/usr/bin:$PATH"
    export NEWLIB_INCLUDE="$HOME/.local/arm-none-eabi/usr/include/newlib"
    export NEWLIB_LIB="$HOME/.local/arm-none-eabi/usr/lib/arm-none-eabi/newlib/thumb/v7-m/nofp"
else
    echo "arm-none-eabi-gcc not found. Install gcc-arm-none-eabi or extract it to ~/.local/arm-none-eabi." >&2
    exit 1
fi

make -C "$ROOT/firmware" "$@"
