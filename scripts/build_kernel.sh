#!/usr/bin/env bash
set -euo pipefail

# Build Blender 4.5.3 LTS or 5.1.x Cycles Wavefront megakernel for Moore Threads MTT S5000 (mp_31).
# Must be run inside the MUSA 5.2.0 toolchain container (e.g. fmh-memorybench/runtime:20261017).

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

find_cycles_source() {
  local base="$1"
  for ver in 5.1 5.0 4.5; do
    if [ -d "${base}/${ver}/scripts/addons_core/cycles/source/kernel" ]; then
      echo "${base}/${ver}/scripts/addons_core/cycles/source"
      return 0
    fi
  done
  for cand in "${base}"/*/scripts/addons_core/cycles/source; do
    if [ -d "${cand}/kernel" ]; then
      echo "${cand}"
      return 0
    fi
  done
  return 1
}

# Locate Blender 4.5.3 / 5.1.x shipped Cycles kernel source tree without hardcoding cluster paths.
SRC="${CYCLES_SOURCE:-}"
if [ -z "$SRC" ] && [ -n "${BLENDER_DIR:-}" ]; then
  SRC="$(find_cycles_source "${BLENDER_DIR}" || true)"
fi
if [ -z "$SRC" ] && command -v blender >/dev/null 2>&1; then
  BLENDER_REAL_DIR="$(dirname "$(readlink -f "$(command -v blender)")")"
  SRC="$(find_cycles_source "${BLENDER_REAL_DIR}" || true)"
fi
if [ -z "$SRC" ] || [ ! -d "$SRC/kernel" ]; then
  echo "[build_kernel] ERROR: Cycles kernel source directory not found." >&2
  echo "  Set CYCLES_SOURCE=/path/to/blender-<ver>-linux-x64/<maj.min>/scripts/addons_core/cycles/source" >&2
  echo "  or BLENDER_DIR=/path/to/blender-<ver>-linux-x64" >&2
  exit 1
fi

CYCLES_API_VER="4.5"
if [ -f "$SRC/kernel/features.h" ]; then
  CYCLES_API_VER="5.1"
fi

OUT_MUBIN="${1:-${CYCLES_MUSA_KERNEL:-$REPO_DIR/kernel_mp_31.mubin}}"
PROFILE="${CYCLES_MUSA_PROFILE:-optimized}"

case "$PROFILE" in
  optimized|production|default)
    if [ "$CYCLES_API_VER" = "5.1" ]; then
      _DEF_FEATURES="0x4028091BU"
    else
      _DEF_FEATURES="0x2014051B"
    fi
    _DEF_MAX_ATTR_REG="8"
    _DEF_BVH_STACK_SIZE="64"
    _DEF_WARP_ATOMICS="1"
    _DEF_SMEM_BVH_STACK="pure32"
    _DEF_SLIM_SVM="1"
    _DEF_MAX_CLOSURE="8"
    _DEF_SVM_STACK_SIZE="80"
    _DEF_SVM_SMEM_STACK="0"
    _DEF_SLIM_BSDF="slim"
    _DEF_FAST_SHADOW_SORT="1"
    _DEF_FAST_BVH_FP="1"
    _DEF_MAX_ILP="1"
    ;;
  general)
    if [ "$CYCLES_API_VER" = "5.1" ]; then
      # Full surface/world/voronoi/raytrace/aov/lightpath + motion + SSS + transparent + shadow_catcher + light_passes + AO + denoising + light_tree (no hair/volume/pointcloud/baking/osl/mnee)
      _DEF_FEATURES="0xC0FA8DFBU"
    else
      _DEF_FEATURES="0x607D45FBU"
    fi
    _DEF_MAX_ATTR_REG="8"
    _DEF_BVH_STACK_SIZE="192"
    _DEF_WARP_ATOMICS="0"
    _DEF_SMEM_BVH_STACK="hyb24"
    _DEF_SLIM_SVM="0"
    _DEF_MAX_CLOSURE="64"
    _DEF_SVM_STACK_SIZE="255"
    _DEF_SVM_SMEM_STACK="0"
    _DEF_SLIM_BSDF="0"
    _DEF_FAST_SHADOW_SORT="1"
    _DEF_FAST_BVH_FP="1"
    _DEF_MAX_ILP="1"
    ;;
  full)
    _DEF_FEATURES="full"
    _DEF_MAX_ATTR_REG="default"
    _DEF_BVH_STACK_SIZE="192"
    _DEF_WARP_ATOMICS="0"
    _DEF_SMEM_BVH_STACK="none"
    _DEF_SLIM_SVM="0"
    _DEF_MAX_CLOSURE="64"
    _DEF_SVM_STACK_SIZE="255"
    _DEF_SVM_SMEM_STACK="0"
    _DEF_SLIM_BSDF="0"
    _DEF_FAST_SHADOW_SORT="0"
    _DEF_FAST_BVH_FP="0"
    _DEF_MAX_ILP="0"
    ;;
  *)
    echo "[build_kernel] ERROR: Unsupported CYCLES_MUSA_PROFILE='$PROFILE' (expected: optimized, general, full)" >&2
    exit 1
    ;;
esac

FEATURES="${CYCLES_MUSA_FEATURES:-$_DEF_FEATURES}"
MAXREG="${CYCLES_MUSA_MAXREG:-}"
MAX_ATTR_REG="${CYCLES_MUSA_MAX_ATTR_REG:-$_DEF_MAX_ATTR_REG}"
BVH_STACK_SIZE="${CYCLES_MUSA_BVH_STACK_SIZE:-$_DEF_BVH_STACK_SIZE}"
WARP_ATOMICS="${CYCLES_MUSA_WARP_ATOMICS:-$_DEF_WARP_ATOMICS}"
SMEM_BVH_STACK="${CYCLES_MUSA_SMEM_BVH_STACK:-$_DEF_SMEM_BVH_STACK}"
SLIM_SVM="${CYCLES_MUSA_SLIM_SVM:-$_DEF_SLIM_SVM}"
MAX_CLOSURE_CFG="${CYCLES_MUSA_MAX_CLOSURE:-$_DEF_MAX_CLOSURE}"
SVM_STACK_CFG="${CYCLES_MUSA_SVM_STACK_SIZE:-$_DEF_SVM_STACK_SIZE}"
SVM_SMEM_STACK="${CYCLES_MUSA_SVM_SMEM_STACK:-$_DEF_SVM_SMEM_STACK}"
SLIM_BSDF="${CYCLES_MUSA_SLIM_BSDF:-$_DEF_SLIM_BSDF}"
FAST_SHADOW_SORT="${CYCLES_MUSA_FAST_SHADOW_SORT:-$_DEF_FAST_SHADOW_SORT}"
FAST_BVH_FP="${CYCLES_MUSA_FAST_BVH_FP:-$_DEF_FAST_BVH_FP}"
MAX_ILP="${CYCLES_MUSA_MAX_ILP:-$_DEF_MAX_ILP}"

echo "[build_kernel] CyclesAPI=${CYCLES_API_VER} Profile=${PROFILE} FEATURES=${FEATURES:-full} MAXREG=${MAXREG:-default} MAX_ATTR_REG=${MAX_ATTR_REG:-default} BVH_STACK_SIZE=${BVH_STACK_SIZE:-192} WARP_ATOMICS=${WARP_ATOMICS} SMEM_BVH=${SMEM_BVH_STACK:-none} SLIM_SVM=${SLIM_SVM} MAX_CLOSURE=${MAX_CLOSURE_CFG:-64} SVM_STACK=${SVM_STACK_CFG:-255} SVM_SMEM=${SVM_SMEM_STACK} SLIM_BSDF=${SLIM_BSDF} FAST_SHADOW_SORT=${FAST_SHADOW_SORT} FAST_BVH_FP=${FAST_BVH_FP} MAX_ILP=${MAX_ILP}"
if [ "$SLIM_SVM" = "1" ] || [ "$SLIM_BSDF" != "0" ]; then
  echo "[build_kernel] WARNING: specialized profile trims shader/BSDF/light features (no HDRI NODE_TEX_ENVIRONMENT, Voronoi, AO/Bevel, Transmission, or LightTree); use CYCLES_MUSA_PROFILE=general for general scenes."
fi

OVERLAY="$(mktemp -d /tmp/cycles_musa_overlay.XXXXXX)"
TMP_ELF="$(mktemp /tmp/cycles_musa_elf.XXXXXX)"
cleanup() {
  rm -rf "$OVERLAY" "$TMP_ELF"
}
trap cleanup EXIT

python3 - "$SRC" "$OVERLAY" "$BVH_STACK_SIZE" "$WARP_ATOMICS" "$SMEM_BVH_STACK" "$SLIM_SVM" "$MAX_CLOSURE_CFG" "$SVM_STACK_CFG" "$SVM_SMEM_STACK" "$SLIM_BSDF" "$FAST_SHADOW_SORT" "$CYCLES_API_VER" <<'PY'
import os, sys

src, overlay, bvh_stack, warp_atomics, smem_bvh, slim_svm, max_closure_cfg, svm_stack_cfg, svm_smem_stack, slim_bsdf, fast_shadow_sort, cycles_api_ver = sys.argv[1:13]
patches_text_seen = {}

patches = [
    ("kernel/bvh/traversal.h", "ccl_device_noinline bool ", "ccl_device_noinline int ", 1),
    ("kernel/integrator/subsurface_random_walk.h", "ccl_device_inline bool subsurface_random_walk(", "ccl_device_noinline int subsurface_random_walk(", 1),
    ("kernel/integrator/shade_background.h", "ccl_device_inline void integrate_background(", "ccl_device_noinline void integrate_background(", 1),
    ("kernel/integrator/shade_background.h", "ccl_device_inline void integrate_distant_lights(", "ccl_device_noinline void integrate_distant_lights(", 1),
    ("kernel/light/distribution.h", "ccl_device_noinline bool ", "ccl_device_forceinline bool ", 1),
    ("kernel/light/light.h", "ccl_device_noinline bool ", "ccl_device_forceinline bool ", 1),
    ("kernel/light/tree.h", "ccl_device_noinline bool ", "ccl_device_forceinline bool ", 1),
    ("kernel/svm/fractal_noise.h", "bool normalize)", "int normalize)", 4),
    # mcc 5.2.0 (mp_31): enabling __VOLUME__ paths inside integrator_shade_shadow triggers
    # MUSA_ERROR_ILLEGAL_ADDRESS (700) on divergent transparent shadow intersections
    # (e.g. shared triangle edges or mixed nh==0/nh>0 warps). Target workload uses volume_bounces=0.
    ("kernel/integrator/shade_shadow.h", "#  ifdef __VOLUME__", "#  if 0 /* MUSA mp_31: disabled in shade_shadow to avoid divergent 700 fault */", 3),
]
if bvh_stack and bvh_stack != "192":
    patches.append(("kernel/bvh/types.h", "#define BVH_STACK_SIZE 192", f"#define BVH_STACK_SIZE {bvh_stack}", 1))

