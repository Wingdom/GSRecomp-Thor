#!/usr/bin/env bash
# Native Linux build of The Broken Seal — the counterpart to The Lost Age's
# scripts/tla_build.sh, which upstream ships only for TLA.
#
# Two upstream gaps this works around:
#
#  1. scripts/gs.ps1's "regenerate" step needs a BIOS and a disassembly ELF.
#     It exists only to rebuild config/usa/main.toml, which is already in the
#     repository, so that step is skipped entirely. Only the ROM is needed.
#
#  2. CMakeLists.txt wraps the gsr_builder target in if(GSR_BUILD_LOCAL_RUNNER),
#     but that same block refuses to configure until a complete corpus exists —
#     and gsr_builder is the only thing that can generate the synth, overlay
#     and stamps corpora. Upstream never hits this because the corpus is built
#     on Windows first. We break the cycle by compiling gsr_builder directly:
#     it is eight source files and needs no CMake.
#
# gsr_builder then generates all 144 corpora from config/usa/game_code_plan.txt,
# which is the authoritative list (directory, TOML, symbol prefix, relocatable
# origin:size for each).
set -euo pipefail
repo=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
collection=$(cd -- "$repo/.." && pwd)
engine="$collection/engine"
cd "$repo"

rom=; jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-1}; regenerate=0
usage() { echo 'Usage: bash scripts/gs_build.sh --rom /path/to/rom.gba [--jobs N] [--recompile]'; }
while (($#)); do
    case "$1" in
        --rom|--jobs) (($# >= 2)) || { usage; exit 1; }
            if [[ $1 == --rom ]]; then rom=$2; else jobs=$2; fi; shift 2 ;;
        --recompile) regenerate=1; shift ;;
        --help|-h) usage; exit 0 ;;
        *) usage; exit 1 ;;
    esac
done
[[ $(uname -s) == Linux ]] || { echo 'This script requires Linux.' >&2; exit 1; }
[[ -n $rom && -f $rom ]] || { echo 'Supply --rom with your USA/Europe ROM.' >&2; exit 1; }
rom=$(realpath -- "$rom")
python=${PYTHON:-python3}
"$python" - "$rom" <<'PY'
import hashlib, pathlib, sys
if hashlib.sha1(pathlib.Path(sys.argv[1]).read_bytes()).hexdigest() != '5c4695205413df7db52b9a184815a07783999971':
    sys.exit('Wrong ROM: expected Golden Sun (The Broken Seal) USA/Europe.')
PY
for program in cmake ninja g++ git pkg-config flock; do
    command -v "$program" >/dev/null || { echo "Missing dependency: $program" >&2; exit 1; }
done
pkg-config --exists sdl2 gl zlib || { echo 'Install SDL2, OpenGL and zlib development packages.' >&2; exit 1; }

build="$repo/build/gs-linux"; work="$repo/local/builder-work"; gen="$work/gen"
mkdir -p "$build"
exec 9>"$build/build.lock"; flock -n 9 || { echo 'A Linux build is already running.' >&2; exit 1; }

# ---- 1. the translator ----------------------------------------------------
echo "===== translator ====="
cmake -S "$engine" -B "$build/tools" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DGBARECOMP_LINK_BIOS=OFF
cmake --build "$build/tools" --target gba_recompile --parallel "$jobs"

# ---- 2. the player builder, compiled directly (see note 2 above) ----------
echo "===== player builder ====="
g++ -O2 -std=c++20 -o "$build/gsr_builder" \
    "$collection/player_builder/builder_main.cpp" \
    "$collection/player_builder/guest_call.cpp" \
    "$collection/player_builder/block_timing.cpp" \
    "$engine/src/armv4t/interpreter.cpp" "$engine/src/armv4t/arm_decode.cpp" \
    "$engine/src/armv4t/thumb_decode.cpp" "$engine/src/armv4t/arm_ir.cpp" \
    "$engine/src/gba/sha1.cpp" \
    -I "$engine/src" -I "$engine/src/armv4t" -I "$engine/src/gba" \
    -I "$collection/player_builder" -w

# ---- 3. every corpus, from the ROM alone ----------------------------------
if [[ $regenerate -eq 1 || ! -f "$gen/main/recompiled.h" ]]; then
    echo "===== generating game code (144 corpora) ====="
    rm -rf "$work"
    "$build/gsr_builder" --rom "$rom" --data "$repo/config/usa" \
        --engine "$engine" --recompiler "$build/tools/gba_recompile" \
        --out "$repo/local/gs-out" --work "$work" --generate-only --jobs "$jobs"
fi

# ---- 4. configure and build ----------------------------------------------
echo "===== configure ====="
cmake -S "$repo" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    "-DGBARECOMP_ROOT=$engine" \
    -DGSR_BUILD_LOCAL_RUNNER=ON -DGSR_SPLIT_GAME_CODE=ON -DGSR_GAME_CODE_OPT=-Og \
    "-DGSR_GAME_CODE_ROOT=$gen" "-DGSR_GENERATED_DIR=$gen/main" \
    "-DGSR_OVERLAY_ROOT=$gen" "-DGSR_STAMPS_DIR=$gen/stamps" \
    -DGSR_ENABLE_LTO=ON -DGSR_LTO_JOBS="$jobs"
echo "===== build ====="
cmake --build "$build" --target GoldenSunRecomp --parallel "$jobs"
echo "Built $build/GoldenSunRecomp and libGoldenSunGame.so."
