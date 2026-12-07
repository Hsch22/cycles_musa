#!/usr/bin/env bash
set -euo pipefail

# Launch unmodified Blender 4.5.3 LTS or Blender 5.1.x with the Cycles MUSA CUDA-to-MUSA driver shim.
#
# Environment variables:
#   BLENDER_BIN               Path to official Blender 4.5.3 / 5.1.x binary (default: blender on PATH)
#   CYCLES_MUSA_KERNEL        Path to compiled kernel_mp_31.mubin (default: <repo>/kernel_mp_31.mubin)
#   CYCLES_MUSA_BLENDER_DEPS  Optional extra shared-lib directory for Blender runtime deps
#   MUSA_VISIBLE_DEVICES      Target MTT S5000 GPU index (default: 0)
#   CYCLES_MUSA_MAX_BLOCK_SIZE Block-size cap on integrator/shade kernels (shim default: 128)

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

BLENDER_BIN="${BLENDER_BIN:-blender}"
SHIM_DIR="${REPO_DIR}/shim"
KERNEL_PATH="${CYCLES_MUSA_KERNEL:-${REPO_DIR}/kernel_mp_31.mubin}"

if [ ! -f "${SHIM_DIR}/libcuda.so.1" ]; then
  echo "[run_blender_musa] ERROR: ${SHIM_DIR}/libcuda.so.1 not found. Run 'make -C shim' first." >&2
  exit 1
fi
if [ ! -f "${KERNEL_PATH}" ]; then
  echo "[run_blender_musa] ERROR: ${KERNEL_PATH} not found. Run 'scripts/build_kernel.sh' first." >&2
  exit 1
fi

export MUSA_VISIBLE_DEVICES="${MUSA_VISIBLE_DEVICES:-0}"
export MTHREADS_VISIBLE_DEVICES="${MTHREADS_VISIBLE_DEVICES:-$MUSA_VISIBLE_DEVICES}"
export CYCLES_MUSA_KERNEL="${KERNEL_PATH}"
export MKL_NUM_THREADS="${MKL_NUM_THREADS:-1}"

LD_PARTS=("${SHIM_DIR}")
if [ -n "${CYCLES_MUSA_BLENDER_DEPS:-}" ]; then
  LD_PARTS+=("${CYCLES_MUSA_BLENDER_DEPS}")
fi
LD_PARTS+=("/usr/local/musa/lib")
if [ -n "${LD_LIBRARY_PATH:-}" ]; then
  LD_PARTS+=("${LD_LIBRARY_PATH}")
fi
export LD_LIBRARY_PATH="$(IFS=:; echo "${LD_PARTS[*]}")"

exec "${BLENDER_BIN}" "$@"