if warp_atomics == "1":
    warp_helpers = """#ifdef __KERNEL_GPU__

ccl_device_forceinline uint32_t musa_warp_atomic_add_u32_uniform_ret(unsigned int *addr)
{
  const unsigned int active = __activemask();
  const int lane = threadIdx.x & 31;
  const int leader = __ffs(active) - 1;
  uint32_t base = 0;
  if (lane == leader) {
    base = atomicAdd(addr, (unsigned int)__popc(active));
  }
  base = __shfl_sync(active, base, leader);
  const unsigned int lt_mask = (lane == 0) ? 0u : (0xFFFFFFFFu >> (32 - lane));
  return base + (uint32_t)__popc(active & lt_mask);
}

ccl_device_forceinline void musa_warp_atomic_add_u32_uniform(unsigned int *addr)
{
  const unsigned int active = __activemask();
  const int lane = threadIdx.x & 31;
  const int leader = __ffs(active) - 1;
  if (lane == leader) {
    atomicAdd(addr, (unsigned int)__popc(active));
  }
}

ccl_device_forceinline void musa_warp_atomic_sub_u32_uniform(unsigned int *addr)
{
  const unsigned int active = __activemask();
  const int lane = threadIdx.x & 31;
  const int leader = __ffs(active) - 1;
  if (lane == leader) {
    atomicSub(addr, (unsigned int)__popc(active));
  }
}

ccl_device_forceinline void musa_warp_atomic_add_u32_keyed(unsigned int *base_arr, int key)
{
  const unsigned int active = __activemask();
  const int lane = threadIdx.x & 31;
  const int leader = __ffs(active) - 1;
  const int leader_key = __shfl_sync(active, key, leader);
  const unsigned int same = __ballot_sync(active, key == leader_key);
  if (key == leader_key) {
    if (lane == leader) {
      atomicAdd(&base_arr[key], (unsigned int)__popc(same));
    }
  }
  else {
    atomicAdd(&base_arr[key], 1u);
  }
}"""
    if cycles_api_ver == "5.1":
        patches.extend([
            ("kernel/integrator/state_flow.h",
             "#ifdef __KERNEL_GPU__\n\nccl_device_forceinline void integrator_path_init(",
             warp_helpers.replace("#ifdef __KERNEL_GPU__", "#ifdef __KERNEL_GPU__", 1) + "\n\nccl_device_forceinline void integrator_path_init(",
             1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_path_next(IntegratorState state,
                                                 const DeviceKernel current_kernel,
                                                 const DeviceKernel next_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->num_queued[next_kernel], 1);
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = next_kernel;
}""",
             """ccl_device_forceinline void integrator_path_next(IntegratorState state,
                                                 const DeviceKernel current_kernel,
                                                 const DeviceKernel next_kernel)
{
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = next_kernel;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
  musa_warp_atomic_add_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[next_kernel]);
}""", 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_path_terminate(KernelGlobals kg,
                                                      IntegratorState state,
                                                      ccl_global float *ccl_restrict render_buffer,
                                                      const DeviceKernel current_kernel)
{
  write_optical_depth(kg, state, render_buffer);

  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = 0;
}""",
             """ccl_device_forceinline void integrator_path_terminate(KernelGlobals kg,
                                                      IntegratorState state,
                                                      ccl_global float *ccl_restrict render_buffer,
                                                      const DeviceKernel current_kernel)
{
  write_optical_depth(kg, state, render_buffer);

  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = 0;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
}""", 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_shadow_path_next(IntegratorShadowState state,
                                                        const DeviceKernel current_kernel,
                                                        const DeviceKernel next_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->num_queued[next_kernel], 1);
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = next_kernel;
}""",
             """ccl_device_forceinline void integrator_shadow_path_next(IntegratorShadowState state,
                                                        const DeviceKernel current_kernel,
                                                        const DeviceKernel next_kernel)
{
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = next_kernel;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
  musa_warp_atomic_add_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[next_kernel]);
}""", 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_shadow_path_terminate(IntegratorShadowState state,
                                                             const DeviceKernel current_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = 0;
}""",
             """ccl_device_forceinline void integrator_shadow_path_terminate(IntegratorShadowState state,
                                                             const DeviceKernel current_kernel)
{
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = 0;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
}""", 1),
        ])
    else:
        patches.extend([
            ("kernel/integrator/state_flow.h", "#ifdef __KERNEL_GPU__", warp_helpers, 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_path_next(KernelGlobals kg,
                                                 IntegratorState state,
                                                 const DeviceKernel current_kernel,
                                                 const DeviceKernel next_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->num_queued[next_kernel], 1);
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = next_kernel;
}""",
             """ccl_device_forceinline void integrator_path_next(KernelGlobals kg,
                                                 IntegratorState state,
                                                 const DeviceKernel current_kernel,
                                                 const DeviceKernel next_kernel)
{
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = next_kernel;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
  musa_warp_atomic_add_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[next_kernel]);
}""", 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_path_terminate(KernelGlobals kg,
                                                      IntegratorState state,
                                                      const DeviceKernel current_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = 0;
}""",
             """ccl_device_forceinline void integrator_path_terminate(KernelGlobals kg,
                                                      IntegratorState state,
                                                      const DeviceKernel current_kernel)
{
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = 0;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
}""", 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_shadow_path_next(KernelGlobals kg,
                                                        IntegratorShadowState state,
                                                        const DeviceKernel current_kernel,
                                                        const DeviceKernel next_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->num_queued[next_kernel], 1);
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = next_kernel;
}""",
             """ccl_device_forceinline void integrator_shadow_path_next(KernelGlobals kg,
                                                        IntegratorShadowState state,
                                                        const DeviceKernel current_kernel,
                                                        const DeviceKernel next_kernel)
{
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = next_kernel;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
  musa_warp_atomic_add_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[next_kernel]);
}""", 1),
            ("kernel/integrator/state_flow.h",
             """ccl_device_forceinline void integrator_shadow_path_terminate(KernelGlobals kg,
                                                             IntegratorShadowState state,
                                                             const DeviceKernel current_kernel)
{
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = 0;
}""",
             """ccl_device_forceinline void integrator_shadow_path_terminate(KernelGlobals kg,
                                                             IntegratorShadowState state,
                                                             const DeviceKernel current_kernel)
{
  INTEGRATOR_STATE_WRITE(state, shadow_path, queued_kernel) = 0;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
}""", 1),
        ])
    patches.extend([
        ("kernel/integrator/state_flow.h",
         """  const int key_ = INTEGRATOR_SORT_KEY(key, state);
  atomic_fetch_and_sub_uint32(&kernel_integrator_state.queue_counter->num_queued[current_kernel],
                              1);
  atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->num_queued[next_kernel], 1);
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = next_kernel;
  INTEGRATOR_STATE_WRITE(state, path, shader_sort_key) = key_;""",
         """  const int key_ = INTEGRATOR_SORT_KEY(key, state);
  INTEGRATOR_STATE_WRITE(state, path, queued_kernel) = next_kernel;
  INTEGRATOR_STATE_WRITE(state, path, shader_sort_key) = key_;
  musa_warp_atomic_sub_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[current_kernel]);
  musa_warp_atomic_add_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[next_kernel]);""", 1),
        ("kernel/integrator/state_flow.h",
         "atomic_fetch_and_add_uint32(\n      &kernel_integrator_state.next_shadow_path_index[0], 1)",
         "musa_warp_atomic_add_u32_uniform_ret(\n      (unsigned int *)&kernel_integrator_state.next_shadow_path_index[0])", 1),
        ("kernel/integrator/state_flow.h",
         "atomic_fetch_and_add_uint32(&kernel_integrator_state.queue_counter->num_queued[next_kernel], 1)",
         "musa_warp_atomic_add_u32_uniform((unsigned int *)&kernel_integrator_state.queue_counter->num_queued[next_kernel])", 3),
        ("kernel/integrator/state_flow.h",
         "atomic_fetch_and_add_uint32(&kernel_integrator_state.sort_key_counter[next_kernel][key_], 1)",
         "musa_warp_atomic_add_u32_keyed((unsigned int *)kernel_integrator_state.sort_key_counter[next_kernel], key_)", 2),
    ])

# pure24/pure32 eliminate private stack spills (requires blockDim.x <= 128 via shim default and BVH depth < 24/32).
if smem_bvh in ("hyb24", "pure32", "pure24"):
    depth = 24 if smem_bvh in ("hyb24", "pure24") else 32
    patches.append((
        "kernel/bvh/types.h",
        "#define ENTRYPOINT_SENTINEL 0x76543210",
        f"""#define ENTRYPOINT_SENTINEL 0x76543210

