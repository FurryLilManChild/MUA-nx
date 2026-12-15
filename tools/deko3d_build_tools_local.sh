#!/usr/bin/env bash
# mua-nx (2026-12-04): tools/deko3d_build_tools.sh for this PC. devkitPro's MSYS2 clang64 folder is empty here and no
# SPIRV-Cross source is on the PC (the base's script builds both), and nothing is downloaded, so:
#   - uam (app/thirdparty/uam, the base's patched 1.1.0) is built with MSYS2's MinGW GCC (C:\msys64\mingw64), the same
#     MinGW target the base's clang64 build has (CMakeLists.txt's _GNU_SOURCE / HAVE_POSIX_MEMALIGN branch);
#   - SPIRV-Cross is the Vulkan SDK's spirv-cross.exe (installed on this PC), copied to where the build looks for it
#     (out/deko3d_tools/spirv-cross-build/spirv-cross.exe). The base builds it from UnleashedRecomp-NX's MoltenVK copy:
#     check the GLSL it writes against the base's if a deko3d shader differs.
#   bash tools/deko3d_build_tools_local.sh
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="$ROOT/out/deko3d_tools"
VULKAN_SDK_BIN="${VULKAN_SDK_BIN:-/c/VulkanSDK/1.4.363.0/Bin}"
export PATH="/c/msys64/mingw64/bin:$PATH"

mkdir -p "$OUT/spirv-cross-build" "$OUT/uam-build"
cp "$VULKAN_SDK_BIN/spirv-cross.exe" "$OUT/spirv-cross-build/spirv-cross.exe"
"$OUT/spirv-cross-build/spirv-cross.exe" --revision || true
cmake -S "$ROOT/app/thirdparty/uam" -B "$OUT/uam-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_EXE_LINKER_FLAGS=-static
ninja -C "$OUT/uam-build" -j 4 uam_tool
"$OUT/uam-build/uam.exe" --version
