<div align="center">

# Cycles MUSA (`cycles_musa`)

**Run unmodified official Blender 4.5.3 LTS & 5.1.x Cycles GPU Wavefront path tracing on Moore Threads MTT S5000 (`mp_31`, 80 GiB) via MUSA 5.2.0**

[![Blender](https://img.shields.io/badge/Blender-4.5.3%20LTS%20%7C%205.1.x-5B8DB8?style=flat-square)](https://www.blender.org/)
[![GPU](https://img.shields.io/badge/GPU-MTT%20S5000%20(mp__31)-757DA8?style=flat-square)](#architecture-overview)
[![MUSA](https://img.shields.io/badge/MUSA-5.2.0-6E9B82?style=flat-square)](#quick-start)
[![Kernel Speedup](https://img.shields.io/badge/GPU%20Kernels-5.85%C3%97%20Faster-A45A78?style=flat-square)](#performance-comparison)
[![vs 16-Core CPU](https://img.shields.io/badge/Cube%2064%20spp-4.07%C3%97%20vs%20CPU-A45A78?style=flat-square)](#performance-comparison)
[![License](https://img.shields.io/badge/License-Apache--2.0-363B40?style=flat-square)](LICENSE)

[Architecture](#architecture-overview) · [Benchmarks](#performance-comparison) · [Multi-Process Scaling](#single-gpu-multi-process-scaling) · [Visual Parity](#verified-numerical--visual-parity) · [Quick Start](#quick-start) · [Optimizations](#key-kernel--compiler-optimizations)

</div>

---

## Highlights

| Metric | Result | Comparison / Context |
|---|---:|---|
| **Total GPU Kernel Speedup** | **`5.85×`** | `2,295.5 → 392.4 ms` (`−82.9%`) on `preview.blend` Frame 123 (`intersect_shadow`: **`13.48×`** faster) |
| **Compute-Heavy Workload** | **`4.07×`** | Default Cube `64 spp`: **`10.84 fps`** (`92.28 ms`) vs `2.66 fps` (`375.74 ms`) on same-host 16-core CPU |
| **Single-GPU Multi-Process (`N=4`)** | **`2.01 fps`** | Raw PNG **`5.41×`** vs baseline / **`1.38×`** vs 16T CPU · Full BMP **`1.89 fps`** (**`1.49×`** vs 16T CPU) · **`10.1%`** VRAM |
| **Visual & Numerical Parity** | **`52.06 dB`** | `preview.blend` Denoised PSNR (`36.45 dB` raw) · **`99.9996%`** exact 32-bit `IndexOB` match (`230,399 / 230,400 px`) |
| **Non-Invasive Deployment** | **`0` patches** | Official `blender-4.5.3-linux-x64` binary untouched; unified `8.2 MB` `.mubin` + `libcuda.so.1` shim |

---

## Architecture Overview

<p align="center">
  <img src="assets/architecture_overview.png" alt="Cycles MUSA non-invasive build, CUDA-to-MUSA runtime shim, and MTT S5000 execution architecture" width="100%">
</p>

1. **Non-Invasive Device Kernel Build**: [`scripts/build_kernel.sh`](scripts/build_kernel.sh) auto-detects Blender `4.5` vs `5.1` Cycles sources, applies `mcc 5.2.0` compiler workarounds and `mp_31` optimizations inside a temporary include overlay (`-I"$OVERLAY" -I"$REPO_DIR" -I"$SRC"`), leaving Blender's official installation untouched. Every build runs an automated `llvm-nm -C` ELF ABI audit asserting `0` non-inlined `bool` signatures and `0` stack-spilled pointer arguments.
2. **CUDA-to-MUSA Driver Shim**: [`shim/libcuda.so.1`](shim/libcuda_musa_shim.c) intercepts Blender's CUDA Driver API calls via `LD_LIBRARY_PATH`, forwards execution/memory/texture calls to `libmusa.so.1`, promotes oversized `MU_RESOURCE_TYPE_PITCH2D` textures (`pitch > 65408` bytes, e.g. 4K RGBA32F EXR HDRIs) transparently to `MU_RESOURCE_TYPE_ARRAY` with tracked `muArrayDestroy` cleanup, overrides `cuModuleLoad*` with `CYCLES_MUSA_KERNEL`, tracks `(MUmodule → MUcontext)` for context-safe unload, and caps integrator/shading `cuOccupancyMaxPotentialBlockSize` at `128` threads/block.

---

## Performance Comparison

All GPU benchmarks were measured uninstrumented (`CYCLES_MUSA_SHIM_SYNC` and `CYCLES_MUSA_SHIM_DEBUG` unset) on **1× Moore Threads MTT S5000 (`mp_31`, 60 MPs, 80 GiB)** against **CPU Cycles** on the same host (`640×360`, `use_persistent_data=True`). Raw measurement artifacts are archived in [`benchmarks/`](benchmarks/).

<p align="center">
  <img src="assets/perf_benchmark.png" alt="End-to-end throughput and per-kernel GPU latency comparison on MTT S5000 vs baseline and CPU" width="100%">
</p>

### 1. Compute / Shading-Heavy Workload — Default Cube (`640×360`, `64 spp`, steady frames `2..4`)

| Backend | Steady Mean (ms) | Median (ms) | Throughput (fps) | Speedup vs 16-Core CPU |
|---|---:|---:|---:|---:|
| CPU Cycles (`16 threads`) | 375.74 | 375.77 | 2.661 | `1.00×` |
| **MTT S5000 GPU (`cycles_musa`)** | **92.28** | **92.20** | **10.837** | **`4.07×`** |

### 2. Production Scene — `preview.blend` (`640×360`, `4 spp`, `EgoCamera_0`, 11-frame steady `123..141`)

Barcelona Pavilion + animated characters (`max_bounces=5`, `transparent_max_bounces=16`, `volume_bounces=0`, CPU OIDN `FAST`, 32-bit `IndexOB` EXR):

| Config | Unoptimized GPU Baseline (fps) | **MTT S5000 GPU Mean (ms)** | **MTT S5000 GPU (fps)** | Speedup vs Baseline | CPU Ref (same host) |
|---|---:|---:|---:|---:|---:|
| `gpu_raw_t16_png` (Raw render, `-t 16`) | 0.372 | **718.7** | **1.391** | **`3.74×`** | 1.455 fps (`16T`) |
| `gpu_den_t8_png` (+OIDN+IndexOB, `-t 8`) | 0.356 | **842.0** | **1.188** | **`3.34×`** | 0.770 fps (`8T`, **`1.54×`** faster) |
| `gpu_den_t16_png` (+OIDN+IndexOB, `-t 16`) | 0.359 | **794.7** | **1.258** | **`3.50×`** | 1.303 fps (`16T`) |
| `gpu_full_t16_bmp` (+OIDN+IndexOB+BMP, `-t 16`) | 0.355 | **805.7** | **1.241** | **`3.49×`** | 1.269 fps (`16T`) |
| **Multi-Process `N=4` Full BMP (`4×8T`, 1 GPU)** | 0.355 *(1p)* | — | **1.886** *(E2E: 1.620)* | **`5.31×`** | **1.269 fps (`16T`, `1.49×` faster)** |
| **Multi-Process `N=4` Raw PNG (`4×8T`, 1 GPU)** | 0.372 *(1p)* | — | **2.012** *(E2E: 1.716)* | **`5.41×`** | **1.455 fps (`16T`, `1.38×` faster)** |

### 3. Per-Kernel GPU Breakdown (`msys`, `preview.blend` Frame 123, `4 spp`, ms)

| Kernel | Unoptimized Baseline (ms) | **Optimized GPU (ms)** | Speedup | GPU Time Share |
|---|---:|---:|---:|---:|
| `intersect_closest` | 642.8 | **117.5** | **`5.47×`** | 30.0% |
| `shade_surface` | 292.4 | **91.6** | **`3.19×`** | 23.4% |
| `intersect_shadow` | 1,214.7 | **90.1** | **`13.48×`** | 23.0% |
| `shade_shadow` | 107.5 | **62.4** | **`1.72×`** | 15.9% |
| `prefix_sum` | 17.0 | **17.3** | `0.98×` | 4.4% |
| `shade_background` | 6.79 | **4.12** | **`1.65×`** | 1.0% |
| `init_from_camera` | 5.29 | **0.39** | **`13.73×`** | 0.1% |
| **Total GPU Kernel Time (14 kernels)** | **2,295.5** | **392.4** | **`5.85×`** | **100%** |

> [!NOTE]
> `53.0%` of GPU kernel time is software BVH2 ray-triangle traversal (`intersect_closest` + `intersect_shadow`, `33.3%` occupancy / `1,024 thr/MP`, `priv = 0 B` on MTT S5000 without hardware RT cores), while shading spills are reduced to `2,608 B` (`shade_surface`, `23.4%` of GPU time). Frame wall time also includes `~0.33 s` host-side scene synchronization and PNG/BMP/OIDN work.

---

## Single-GPU Multi-Process Scaling

Because each `4 spp` frame spends `~0.33 s` on host-side scene sync, BVH2 updates, and CPU OIDN denoising, running multiple Blender worker processes on a single 80 GiB MTT S5000 overlaps CPU/PCIe gaps and wavefront tails while using only **`10.1%`** of available HBM capacity (`+8.1 GiB` at `N=4`).

<p align="center">
  <img src="assets/multiprocess_scaling.png" alt="Single-GPU multi-process throughput scaling and VRAM footprint across N=1 to N=4 workers on MTT S5000" width="100%">
</p>

| Mode | Workers (`N`) | Threads / Worker | Aggregate Steady Overlap (fps) | Aggregate E2E (fps) | Peak VRAM Delta (MiB) |
|---|---:|---:|---:|---:|---:|
| Full (`+OIDN+IndexOB+BMP`) | 1 | 16 | 1.211 | 0.938 | +2,068 |
| Full (`+OIDN+IndexOB+BMP`) | 1 | 8 | 1.159 | 0.857 | +2,068 |
| Full (`+OIDN+IndexOB+BMP`) | 2 | 8 | 1.592 | 1.266 | +4,136 |
| Full (`+OIDN+IndexOB+BMP`) | 3 | 8 | 1.776 | 1.482 | +6,197 |
| **Full (`+OIDN+IndexOB+BMP`)** | **4** | **8** | **1.886** | **1.620** | **+8,269** |
| Raw (`PNG`, no OIDN/IndexOB) | 1 | 16 | 1.357 | 0.993 | +2,021 |
| Raw (`PNG`, no OIDN/IndexOB) | 1 | 8 | 1.329 | 0.949 | +2,021 |
| Raw (`PNG`, no OIDN/IndexOB) | 2 | 8 | 1.732 | 1.364 | +4,043 |
| Raw (`PNG`, no OIDN/IndexOB) | 3 | 8 | 1.899 | 1.570 | +6,063 |
| **Raw (`PNG`, no OIDN/IndexOB)** | **4** | **8** | **2.012** | **1.716** | **+8,081** |

---

## Verified Numerical & Visual Parity

Measured with synchronous kernel error checking (`CYCLES_MUSA_SHIM_SYNC=1`, `640×360`, `samples=4`, `seed=0`) against reference CPU Cycles on the same host:

<p align="center">
  <img src="assets/parity_preview.png" alt="Side-by-side CPU Cycles vs MTT S5000 GPU visual parity for RGB Beauty and 32-bit IndexOB pass" width="100%">
</p>

| Test Case (GPU vs CPU) | Raw RGB PSNR | Raw MAE | Denoised RGB PSNR | `IndexOB` Exact Match |
|---|---:|---:|---:|---:|
| Default Cube | **`100.506 dB`** | `0.000000` | **`93.517 dB`** | — |
| `preview.blend` Frame 121 | **`36.453 dB`** | `0.001777` | **`52.062 dB`** | **`99.999566%`** (`230,399 / 230,400`) |

### Multi-Scene & Blender 5.1 Compatibility Verification (`PROFILE=general`, `1920×1080` Balanced, `SHIM_SYNC=1`)

| Scene / Profile | Blender | LightTree / Notes | Wall Time (s) | PSNR vs Ref (MAE) | PSNR vs 5.1.2 CPU (MAE) |
|---|---|---|---:|---:|---:|
| Default Cube (`640×360`, `64 spp`, `453_opt`) | `4.5.3` | Default scene (`0` errors) | `0.415` *(vs `0.561` CPU)* | — | **`87.551 dB`** |
| Default Cube (`640×360`, `64 spp`, `453_general`) | `4.5.3` | Default scene (`0` errors) | `0.837` *(vs `0.547` CPU)* | — | **`87.719 dB`** |
| Default Cube (`640×360`, `64 spp`, `512_general`) | `5.1.2` | Default scene (`0` errors) | `0.866` *(vs `0.460` CPU)* | — | **`87.894 dB`** |
| `bk_6ddcae40` (`512_general`) | `5.1.2` | `LT=True`, 4K EXR HDRI (`MUarray` fallback, `0` errors) | `74.35` *(vs `48.78` CPU)* | **`46.01 dB`** (`0.569`) | **`57.46 dB`** (`0.097`) |
| `bk_61ea1a12` (`512_general`) | `5.1.2` | `LT=True`, 2K HDRI + Voronoi + Glass + Sun (`0` errors) | `93.86` *(vs `56.81` CPU)* | **`43.92 dB`** (`0.910`) | **`50.30 dB`** (`0.384`) |
| `barcelona_pavilion` (`453_opt`) | `4.5.3` | `LT=False`, `1.74×` faster than `general` (`0` errors) | `43.58` | **`40.97 dB`** (`0.701`) | — |
| `barcelona_pavilion` (`453_general`) | `4.5.3` | `LT=False` (`0` errors) | `75.66` | **`40.98 dB`** (`0.701`) | — |
| `barcelona_pavilion` (`512_general`) | `5.1.2` | `LT=True`, 5.1 Compositor match (`0` errors) | `77.49` | **`48.01 dB`** (`0.502`) | — |

> [!TIP]
> Keep **`PROFILE=optimized`** as the default for specialized PBR scenes where maximum throughput (`1.74×` faster on `barcelona_pavilion`) is desired, and build **`CYCLES_MUSA_PROFILE=general`** for general scenes requiring `NODE_TEX_ENVIRONMENT` HDRIs, `Voronoi`, `AO`/`Bevel`, `Transmission`/glass, `LightTree`, or **Blender 5.1.x** features/compositor parity.

---

## Quick Start

### Prerequisites
- Moore Threads **MTT S5000 (`mp_31`)** with MUSA driver (`libmusa.so.1`, verified on `5.2.0-server`) and `mcc 5.2.0` toolchain.
- Official **Blender 4.5.3 LTS** (`blender-4.5.3-linux-x64`) and/or **Blender 5.1.x** (`blender-5.1.2-linux-x64`) with bundled `<4.5|5.1>/scripts/addons_core/cycles/source`.

### 1. Build Device Kernel & Shim

```bash
# Point to Blender 4.5.3 or 5.1.x's bundled Cycles kernel source tree (or set BLENDER_DIR):
export CYCLES_SOURCE=/path/to/blender-5.1.2-linux-x64/5.1/scripts/addons_core/cycles/source

# (A) Optimized default profile (8.2M kernel_mp_31.mubin — fastest for PBR mesh/transparent scenes; trims HDRI env/Voronoi/Transmission/LightTree):
bash scripts/build_kernel.sh ./kernel_mp_31.mubin

# (B) General-scene profile (keeps ALL SVM shader nodes, MAX_CLOSURE=64, SVM_STACK=255, hyb24 BVH_STACK=192, WARP_ATOMICS=0, full BSDFs & LightTree):
CYCLES_MUSA_PROFILE=general bash scripts/build_kernel.sh ./kernel_mp_31_general.mubin

# (C) Full unspecialized megakernel (disables all feature/shader/flag trims; keeps only mcc 5.2.0 bugfixes):
CYCLES_MUSA_PROFILE=full bash scripts/build_kernel.sh ./kernel_mp_31_full.mubin

# Build CUDA -> MUSA driver shim (produces shim/libcuda.so.1 and shim/libcuda.so):
make -C shim
```

### 2. Run Unmodified Blender 4.5.3 / 5.1.x on MTT S5000

```bash
BLENDER_BIN=/path/to/blender-4.5.3-linux-x64/blender \
MUSA_VISIBLE_DEVICES=0 \
bash scripts/run_blender_musa.sh -b --python scripts/verify_cycles_musa.py -- render \
  --blend /path/to/scene.blend --device GPU --threads 16 --samples 4 --seed 0 \
  --denoise 1 --indexob 1 --camera EgoCamera_0 --frames 121 --fmt BMP --out-dir ./out
```

> If your host needs extra runtime libraries for headless Blender, set `CYCLES_MUSA_BLENDER_DEPS=/path/to/deps/usr/lib/x86_64-linux-gnu`.

### 3. Multi-Process Single-GPU Benchmark

```bash
BLENDER_BIN=/path/to/blender-4.5.3-linux-x64/blender \
python3 scripts/bench_multiprocess.py \
  --blend /path/to/preview.blend --n 4 --threads 8 \
  --denoise 1 --indexob 1 --fmt BMP --gpu 0 --tag full_n4_t8
```

<details>
<summary><b>Environment Variables Reference (19 build &amp; runtime options)</b></summary>

<br>

| Variable | Default (`optimized`) | Purpose |
|---|---|---|
| `CYCLES_MUSA_PROFILE` | `optimized` | Build preset: `optimized` (default), `general` (`WARP_ATOMICS=0`, `hyb24`, `BVH_STACK=192`, all SVM/BSDF), or `full` |
| `CYCLES_SOURCE` / `BLENDER_DIR` | auto-detect | Path to Blender `4.5` or `5.1` `cycles/source` tree (`CYCLES_API_VER` auto-detected) |
| `CYCLES_MUSA_FEATURES` | `0x2014051B` (`4.5`) / `0x4028091BU` (`5.1`) | `__KERNEL_FEATURES__` mask (`0x607D45FBU` / `0xC0FA8DFBU` in `general`, `full` to disable) |
| `CYCLES_MUSA_MAX_ATTR_REG` | `8` | `-mllvm -mtgpu-max-attr-reg=N` (`default` to disable) |
| `CYCLES_MUSA_BVH_STACK_SIZE` | `64` | Private BVH traversal stack depth (`192` in `general` & upstream) |
| `CYCLES_MUSA_WARP_ATOMICS` | `1` | Warp-aggregated queue atomics (`1` in `optimized`, `0` in `general`) |
| `CYCLES_MUSA_SMEM_BVH_STACK` | `pure32` | Transposed SMEM BVH stack (`pure32`, `pure24`, `hyb24` in `general`, or `none`) |
| `CYCLES_MUSA_SLIM_SVM` | `1` | Strip 56 unused SVM nodes + 4 fractal noise modes (`0` for all nodes) |
| `CYCLES_MUSA_MAX_CLOSURE` | `8` | `__MAX_CLOSURE__` cap + `surface_shader.h` clamp (`64` upstream) |
| `CYCLES_MUSA_SVM_STACK_SIZE` | `80` | `SVM_STACK_SIZE` float slots (`255` upstream) |
| `CYCLES_MUSA_SVM_SMEM_STACK` | `0` | Place SVM stack in `+1`-padded SMEM (`0` recommended on complex scenes) |
| `CYCLES_MUSA_SLIM_BSDF` | `slim` | Strip unused BSDF cases in `closure.h` (`0` for all; `slim_inline` triggers `700`) |
| `CYCLES_MUSA_FAST_SHADOW_SORT` | `1` | Register sorting network + sorted early-out in `intersect_shadow.h` |
| `CYCLES_MUSA_FAST_BVH_FP` | `1` | `-fno-signed-zeros -fno-strict-aliasing` for BVH slab FMA & lower register pressure |
| `CYCLES_MUSA_MAX_ILP` | `1` | `-mllvm -misched=mtgpu-max-ilp` latency-hiding instruction scheduling |
| `CYCLES_MUSA_KERNEL` | `<repo>/kernel_mp_31.mubin` | Runtime `.mubin` loaded by `libcuda.so.1` shim |
| `CYCLES_MUSA_MAX_BLOCK_SIZE` | `128` | Shim block-size clamp on integrator/shade/camera/eval kernels |
| `CYCLES_MUSA_SHIM_SYNC` | unset | Set `1` for synchronous kernel error checking (parity/debugging only) |
| `CYCLES_MUSA_SHIM_DEBUG` | unset | Set `1` for verbose CUDA→MUSA call and occupancy trace logs |

</details>

---

## Key Kernel & Compiler Optimizations

- **Occupancy & Attribute Register Recovery**: `FEATURES=0x2014051B` + `-mllvm -mtgpu-max-attr-reg=8` + `BVH_STACK_SIZE=64` + shim `blockSize=128` lifts BVH traversal occupancy from `4.17%` (`128 thr/MP`) to **`33.3%` (`1,024 thr/MP`)** across both `intersect_closest` and `intersect_shadow`.
- **BVH Slab FMA, Aliasing Relaxation & Max-ILP Scheduling**: `-fno-signed-zeros -fno-strict-aliasing` + `-mllvm -misched=mtgpu-max-ilp` cuts `intersect_shadow` register count from `131` to **`111`** (unlocking `480` minGrid / `33.3%` occupancy), contracts BVH AABB slab tests cleanly, and drops shading private spills (`shade_surface` `2,684 → 2,608 B`), yielding **`2.77×`** faster `intersect_shadow` (`249.3 → 90.1 ms`) and **`1.65×`** faster `intersect_closest` (`193.9 → 117.5 ms`).
- **Zero-Spill Transposed SMEM BVH Stack (`pure32`)**: Transposed shared memory `musa_bvh_smem_stack[sp * 128 + threadIdx.x]` (`16 KiB/block`) keeps all 32 BVH traversal stack levels in zero-bank-conflict SMEM with **`priv = 0 B`** on both `intersect_closest` and `intersect_shadow` (assuming `blockDim.x <= 128` via shim default; `general` profile retains `hyb24` for deeper arbitrary scenes).
- **Warp-Aggregated Queue Atomics**: Replaces single-address `atomicAdd`/`atomicSub` in `state_flow.h` with loop-free warp-leader ballot/shuffle helpers (`init_from_camera` **`13.73×`** faster).
- **Shader & Closure Spill Compression**: Runtime-bounded `MAX_CLOSURE=8`, `SVM_STACK_SIZE=80`, unused SVM node pruning, and BSDF case slimming (`noinline` preserved) reduce `.mubin` size from `32M` to **`8.2M`** and keep `shade_surface` spills at **`2,608 B`** (**`3.19×`** faster).
- **Register Shadow Intersection Sort**: `num_recorded_hits > 1` guard + sorted early-out + 2/3/4-element register sorting network in `intersect_shadow.h`.

<details>
<summary><b>Confirmed <code>mcc 5.2.0</code> &amp; MUSA 5.2.0 (<code>mp_31</code> / <code>mtgpu</code>) Workarounds (12 verified fixes)</b></summary>

<br>

| # | Observed Bug | Root Cause on `mp_31` | Overlay / Shim Fix |
|---|---|---|---|
| 1 | BVH missed all geometry (Cube `18.86 dB`) | Non-inlined device functions returning or taking `bool` (`i1`) miscompile across call boundaries (`ret zeroext i1` reads always-false) | `traversal.h`: return `int`; `fractal_noise.h`: pass `int normalize` |
| 2 | `shade_surface` `700` / `716 misaligned address` | Non-inlined device functions with trailing 64-bit pointer args past register arg slots misread the pointer | `light.h`, `light/tree.h`, `light/distribution.h`: `ccl_device_forceinline bool` |
| 3 | Warp active mask UB on lane 0 | `0xFFFFFFFF >> (32 - 0)` is C++ UB | `kernel_musa/compat.h`: explicit `0u` guard for `thread_warp == 0` |
| 4 | `__float_as_int` / `__int_as_float` redefinition | Pre-included by `mcc` device headers before Cycles `util/half.h` / `util/types.h` | Temporary `#define`/`#undef` wrapper in `kernel_musa/compat.h` |
| 5 | `shade_shadow` `700 ILLEGAL_ADDRESS` on transparent shadows | `__VOLUME__` paths inside `shade_shadow.h` push `reg=240, priv=3,152 B` over a divergent spill fault boundary | `#if 0` on the 3 `#  ifdef __VOLUME__` blocks in `shade_shadow.h` |
| 6 | Global `-mtgpu-maxregcnt` / tight `__launch_bounds__` miscompilation | Aggressive forced register capping drops `attr` or miscompiles `intersect_shadow` on `mp_31` (`13–25 dB` parity failure) | Use `-mllvm -mtgpu-max-attr-reg=8` + structural spill/stack reduction instead |
| 7 | Divergent warp atomic hang (`EXIT=124`) in `intersect_shadow` | LLVM 14 `SimplifyCFG::HoistThenElseCodeToIf` hoists `@llvm.musa.vote.activemask()` above divergent `if/else` branches | `-mllvm -simplifycfg-hoist-common=false` + reorder `INTEGRATOR_STATE_WRITE` before atomics |
| 8 | `shade_surface` `700` when force-inlining `svm_node_closure_bsdf` | Inlining pushes `shade_surface` / `shade_shadow` to `reg=240` (`priv=2,908 B`) and triggers codegen fault | Keep `ccl_device_noinline` on `svm_node_closure_bsdf` (`SLIM_BSDF=slim`) |
| 9 | 4K+ float32 / high-pitch 2D EXR textures fail `cuTexObjectCreate -> 1` | MTT S5000 hardware limit `MAXIMUM_TEXTURE2D_LINEAR_PITCH = 65408` bytes (`4096×2048 RGBA32F` HDRI uses `pitch = 65536 B`) | Transparent `MU_RESOURCE_TYPE_PITCH2D -> MU_RESOURCE_TYPE_ARRAY` (`muArrayCreate` + `muMemcpy2D`) fallback + tracked `muArrayDestroy` cleanup in `shim/libcuda_musa_shim.c` |
| 10 | Blender 5.1.2 `intersect_subsurface` `700 ILLEGAL_ADDRESS` | `-misched=mtgpu-max-ilp` (`MAX_ILP=1`) misschedules inlined `subsurface_random_walk` in Blender 5.1.2 | `subsurface_random_walk.h`: mark `ccl_device_noinline int subsurface_random_walk(` in `scripts/build_kernel.sh` |
| 11 | `shade_background` `700 ILLEGAL_ADDRESS` on finite-angle `SUN` disc | `integrator_shade_background` inlines both `integrate_distant_lights` and `integrate_background` (`2× ShaderDataTinyStorage + stack[255]`) into one large frame before calling `svm_node_closure_emission` | `shade_background.h`: mark both `integrate_background` and `integrate_distant_lights` as `ccl_device_noinline` so frames never coexist |
| 12 | `shade_shadow` `700 ILLEGAL_ADDRESS` under `PROFILE=general` | `WARP_ATOMICS=1` (`musa_warp_atomic_*_uniform`) assumes uniform queue target/address across active warp lanes on divergent multi-feature scenes | Disable `WARP_ATOMICS=0` in `PROFILE=general` (retained in `PROFILE=optimized`) |

</details>

---

## Tested Platform & Limitations

- **Verified Stack**: Moore Threads **MTT S5000 (`mp_31`, 60 MPs, 80 GiB)**, **MUSA `5.2.0-server` / `mcc 5.2.0`**, official Linux x86_64 binaries for **Blender `4.5.3 LTS`** and **`5.1.2`**. MUSA `5.3.0` has not yet been validated.
- **Hardware Ray-Tracing Scope**: MTT S5000 is a data-center compute GPU without dedicated hardware RT cores (comparable in architecture role to NVIDIA H100/A100 CUDA backends rather than RTX OptiX). `cycles_musa` executes software BVH2 Wavefront path tracing on general SIMT compute cores and leverages the 80 GiB VRAM budget for single-GPU multi-process concurrency.
- **Profile Trade-Offs**: `PROFILE=optimized` is tuned for maximum speed on surface/shadow workloads without volume rendering; arbitrary scenes with full SVM nodes, volumes, or deep BVH trees should use `PROFILE=general` or `PROFILE=full`.

---

## Repository Layout

```text
cycles_musa/
├── LICENSE                       # Apache-2.0
├── NOTICE                        # Attribution & non-redistribution notice
├── .github/                      # CI workflow & issue templates
├── assets/                       # Publication-style README figures (architecture, benchmarks, scaling, parity)
├── kernel_musa/                  # MUSA device megakernel wrapper over Blender 4.5.3 / 5.1.x Cycles source
│   ├── compat.h                  #   Qualifiers, warp mask lane-0 guard, fast math, 4.5/5.1 texture helpers
│   ├── config.h                  #   mp_31 launch bounds (65,536 regs/MP, max 1024 threads/block)
│   ├── globals.h                 #   KernelParamsCUDA constant memory bindings (4.5/5.1 portable)
│   └── kernel.mu                 #   Device kernel entry point
├── shim/                         # Minimal CUDA Driver API (libcuda.so.1) -> MUSA (libmusa.so.1) shim
│   ├── Makefile                  #   Builds libcuda.so.1 + libcuda.so (-Wall -Wextra -Werror --no-undefined -ldl)
│   └── libcuda_musa_shim.c       #   Reports CUDA 12040/sm_89, PITCH2D->MUarray fallback, loads .mubin, clamps blockSize=128
├── scripts/
│   ├── build_kernel.sh           #   Overlay-based mcc 5.2.0 builder (4.5/5.1 auto-detect; profiles: optimized, general, full) + ELF ABI audit
│   ├── run_blender_musa.sh       #   Convenience launcher for unmodified Blender 4.5.3 LTS & 5.1.x
│   ├── verify_cycles_musa.py     #   Visual parity (PSNR/MAE/IndexOB) and steady-state benchmark runner
│   ├── bench_multiprocess.py     #   Single-GPU N-process concurrency & VRAM/util benchmark harness
│   └── generate_charts.py        #   Reproducible matplotlib figure generator from benchmarks/*.json
└── benchmarks/                   # Archived JSON benchmark & parity artifacts
```

---

## License

Apache License 2.0 — see [LICENSE](LICENSE) and [NOTICE](NOTICE).