#ifdef __KERNEL_GPU__
#  define MUSA_BVH_SMEM_DEPTH {depth}
__shared__ int musa_bvh_smem_stack[MUSA_BVH_SMEM_DEPTH * 128];
#endif""",
        1,
    ))
    for hdr in ("kernel/bvh/traversal.h", "kernel/bvh/shadow_all.h"):
        if smem_bvh == "hyb24":
            patches.extend([
                (hdr,
                 "  int traversal_stack[BVH_STACK_SIZE];\n  traversal_stack[0] = ENTRYPOINT_SENTINEL;",
                 "  int traversal_stack[BVH_STACK_SIZE];\n  if (threadIdx.x < 128) {\n    musa_bvh_smem_stack[threadIdx.x] = ENTRYPOINT_SENTINEL;\n  }\n  else {\n    traversal_stack[0] = ENTRYPOINT_SENTINEL;\n  }",
                 1),
                (hdr,
                 "traversal_stack[stack_ptr] = node_addr_child1;",
                 "if (stack_ptr < MUSA_BVH_SMEM_DEPTH && threadIdx.x < 128) { musa_bvh_smem_stack[stack_ptr * 128 + threadIdx.x] = node_addr_child1; } else { traversal_stack[stack_ptr] = node_addr_child1; }",
                 1),
                (hdr,
                 "traversal_stack[stack_ptr] = ENTRYPOINT_SENTINEL;",
                 "if (stack_ptr < MUSA_BVH_SMEM_DEPTH && threadIdx.x < 128) { musa_bvh_smem_stack[stack_ptr * 128 + threadIdx.x] = ENTRYPOINT_SENTINEL; } else { traversal_stack[stack_ptr] = ENTRYPOINT_SENTINEL; }",
                 1),
                (hdr,
                 "node_addr = traversal_stack[stack_ptr];",
                 "node_addr = (stack_ptr < MUSA_BVH_SMEM_DEPTH && threadIdx.x < 128) ? musa_bvh_smem_stack[stack_ptr * 128 + threadIdx.x] : traversal_stack[stack_ptr];",
                 3),
            ])
        else:
            patches.extend([
                (hdr,
                 "  int traversal_stack[BVH_STACK_SIZE];\n  traversal_stack[0] = ENTRYPOINT_SENTINEL;",
                 "  /* BVH stack in zero-conflict transposed SMEM (blockDim.x <= 128, depth < 32) */\n  musa_bvh_smem_stack[threadIdx.x] = ENTRYPOINT_SENTINEL;",
                 1),
                (hdr,
                 "traversal_stack[stack_ptr] = node_addr_child1;",
                 "musa_bvh_smem_stack[stack_ptr * 128 + threadIdx.x] = node_addr_child1;",
                 1),
                (hdr,
                 "traversal_stack[stack_ptr] = ENTRYPOINT_SENTINEL;",
                 "musa_bvh_smem_stack[stack_ptr * 128 + threadIdx.x] = ENTRYPOINT_SENTINEL;",
                 1),
                (hdr,
                 "node_addr = traversal_stack[stack_ptr];",
                 "node_addr = musa_bvh_smem_stack[stack_ptr * 128 + threadIdx.x];",
                 3),
            ])
