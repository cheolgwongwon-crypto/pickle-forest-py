#!/usr/bin/env bash
# 모여봐요 피클의 숲 DS v1.1.1 C99 코어 -> ctypes 공유 라이브러리 빌드
#   - Linux x86_64 : libpickleforest.so  (zig cc)
#   - Windows x86_64: pickleforest.dll   (zig cc 크로스 컴파일, 선택)
# 사용법: bash build_lib.sh   (zig 가 PATH 에 있거나 ZIG=/경로/zig 로 지정)
set -euo pipefail
cd "$(dirname "$0")"

# --- zig 찾기 ---
ZIG="${ZIG:-}"
if [ -z "$ZIG" ]; then
  if command -v zig >/dev/null 2>&1; then
    ZIG=zig
  elif [ -x /workspace/.tools/ziglang/zig ]; then
    ZIG=/workspace/.tools/ziglang/zig
  elif [ -x "$HOME/zig/zig" ]; then
    ZIG="$HOME/zig/zig"
  else
    echo "zig 를 찾을 수 없습니다. ZIG=/경로/zig bash build_lib.sh 로 지정하세요." >&2
    exit 1
  fi
fi
echo "[build] zig: $("$ZIG" version)"

SRC="c_src/forest_py_api.c c_src/game.c c_src/gfx.c c_src/render.c c_src/ui.c"
CFLAGS="-std=c99 -O2 -Wall -Wextra -Werror"

# --- Linux x86_64: libpickleforest.so ---
echo "[build] linux x86_64 -> libpickleforest.so"
"$ZIG" cc $CFLAGS -shared -fPIC -target x86_64-linux-gnu -o libpickleforest.so $SRC
echo "[build] ok: $(ls -l libpickleforest.so | awk '{print $5}') bytes"

# --- Windows x86_64: pickleforest.dll (크로스 컴파일) ---
echo "[build] windows x86_64 -> pickleforest.dll (cross)"
if "$ZIG" cc $CFLAGS -shared -target x86_64-windows-gnu -o pickleforest.dll $SRC 2>build_windows.log; then
  echo "[build] ok: $(ls -l pickleforest.dll | awk '{print $5}') bytes"
  rm -f build_windows.log *.lib *.pdb *.exp
else
  echo "[build] windows cross build failed (see build_windows.log); .dll 생략" >&2
  cat build_windows.log >&2
  rm -f pickleforest.dll
  exit 0
fi