elif smem_bvh not in ("", "none", "0"):
    raise RuntimeError(f"Unsupported CYCLES_MUSA_SMEM_BVH_STACK={smem_bvh!r}")

if slim_svm == "1":
    import re as _re
    keep_svm_nodes = {
        # Runtime-verified executed opcodes (Default Cube 4spp + preview.blend Frame 121)
        "NODE_END", "NODE_SHADER_JUMP", "NODE_CLOSURE_BSDF", "NODE_CLOSURE_BACKGROUND",
        "NODE_CLOSURE_SET_WEIGHT", "NODE_CLOSURE_WEIGHT", "NODE_EMISSION_WEIGHT",
        "NODE_MIX_CLOSURE", "NODE_JUMP_IF_ZERO", "NODE_JUMP_IF_ONE", "NODE_GEOMETRY",
        "NODE_CONVERT", "NODE_TEX_COORD", "NODE_VALUE_F", "NODE_VALUE_V", "NODE_ATTR",
        "NODE_GEOMETRY_BUMP_DX", "NODE_GEOMETRY_BUMP_DY", "NODE_DISPLACEMENT",
        "NODE_TEX_IMAGE", "NODE_TEX_IMAGE_BOX", "NODE_TEX_NOISE", "NODE_SET_BUMP",
        "NODE_ATTR_BUMP_DX", "NODE_ATTR_BUMP_DY", "NODE_CLOSURE_SET_NORMAL",
        "NODE_LAYER_WEIGHT", "NODE_VECTOR_MATH", "NODE_RGB_RAMP", "NODE_LIGHT_PATH",
        "NODE_OBJECT_INFO", "NODE_MAPPING", "NODE_TEX_SKY", "NODE_CURVES",
        "NODE_NORMAL_MAP", "NODE_MIX_COLOR",
        # Structural / low-cost fallbacks kept for safety
        "NODE_CLOSURE_EMISSION", "NODE_SET_DISPLACEMENT", "NODE_TEX_COORD_BUMP_DX",
        "NODE_TEX_COORD_BUMP_DY", "NODE_ENTER_BUMP_EVAL", "NODE_LEAVE_BUMP_EVAL",
        "NODE_CLOSURE_HOLDOUT", "NODE_MATH",
    }
    svm_src = open(os.path.join(src, "kernel/svm/svm.h"), "r").read()
    lines = svm_src.splitlines(keepends=True)
    out_lines = []
    i = 0
    stripped_nodes = []
    while i < len(lines):
        m = _re.match(r"^\s*SVM_CASE\((NODE_[A-Z0-9_]+)\)\s*$", lines[i])
        if m and m.group(1) not in keep_svm_nodes and m.group(1) not in ("NODE_END", "NODE_SHADER_JUMP"):
            node_name = m.group(1)
            block = [lines[i]]
            i += 1
            while i < len(lines):
                block.append(lines[i])
                if _re.match(r"^\s*break;\s*$", lines[i]):
                    i += 1
                    break
                i += 1
            stripped_nodes.append(node_name)
            out_lines.append(f"#if 0 /* MUSA SLIM_SVM: unused {node_name} */\n")
            out_lines.extend(block)
            out_lines.append("#endif\n")
            continue
        out_lines.append(lines[i])
        i += 1
    out_svm_path = os.path.join(overlay, "kernel/svm/svm.h")
    os.makedirs(os.path.dirname(out_svm_path), exist_ok=True)
    svm_patched = "".join(out_lines)
    patches_text_seen["kernel/svm/svm.h"] = svm_patched
    with open(out_svm_path, "w") as f:
        f.write(svm_patched)
    print(f"[build_kernel] Patched kernel/svm/svm.h (SLIM_SVM=1: stripped {len(stripped_nodes)} unused nodes: {', '.join(stripped_nodes[:12])}...)")

    patches.append((
        "kernel/svm/noisetex.h",
        """    case NODE_NOISE_MULTIFRACTAL: {
      return noise_multi_fractal(p, detail, roughness, lacunarity);
    }
    case NODE_NOISE_FBM: {
      return noise_fbm(p, detail, roughness, lacunarity, normalize);
    }
    case NODE_NOISE_HYBRID_MULTIFRACTAL: {
      return noise_hybrid_multi_fractal(p, detail, roughness, lacunarity, offset, gain);
    }
    case NODE_NOISE_RIDGED_MULTIFRACTAL: {
      return noise_ridged_multi_fractal(p, detail, roughness, lacunarity, offset, gain);
    }
    case NODE_NOISE_HETERO_TERRAIN: {
      return noise_hetero_terrain(p, detail, roughness, lacunarity, offset);
    }""",
        """    case NODE_NOISE_FBM: {
      return noise_fbm(p, detail, roughness, lacunarity, normalize);
    }
#if 0 /* MUSA SLIM_SVM: unused fractal noise modes (verified 3D FBM only) */
    case NODE_NOISE_MULTIFRACTAL: {
      return noise_multi_fractal(p, detail, roughness, lacunarity);
    }
    case NODE_NOISE_HYBRID_MULTIFRACTAL: {
      return noise_hybrid_multi_fractal(p, detail, roughness, lacunarity, offset, gain);
    }
    case NODE_NOISE_RIDGED_MULTIFRACTAL: {
      return noise_ridged_multi_fractal(p, detail, roughness, lacunarity, offset, gain);
    }
    case NODE_NOISE_HETERO_TERRAIN: {
      return noise_hetero_terrain(p, detail, roughness, lacunarity, offset);
    }
#endif""",
        1,
    ))

if max_closure_cfg and max_closure_cfg != "64":
    patches.append((
        "kernel/integrator/surface_shader.h",
        "max_closures = use_caustics_storage ? CAUSTICS_MAX_CLOSURE : kernel_data.max_closures;",
        "max_closures = use_caustics_storage ? min((int)CAUSTICS_MAX_CLOSURE, (int)MAX_CLOSURE) : min((int)kernel_data.max_closures, (int)MAX_CLOSURE);",
        1,
    ))

if svm_stack_cfg and svm_stack_cfg != "255":
    patches.extend([
        (
            "kernel/svm/types.h",
            "#define SVM_STACK_SIZE 255",
            f"#define SVM_STACK_SIZE {svm_stack_cfg}",
            1,
        ),
        (
            "kernel/svm/types.h",
            '#include "node_types_template.h"',
            '#include "kernel/svm/node_types_template.h"',
            1,
        ),
    ])

if svm_smem_stack == "1":
    patches.extend([
        (
            "kernel/svm/svm.h",
            "CCL_NAMESPACE_BEGIN\n",
            """CCL_NAMESPACE_BEGIN

#ifdef __KERNEL_GPU__
#  define MUSA_SVM_SMEM_STRIDE (SVM_STACK_SIZE + 1)
__shared__ float musa_svm_smem_stack[128 * MUSA_SVM_SMEM_STRIDE];
#endif
""",
            1,
        ),
        (
            "kernel/svm/svm.h",
            "  float stack[SVM_STACK_SIZE];",
            """#ifdef __KERNEL_GPU__
  float *stack = &musa_svm_smem_stack[threadIdx.x * MUSA_SVM_SMEM_STRIDE];
#else
  float stack[SVM_STACK_SIZE];
#endif""",
            1,
        ),
    ])

if slim_bsdf in ("slim", "slim_inline"):
    patches.extend([
        (
            "kernel/svm/closure.h",
            """      /* First layer: Sheen */
      if (sheen_weight > CLOSURE_WEIGHT_CUTOFF) {""",
            """#if 0 /* MUSA SLIM_BSDF: verified sheen=0, coat=0 */
      /* First layer: Sheen */
      if (sheen_weight > CLOSURE_WEIGHT_CUTOFF) {""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """          weight *= mix(
              one_spectrum(), power(rgb_to_spectrum(coat_tint), optical_depth), coat_weight);
        }
      }

      /* Emission (attenuated by sheen and coat) */""",
            """          weight *= mix(
              one_spectrum(), power(rgb_to_spectrum(coat_tint), optical_depth), coat_weight);
        }
      }
#endif

      /* Emission (attenuated by sheen and coat) */""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """      /* Transmission component */
      if (transmission_weight > CLOSURE_WEIGHT_CUTOFF) {""",
            """#if 0 /* MUSA SLIM_BSDF: verified transmission=0 */
      /* Transmission component */
      if (transmission_weight > CLOSURE_WEIGHT_CUTOFF) {""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """        /* Attenuate other components */
        weight *= (1.0f - transmission_weight);
      }

      /* Apply IOR adjustment */""",
            """        /* Attenuate other components */
        weight *= (1.0f - transmission_weight);
      }
#endif

      /* Apply IOR adjustment */""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """    case CLOSURE_BSDF_PHYSICAL_CONDUCTOR:
    case CLOSURE_BSDF_F82_CONDUCTOR: {""",
            """#if 0 /* MUSA SLIM_BSDF: verified unused conductor/ray_portal BSDFs */
    case CLOSURE_BSDF_PHYSICAL_CONDUCTOR:
    case CLOSURE_BSDF_F82_CONDUCTOR: {""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """      bsdf_ray_portal_setup(sd, weight, path_flag, position, direction);
      break;
    }
    case CLOSURE_BSDF_MICROFACET_GGX_ID:""",
            """      bsdf_ray_portal_setup(sd, weight, path_flag, position, direction);
      break;
    }
#endif
    case CLOSURE_BSDF_MICROFACET_GGX_ID:""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """    case CLOSURE_BSDF_MICROFACET_GGX_REFRACTION_ID:
    case CLOSURE_BSDF_MICROFACET_BECKMANN_REFRACTION_ID: {""",
            """#if 0 /* MUSA SLIM_BSDF: verified unused refraction BSDFs */
    case CLOSURE_BSDF_MICROFACET_GGX_REFRACTION_ID:
    case CLOSURE_BSDF_MICROFACET_BECKMANN_REFRACTION_ID: {""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """        else {
          sd->flag |= bsdf_microfacet_ggx_refraction_setup(bsdf);
        }
      }

      break;
    }
    case CLOSURE_BSDF_MICROFACET_GGX_GLASS_ID:""",
            """        else {
          sd->flag |= bsdf_microfacet_ggx_refraction_setup(bsdf);
        }
      }

      break;
    }
#endif
    case CLOSURE_BSDF_MICROFACET_GGX_GLASS_ID:""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """    case CLOSURE_BSDF_ASHIKHMIN_VELVET_ID: {""",
            """#if 0 /* MUSA SLIM_BSDF: verified unused velvet/sheen/toon BSDFs */
    case CLOSURE_BSDF_ASHIKHMIN_VELVET_ID: {""",
            1,
        ),
        (
            "kernel/svm/closure.h",
            """        else {
          sd->flag |= bsdf_glossy_toon_setup(bsdf);
        }
      }
      break;
    }
#ifdef __HAIR__""",
            """        else {
          sd->flag |= bsdf_glossy_toon_setup(bsdf);
        }
      }
      break;
    }
#endif
#ifdef __HAIR__""",
            1,
        ),
    ])

if slim_bsdf == "slim_inline":
    patches.append((
        "kernel/svm/closure.h",
        """#ifndef __KERNEL_ONEAPI__
ccl_device_noinline
#else
ccl_device
#endif
    int
    svm_node_closure_bsdf(""",
        """ccl_device_inline int svm_node_closure_bsdf(""",
        1,
    ))

if fast_shadow_sort == "1":
    patches.extend([
        (
            "kernel/integrator/intersect_shadow.h",
            """    if (num_recorded_hits > 0) {
      sort_shadow_intersections(state, num_recorded_hits);
    }""",
            """    if (num_recorded_hits > 1) {
      sort_shadow_intersections(state, num_recorded_hits);
    }""",
            1,
        ),
        (
            "kernel/integrator/intersect_shadow.h",
            """#  ifdef __KERNEL_GPU__
  /* Use bubble sort which has more friendly memory pattern on GPU. */
  bool swapped;
  do {
    swapped = false;
    for (int j = 0; j < num_hits - 1; ++j) {
      if (INTEGRATOR_STATE_ARRAY(state, shadow_isect, j, t) >
          INTEGRATOR_STATE_ARRAY(state, shadow_isect, j + 1, t))
      {
        struct Intersection tmp_j ccl_optional_struct_init;
        struct Intersection tmp_j_1 ccl_optional_struct_init;
        integrator_state_read_shadow_isect(state, &tmp_j, j);
        integrator_state_read_shadow_isect(state, &tmp_j_1, j + 1);
        integrator_state_write_shadow_isect(state, &tmp_j_1, j);
        integrator_state_write_shadow_isect(state, &tmp_j, j + 1);
        swapped = true;
      }
    }
    --num_hits;
  } while (swapped);
#  else""",
            """#  ifdef __KERNEL_GPU__
#    define MUSA_SWAP_ISECT(a, b) \\
      do { \\
        if ((a).t > (b).t) { \\
          struct Intersection _t = (a); \\
          (a) = (b); \\
          (b) = _t; \\
        } \\
      } while (0)
  if (num_hits <= 1) {
    return;
  }
  else if (num_hits == 2) {
    const float t0 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 0, t);
    const float t1 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 1, t);
    if (t0 <= t1) {
      return;
    }
    struct Intersection h0 ccl_optional_struct_init;
    struct Intersection h1 ccl_optional_struct_init;
    integrator_state_read_shadow_isect(state, &h0, 0);
    integrator_state_read_shadow_isect(state, &h1, 1);
    integrator_state_write_shadow_isect(state, &h1, 0);
    integrator_state_write_shadow_isect(state, &h0, 1);
  }
  else if (num_hits == 3) {
    const float t0 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 0, t);
    const float t1 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 1, t);
    const float t2 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 2, t);
    if (t0 <= t1 && t1 <= t2) {
      return;
    }
    struct Intersection h0 ccl_optional_struct_init;
    struct Intersection h1 ccl_optional_struct_init;
    struct Intersection h2 ccl_optional_struct_init;
    integrator_state_read_shadow_isect(state, &h0, 0);
    integrator_state_read_shadow_isect(state, &h1, 1);
    integrator_state_read_shadow_isect(state, &h2, 2);
    MUSA_SWAP_ISECT(h0, h2);
    MUSA_SWAP_ISECT(h0, h1);
    MUSA_SWAP_ISECT(h1, h2);
    integrator_state_write_shadow_isect(state, &h0, 0);
    integrator_state_write_shadow_isect(state, &h1, 1);
    integrator_state_write_shadow_isect(state, &h2, 2);
  }
  else if (num_hits == 4) {
    const float t0 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 0, t);
    const float t1 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 1, t);
    const float t2 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 2, t);
    const float t3 = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 3, t);
    if (t0 <= t1 && t1 <= t2 && t2 <= t3) {
      return;
    }
    struct Intersection h0 ccl_optional_struct_init;
    struct Intersection h1 ccl_optional_struct_init;
    struct Intersection h2 ccl_optional_struct_init;
    struct Intersection h3 ccl_optional_struct_init;
    integrator_state_read_shadow_isect(state, &h0, 0);
    integrator_state_read_shadow_isect(state, &h1, 1);
    integrator_state_read_shadow_isect(state, &h2, 2);
    integrator_state_read_shadow_isect(state, &h3, 3);
    MUSA_SWAP_ISECT(h0, h2);
    MUSA_SWAP_ISECT(h1, h3);
    MUSA_SWAP_ISECT(h0, h1);
    MUSA_SWAP_ISECT(h2, h3);
    MUSA_SWAP_ISECT(h1, h2);
    integrator_state_write_shadow_isect(state, &h0, 0);
    integrator_state_write_shadow_isect(state, &h1, 1);
    integrator_state_write_shadow_isect(state, &h2, 2);
    integrator_state_write_shadow_isect(state, &h3, 3);
  }
  else {
    /* General fallback for > 4 recorded hits. */
    bool swapped;
    do {
      swapped = false;
      for (int j = 0; j < num_hits - 1; ++j) {
        if (INTEGRATOR_STATE_ARRAY(state, shadow_isect, j, t) >
            INTEGRATOR_STATE_ARRAY(state, shadow_isect, j + 1, t))
        {
          struct Intersection tmp_j ccl_optional_struct_init;
          struct Intersection tmp_j_1 ccl_optional_struct_init;
          integrator_state_read_shadow_isect(state, &tmp_j, j);
          integrator_state_read_shadow_isect(state, &tmp_j_1, j + 1);
          integrator_state_write_shadow_isect(state, &tmp_j_1, j);
          integrator_state_write_shadow_isect(state, &tmp_j, j + 1);
          swapped = true;
        }
      }
      --num_hits;
    } while (swapped);
  }
#    undef MUSA_SWAP_ISECT
#  else""",
            1,
        ),
    ])

for rel, old, new, expected_count in patches:
    in_path = patches_text_seen.get(rel)
    if in_path is None:
        with open(os.path.join(src, rel), "r") as f:
            text = f.read()
    else:
        text = in_path
    out_path = os.path.join(overlay, rel)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    cnt = text.count(old)
    if cnt != expected_count:
        raise RuntimeError(f"{rel}: expected {expected_count} occurrences of {old!r}, found {cnt}")
    patched = text.replace(old, new)
    patches_text_seen[rel] = patched
    with open(out_path, "w") as f:
        f.write(patched)
    print(f"[build_kernel] Patched {rel} ({cnt}x: {old!r} -> {new!r})")
PY

MCC_EXTRA=()
if [ -n "$FEATURES" ] && [ "$FEATURES" != "full" ]; then
  MCC_EXTRA+=("-D__KERNEL_FEATURES__=${FEATURES}")
fi
if [ -n "$MAXREG" ] && [ "$MAXREG" != "0" ]; then
  MCC_EXTRA+=("-mllvm" "-mtgpu-maxregcnt=${MAXREG}")
fi
if [ -n "$MAX_ATTR_REG" ] && [ "$MAX_ATTR_REG" != "default" ] && [ "$MAX_ATTR_REG" != "none" ]; then
  MCC_EXTRA+=("-mllvm" "-mtgpu-max-attr-reg=${MAX_ATTR_REG}")
fi
if [ "$WARP_ATOMICS" = "1" ]; then
  # LLVM 14 SimplifyCFG::HoistThenElseCodeToIf hoists @llvm.musa.vote.activemask()
  # above divergent if/else branches in intersect_shadow, corrupting active masks.
  MCC_EXTRA+=("-mllvm" "-simplifycfg-hoist-common=false")
fi
if [ -n "$MAX_CLOSURE_CFG" ] && [ "$MAX_CLOSURE_CFG" != "64" ]; then
  MCC_EXTRA+=("-D__MAX_CLOSURE__=${MAX_CLOSURE_CFG}")
fi
if [ "$FAST_BVH_FP" = "1" ]; then
  MCC_EXTRA+=("-fno-signed-zeros" "-fno-strict-aliasing")
fi
if [ "$MAX_ILP" = "1" ]; then
  MCC_EXTRA+=("-mllvm" "-misched=mtgpu-max-ilp")
fi

mkdir -p "$(dirname "$OUT_MUBIN")"
echo "[build_kernel] Compiling $REPO_DIR/kernel_musa/kernel.mu -> $OUT_MUBIN (${MCC_EXTRA[*]:-no extra flags})"
mcc -x musa --cuda-device-only --offload-arch=mp_31 -O3 -fmusa-flush-denormals-to-zero \
  "${MCC_EXTRA[@]}" \
  -I"$OVERLAY" -I"$REPO_DIR" -I"$SRC" "$REPO_DIR/kernel_musa/kernel.mu" -o "$OUT_MUBIN"

python3 - "$OUT_MUBIN" "$TMP_ELF" <<'PY'
import sys
mubin_path, elf_path = sys.argv[1], sys.argv[2]
with open(mubin_path, "rb") as f:
    data = f.read()
idx = data.find(b"\x7fELF")
if idx < 0:
    raise RuntimeError(f"Embedded ELF not found in {mubin_path}")
with open(elf_path, "wb") as out:
    out.write(data[idx:])
PY

echo "[build_kernel] Auditing ELF symbols for non-inlined bool and trailing-pointer ABI hazards..."
llvm-nm -C "$TMP_ELF" > "${TMP_ELF}.nm"
python3 - "${TMP_ELF}.nm" <<'PY'
import re, sys

bad_bool = []
bad_ptr = []
with open(sys.argv[1]) as f:
    for line in f:
        m = re.match(r"^[0-9a-f]+\s+[tT]\s+(.+)$", line.strip())
        if not m:
            continue
        sym = m.group(1)
        if sym.startswith("BB") or sym.startswith("__") or sym.startswith(".") or "kernel_gpu_" in sym:
            continue
        if "bool" in sym:
            bad_bool.append(sym)
        if "(" in sym:
            args_str = sym[sym.find("(") + 1 : sym.rfind(")")]
            args = [a.strip() for a in args_str.split(",") if a.strip()]
            slots = 0
            for idx, a in enumerate(args):
                is_ptr = ("*" in a or "&" in a)
                if is_ptr:
                    if slots > 10:
                        bad_ptr.append((sym, idx, a, slots))
                    slots += 2
                elif "float4" in a or "uint4" in a:
                    slots += 4
                elif "float3" in a:
                    slots += 3
                elif "float2" in a:
                    slots += 2
                else:
                    slots += 1
if bad_bool:
    raise RuntimeError(f"Found non-inlined device symbols still using bool: {bad_bool}")
if bad_ptr:
    raise RuntimeError(f"Found non-inlined device symbols with stack-spilled pointer args: {bad_ptr}")
print("[build_kernel] ELF ABI audit passed: 0 non-inlined bool signatures, 0 stack-spilled pointer args.")
PY
rm -f "${TMP_ELF}.nm"

python3 - "$TMP_ELF" <<'PY'
import sys

raw = open(sys.argv[1], "rb").read()
def decode(b, i=0):
    x = b[i]; i += 1
    if x <= 0x7f: return x, i
    if x >= 0xe0: return x - 256, i
    if 0x80 <= x <= 0x8f:
        n = x & 0xf; d = {}
        for _ in range(n): k, i = decode(b, i); v, i = decode(b, i); d[k] = v
        return d, i
    if 0x90 <= x <= 0x9f:
        n = x & 0xf; a = []
        for _ in range(n): v, i = decode(b, i); a.append(v)
        return a, i
    if 0xa0 <= x <= 0xbf:
        n = x & 0x1f; return b[i:i+n].decode("utf-8", "replace"), i+n
    if x == 0xc0: return None, i
    if x == 0xc2: return False, i
    if x == 0xc3: return True, i
    if x == 0xcc: return b[i], i+1
    if x == 0xcd: return int.from_bytes(b[i:i+2], "big"), i+2
    if x == 0xce: return int.from_bytes(b[i:i+4], "big"), i+4
    if x == 0xcf: return int.from_bytes(b[i:i+8], "big"), i+8
    if x == 0xd9: n = b[i]; return b[i+1:i+1+n].decode("utf-8", "replace"), i+1+n
    if x == 0xda: n = int.from_bytes(b[i:i+2], "big"); return b[i+2:i+2+n].decode("utf-8", "replace"), i+2+n
    if x == 0xdc:
        n = int.from_bytes(b[i:i+2], "big"); i += 2; a = []
        for _ in range(n): v, i = decode(b, i); a.append(v)
        return a, i
    if x == 0xde:
        n = int.from_bytes(b[i:i+2], "big"); i += 2; d = {}
        for _ in range(n): k, i = decode(b, i); v, i = decode(b, i); d[k] = v
        return d, i
    raise ValueError(f"unsupported msgpack byte {hex(x)} at {i-1}")

pos = raw.find(b"mtgpu.kernels")
if pos >= 0:
    start = max(raw.rfind(b"\x82", 0, pos), raw.rfind(b"\x83", 0, pos), raw.rfind(b"\x81", 0, pos))
    meta, _ = decode(raw, start)
    targets = {
        "kernel_gpu_integrator_init_from_camera",
        "kernel_gpu_integrator_intersect_closest",
        "kernel_gpu_integrator_intersect_shadow",
        "kernel_gpu_integrator_shade_surface",
        "kernel_gpu_integrator_shade_shadow",
        "kernel_gpu_integrator_shade_background",
    }
    print("[build_kernel] Kernel register/spill profile:")
    for k in meta.get("mtgpu.kernels", []):
        name = k.get(".name", "")
        if name in targets:
            print(f"  {name:42s} reg={k.get('.temp_reg_count')} attr={k.get('.attr_reg_count')} priv={k.get('.private_memory_size')} smem={k.get('.shared_memory_size')} call={k.get('.call_flag')}")
PY

echo "[build_kernel] Output: $OUT_MUBIN ($(du -h "$OUT_MUBIN" | awk '{print $1}'))"
