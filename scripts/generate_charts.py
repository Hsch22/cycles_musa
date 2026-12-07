#!/usr/bin/env python3
"""Generate publication-grade figures for cycles_musa README in the muted academic aesthetic.

Visual system:
- Muted desaturated academic palette (slate, steel blue, indigo, dusty plum, sage, terracotta)
- Serif typography (Times New Roman / STIXGeneral / DejaVu Serif), hairline horizontal grids, minimal bottom spine
- Strictly orthogonal rounded connectors for the 3-stage system architecture overview
- Zero overlapping text, legends, bars, or markers
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

import matplotlib as mpl
import matplotlib.patches as mpatches
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.patches import FancyBboxPatch, PathPatch, Polygon, Rectangle
from matplotlib.path import Path as MplPath
from PIL import Image


REPO_DIR = Path(__file__).resolve().parent.parent
BENCH_DIR = REPO_DIR / "benchmarks"
ASSETS_DIR = REPO_DIR / "assets"

# Muted academic palette (matching cognition/report ViT-H aesthetic)
C_BASE = "#9AA6B2"      # Unoptimized GPU baseline
C_BLUE = "#5B8DB8"      # CPU reference / primary cool series
C_INDIGO = "#757DA8"    # Single-process optimized MTT S5000 GPU
C_PLUM = "#A45A78"      # Hero / Multi-process N=4 / Optimized highlight
C_TERRA = "#C28C75"     # Warm accent / shade_shadow
C_SAGE = "#6E9B82"      # Secondary series (E2E / VRAM)
C_DARK = "#363B40"      # Primary ink
C_MUTED = "#687078"     # Secondary / tick ink
C_GRID = "#E7E9EC"      # Subtle horizontal gridlines
C_SPINE = "#C5C9CE"     # Minimal bottom spine
C_GT = "#7A2E4D"        # Deep plum emphasis ink


def configure_style() -> None:
    mpl.rcParams.update(
        {
            "figure.facecolor": "#FFFFFF",
            "axes.facecolor": "#FFFFFF",
            "font.family": "serif",
            "font.serif": ["Times New Roman", "STIXGeneral", "DejaVu Serif"],
            "mathtext.fontset": "stix",
            "font.size": 9.0,
            "axes.titlesize": 9.6,
            "axes.labelsize": 8.6,
            "xtick.labelsize": 8.0,
            "ytick.labelsize": 8.0,
            "legend.fontsize": 8.2,
            "text.color": C_DARK,
            "axes.labelcolor": C_DARK,
            "xtick.color": C_MUTED,
            "ytick.color": C_MUTED,
            "savefig.dpi": 260,
            "savefig.facecolor": "#FFFFFF",
        }
    )


def style_minimal_ax(ax: plt.Axes, grid_axis: str = "y") -> None:
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    ax.spines["left"].set_visible(False)
    ax.spines["bottom"].set_color(C_SPINE)
    ax.spines["bottom"].set_linewidth(0.8)
    ax.tick_params(axis="y", length=0, pad=3.0)
    ax.tick_params(axis="x", length=0, pad=4.0)
    ax.set_axisbelow(True)
    ax.grid(False)
    if grid_axis:
        ax.grid(axis=grid_axis, color=C_GRID, linewidth=0.7, linestyle="-")


def ortho_arrow(
    ax: plt.Axes,
    pts: list[tuple[float, float]],
    color: str = "#5C646D",
    lw: float = 1.25,
    r: float = 1.0,
    head_len: float = 1.5,
    head_w: float = 0.82,
    zorder: int = 7,
) -> None:
    """Strictly orthogonal polyline with rounded 90-degree corners and aligned arrowhead."""
    p_prev = np.array(pts[-2], dtype=float)
    p_end = np.array(pts[-1], dtype=float)
    vec = p_end - p_prev
    seg_len = float(np.linalg.norm(vec))
    u = vec / max(seg_len, 1e-6)
    n = np.array([-u[1], u[0]])
    shaft_end = p_end - u * (head_len * 0.78)

    work_pts = [np.array(p, dtype=float) for p in pts[:-1]] + [shaft_end]
    verts = [tuple(work_pts[0])]
    codes = [MplPath.MOVETO]

    for i in range(1, len(work_pts) - 1):
        p0, p1, p2 = work_pts[i - 1], work_pts[i], work_pts[i + 1]
        v_in = p1 - p0
        v_out = p2 - p1
        d_in = float(np.linalg.norm(v_in))
        d_out = float(np.linalg.norm(v_out))
        rc = min(r, 0.42 * d_in, 0.42 * d_out)
        if rc > 1e-3:
            c_start = p1 - (v_in / d_in) * rc
            c_end = p1 + (v_out / d_out) * rc
            verts.append(tuple(c_start))
            codes.append(MplPath.LINETO)
            verts.extend([tuple(p1), tuple(c_end)])
            codes.extend([MplPath.CURVE3, MplPath.CURVE3])
        else:
            verts.append(tuple(p1))
            codes.append(MplPath.LINETO)

    verts.append(tuple(work_pts[-1]))
    codes.append(MplPath.LINETO)
    ax.add_patch(
        PathPatch(
            MplPath(verts, codes),
            facecolor="none",
            edgecolor=color,
            linewidth=lw,
            capstyle="butt",
            joinstyle="round",
            zorder=zorder,
        )
    )
    base = p_end - u * head_len
    tri = [tuple(p_end), tuple(base + n * head_w), tuple(base - n * head_w)]
    ax.add_patch(Polygon(tri, closed=True, facecolor=color, edgecolor="none", zorder=zorder + 1))


def rbox(
    ax: plt.Axes,
    x: float,
    y: float,
    w: float,
    h: float,
    fc: str,
    ec: str,
    lw: float = 1.0,
    radius: float = 1.4,
    zorder: int = 2,
) -> None:
    ax.add_patch(
        FancyBboxPatch(
            (x, y),
            w,
            h,
            boxstyle=f"round,pad=0.0,rounding_size={radius}",
            facecolor=fc,
            edgecolor=ec,
            linewidth=lw,
            zorder=zorder,
        )
    )


def build_architecture_overview(parity_src: Path | None) -> None:
    """3-stage strictly orthogonal system architecture overview modeled on fig1_overview.pdf."""
    fig, ax = plt.subplots(figsize=(11.2, 4.35))
    ax.set_xlim(0, 150)
    ax.set_ylim(0, 58)
    ax.axis("off")

    # Stage containers (Blue, Sage, Warm Sand)
    rbox(ax, 1.5, 2.0, 48.0, 54.0, fc="#F3F7FB", ec="#B8CEE0", lw=1.25, radius=2.2, zorder=1)
    ax.text(25.5, 53.0, "Non-Invasive Device Build", ha="center", va="center", fontsize=11.0, fontweight="bold", color="#2C4E6C")

    rbox(ax, 53.0, 2.0, 44.0, 54.0, fc="#F3F8F5", ec="#B6D0C1", lw=1.25, radius=2.2, zorder=1)
    ax.text(75.0, 53.0, "CUDA-to-MUSA Runtime Shim", ha="center", va="center", fontsize=11.0, fontweight="bold", color="#2E5641")

    rbox(ax, 100.5, 2.0, 48.0, 54.0, fc="#FBF4F0", ec="#DFC3B4", lw=1.25, radius=2.2, zorder=1)
    ax.text(124.5, 53.0, "MTT S5000 (mp_31) Execution", ha="center", va="center", fontsize=11.0, fontweight="bold", color="#6D3F2B")

    # --- Stage 1 boxes ---
    rbox(ax, 4.2, 39.2, 42.6, 10.2, fc="#FFFFFF", ec="#B8CEE0", lw=0.95, radius=1.3, zorder=3)
    ax.text(25.5, 46.5, "Blender 4.5.3 Cycles Source", ha="center", va="center", fontsize=9.2, fontweight="bold", color=C_DARK)
    ax.text(25.5, 42.3, "Unmodified upstream kernel tree\n+ kernel_musa/ compat headers", ha="center", va="center", fontsize=7.9, color=C_MUTED, linespacing=1.25)

    rbox(ax, 4.2, 20.5, 42.6, 14.5, fc="#EAF2F8", ec="#8CB0CE", lw=1.0, radius=1.3, zorder=3)
    ax.text(25.5, 32.3, "Temporary Overlay & mcc 5.2.0", ha="center", va="center", fontsize=9.2, fontweight="bold", color="#2C4E6C")
    ax.text(
        25.5,
        25.4,
        "• pure32 transposed SMEM BVH (priv = 0 B)\n• Warp-aggregated queue atomics\n• -fno-signed-zeros -fno-strict-aliasing\n• -misched=mtgpu-max-ilp & slim SVM/BSDF",
        ha="center",
        va="center",
        fontsize=7.6,
        color=C_DARK,
        linespacing=1.28,
    )

    rbox(ax, 4.2, 5.0, 42.6, 11.2, fc="#F5EEF2", ec="#C89EB0", lw=1.0, radius=1.3, zorder=3)
    ax.text(25.5, 13.4, "Unified kernel_mp_31.mubin (8.2 MB)", ha="center", va="center", fontsize=8.9, fontweight="bold", color=C_GT)
    ax.text(25.5, 8.6, "Automated llvm-nm ELF ABI audit:\n0 non-inlined bool · 0 spilled ptr args", ha="center", va="center", fontsize=7.6, color=C_MUTED, linespacing=1.25)

    ortho_arrow(ax, [(25.5, 39.2), (25.5, 35.0)], color="#5B8DB8", lw=1.2)
    ortho_arrow(ax, [(25.5, 20.5), (25.5, 16.2)], color="#8E566E", lw=1.2)

    # --- Stage 2 boxes ---
    rbox(ax, 55.8, 39.2, 38.4, 10.2, fc="#FFFFFF", ec="#B6D0C1", lw=0.95, radius=1.3, zorder=3)
    ax.text(75.0, 46.5, "Official Blender 4.5.3 LTS", ha="center", va="center", fontsize=9.2, fontweight="bold", color=C_DARK)
    ax.text(75.0, 42.3, "Unmodified binary · CUDA backend\nLD_LIBRARY_PATH → shim/", ha="center", va="center", fontsize=7.9, color=C_MUTED, linespacing=1.25)

    rbox(ax, 55.8, 20.5, 38.4, 14.5, fc="#ECF5F0", ec="#8BB39C", lw=1.0, radius=1.3, zorder=3)
    ax.text(75.0, 32.3, "libcuda.so.1 Interception", ha="center", va="center", fontsize=9.2, fontweight="bold", color="#2E5641")
    ax.text(
        75.0,
        25.4,
        "• Reports CUDA 12.4 / sm_89 device\n• Overrides cuModuleLoad* → .mubin\n• Clamps integrator blockSize = 128\n• Context-safe unload & dlsym bridge",
        ha="center",
        va="center",
        fontsize=7.6,
        color=C_DARK,
        linespacing=1.28,
    )

    rbox(ax, 55.8, 5.0, 38.4, 11.2, fc="#FFFFFF", ec="#B6D0C1", lw=0.95, radius=1.3, zorder=3)
    ax.text(75.0, 13.1, "MUSA 5.2.0 Driver Runtime", ha="center", va="center", fontsize=9.0, fontweight="bold", color=C_DARK)
    ax.text(75.0, 8.4, "libmusa.so.1 native execution,\nstreams, textures & constant memory", ha="center", va="center", fontsize=7.6, color=C_MUTED, linespacing=1.25)

    ortho_arrow(ax, [(75.0, 39.2), (75.0, 35.0)], color="#6E9B82", lw=1.2)
    ortho_arrow(ax, [(75.0, 20.5), (75.0, 16.2)], color="#6E9B82", lw=1.2)
    # Cross-stage 1 -> 2 (.mubin loaded by shim)
    ortho_arrow(ax, [(46.8, 10.6), (51.3, 10.6), (51.3, 27.8), (55.8, 27.8)], color=C_PLUM, lw=1.3)

    # --- Stage 3 boxes ---
    rbox(ax, 103.2, 33.8, 42.6, 15.6, fc="#FFFFFF", ec="#DFC3B4", lw=0.95, radius=1.3, zorder=3)
    ax.text(124.5, 46.8, "Wavefront GPU Path Tracing", ha="center", va="center", fontsize=9.2, fontweight="bold", color="#6D3F2B")
    ax.text(
        124.5,
        39.6,
        "• BVH traversal: 1,024 thr/MP (33.3%)\n• intersect_shadow: 13.48× faster\n• Total GPU kernels: 5.85× faster\n• Multi-process N=4: 2.01 fps / 10% VRAM",
        ha="center",
        va="center",
        fontsize=7.6,
        color=C_DARK,
        linespacing=1.28,
    )

    # Bottom visual card with embedded rendered preview thumbnail
    rbox(ax, 103.2, 5.0, 42.6, 24.4, fc="#F5EEF2", ec="#C89EB0", lw=1.0, radius=1.3, zorder=3)
    ax.text(124.5, 26.8, "Verified Render Output (52.06 dB)", ha="center", va="center", fontsize=8.8, fontweight="bold", color=C_GT)

    if parity_src is not None and parity_src.exists():
        im = np.asarray(Image.open(parity_src).convert("RGB"))
        ih, iw = im.shape[:2]
        # Top-middle tile = MTT S5000 GPU RGB render, bottom-middle = IndexOB
        gpu_rgb = im[0 : ih // 2, iw // 3 : 2 * iw // 3]
        gpu_idx = im[ih // 2 : ih, iw // 3 : 2 * iw // 3]

        ax.imshow(gpu_rgb, extent=(105.5, 127.0, 10.2, 23.8), aspect="auto", zorder=4, interpolation="bicubic")
        ax.add_patch(Rectangle((105.5, 10.2), 21.5, 13.6, facecolor="none", edgecolor="#C89EB0", linewidth=0.8, zorder=5))
        ax.text(116.25, 7.6, "RGB Beauty (4 spp)", ha="center", va="center", fontsize=7.4, color=C_MUTED)

        ax.imshow(gpu_idx, extent=(129.0, 143.6, 10.2, 23.8), aspect="auto", zorder=4, interpolation="bicubic")
        ax.add_patch(Rectangle((129.0, 10.2), 14.6, 13.6, facecolor="none", edgecolor="#C89EB0", linewidth=0.8, zorder=5))
        ax.text(136.3, 7.6, "IndexOB (99.9996%)", ha="center", va="center", fontsize=7.4, color=C_MUTED)
    else:
        ax.text(124.5, 16.0, "RGB Beauty + 32-bit IndexOB EXR\n99.9996% exact object-ID match", ha="center", va="center", fontsize=8.0, color=C_MUTED)

    # Cross-stage 2 -> 3
    ortho_arrow(ax, [(94.2, 10.6), (98.7, 10.6), (98.7, 41.6), (103.2, 41.6)], color=C_PLUM, lw=1.3)
    ortho_arrow(ax, [(124.5, 33.8), (124.5, 29.4)], color="#A8745B", lw=1.2)

    out = ASSETS_DIR / "architecture_overview.png"
    fig.savefig(out, bbox_inches="tight", pad_inches=0.06)
    plt.close(fig)
    print(f"Saved {out}")


def build_perf_benchmark(results: dict, baseline: dict) -> None:
    """2x4 minimal academic bar grid modeled on fig2_external_r11.pdf & fig3_stitching_ablation.pdf."""
    fig = plt.figure(figsize=(10.6, 6.2))
    gs = fig.add_gridspec(2, 4, hspace=0.58, wspace=0.38, left=0.055, right=0.985, top=0.88, bottom=0.10)

    cube = results["default_cube_64spp"]
    b_prev = baseline["benchmarks"]
    r_prev = results["benchmarks_11frame_preview"]
    mp = results["multiprocess_single_gpu_sweep"]
    msys_b = results["msys_frame123_ms"]["unoptimized_baseline"]
    msys_o = results["msys_frame123_ms"]["optimized"]

    # Top shared legend (fig5 style)
    leg_handles = [
        mpatches.Patch(color=C_BASE, label="Unoptimized GPU"),
        mpatches.Patch(color=C_BLUE, label="CPU Cycles (same host)"),
        mpatches.Patch(color=C_INDIGO, label="MTT S5000 (1 process)"),
        mpatches.Patch(color=C_PLUM, label="MTT S5000 (best / 4p)"),
    ]
    fig.legend(
        handles=leg_handles,
        loc="upper center",
        bbox_to_anchor=(0.52, 0.992),
        ncol=4,
        frameon=False,
        fontsize=8.6,
        handlelength=1.4,
        columnspacing=1.8,
    )

    # --- Row (a): End-to-End Throughput (fps ↑) ---
    row_a = [
        (
            "Default Cube 64 spp (fps) ↑",
            ["CPU\n16T", "MUSA\n1p"],
            [cube["cpu_16t"]["steady_fps"], cube["gpu_musa"]["steady_fps"]],
            [C_BLUE, C_PLUM],
            (0, 14.4),
            [0, 4, 8, 12],
            f"{cube['gpu_musa']['speedup_vs_cpu_16t']:.2f}× vs CPU",
        ),
        (
            "preview Raw PNG (fps) ↑",
            ["Base\nGPU", "CPU\n16T", "MUSA\n1p", "MUSA\n4p"],
            [
                b_prev["gpu_raw_t16_png"]["steady_fps"],
                b_prev["cpu_raw_t16_png"]["steady_fps"],
                r_prev["gpu_raw_t16_png"]["steady_fps"],
                mp["raw_png"]["n4_t8"]["steady_overlap_fps"],
            ],
            [C_BASE, C_BLUE, C_INDIGO, C_PLUM],
            (0, 2.88),
            [0, 0.8, 1.6, 2.4],
            "5.41× GPU / 1.38× CPU",
        ),
        (
            "preview Denoised 8T (fps) ↑",
            ["Base\nGPU", "CPU\n8T", "MUSA\n1p"],
            [
                b_prev["gpu_den_t8_png"]["steady_fps"],
                b_prev["cpu_den_t8_png"]["steady_fps"],
                r_prev["gpu_den_t8_png"]["steady_fps"],
            ],
            [C_BASE, C_BLUE, C_PLUM],
            (0, 1.56),
            [0, 0.4, 0.8, 1.2],
            "3.34× GPU / 1.54× CPU",
        ),
        (
            "preview Full BMP (fps) ↑",
            ["Base\nGPU", "CPU\n16T", "MUSA\n1p", "MUSA\n4p"],
            [
                b_prev["gpu_full_t16_bmp"]["steady_fps"],
                b_prev["cpu_full_t16_bmp"]["steady_fps"],
                r_prev["gpu_full_t16_bmp"]["steady_fps"],
                mp["full_bmp"]["n4_t8"]["steady_overlap_fps"],
            ],
            [C_BASE, C_BLUE, C_INDIGO, C_PLUM],
            (0, 2.88),
            [0, 0.8, 1.6, 2.4],
            "5.31× GPU / 1.49× CPU",
        ),
    ]

    for col, (title, xlabels, vals, cols, ylim, yticks, note) in enumerate(row_a):
        ax = fig.add_subplot(gs[0, col])
        style_minimal_ax(ax, grid_axis="y")
        x = np.arange(len(vals))
        bar_w = 0.50 if len(vals) <= 3 else 0.56
        ax.bar(x, vals, width=bar_w, color=cols, edgecolor="none", zorder=3)
        for xi, v, c in zip(x, vals, cols):
            is_hero = c == C_PLUM
            ax.text(
                xi,
                v + (ylim[1] - ylim[0]) * 0.022,
                f"{v:.2f}",
                ha="center",
                va="bottom",
                fontsize=8.2,
                fontweight="bold" if is_hero else "normal",
                color=C_GT if is_hero else C_DARK,
            )
        ax.text(
            0.5,
            0.985,
            note,
            transform=ax.transAxes,
            ha="center",
            va="top",
            fontsize=7.6,
            fontweight="bold",
            color=C_GT,
        )
        ax.set_xticks(x)
        ax.set_xticklabels(xlabels)
        ax.set_ylim(*ylim)
        ax.set_yticks(yticks)
        ax.set_title(title, pad=10, fontweight="normal", color=C_DARK)

    fig.text(
        0.52,
        0.478,
        "(a) End-to-end steady-state rendering throughput on MTT S5000 vs. unoptimized GPU and same-host CPU (640×360)",
        ha="center",
        va="center",
        fontsize=9.3,
        color=C_DARK,
    )

    # --- Row (b): Per-Kernel GPU Latency (ms ↓) ---
    row_b = [
        (
            "Total 14 kernels (ms) ↓",
            msys_b["total_kernel_ms"],
            msys_o["total_kernel_ms"],
            (0, 2720),
            [0, 800, 1600, 2400],
        ),
        (
            "intersect_shadow (ms) ↓",
            msys_b["intersect_shadow"],
            msys_o["intersect_shadow"],
            (0, 1460),
            [0, 400, 800, 1200],
        ),
        (
            "intersect_closest (ms) ↓",
            msys_b["intersect_closest"],
            msys_o["intersect_closest"],
            (0, 780),
            [0, 250, 500, 750],
        ),
        (
            "shade_surface (ms) ↓",
            msys_b["shade_surface"],
            msys_o["shade_surface"],
            (0, 360),
            [0, 100, 200, 300],
        ),
    ]

    for col, (title, bv, ov, ylim, yticks) in enumerate(row_b):
        ax = fig.add_subplot(gs[1, col])
        style_minimal_ax(ax, grid_axis="y")
        x = np.array([0, 1])
        ax.bar(x, [bv, ov], width=0.46, color=[C_BASE, C_PLUM], edgecolor="none", zorder=3)
        ax.text(0, bv + ylim[1] * 0.025, f"{bv:,.1f}", ha="center", va="bottom", fontsize=8.2, color=C_DARK)
        ax.text(1, ov + ylim[1] * 0.025, f"{ov:,.1f}", ha="center", va="bottom", fontsize=8.4, fontweight="bold", color=C_GT)

        sp = bv / ov
        pct = (1.0 - ov / bv) * 100.0
        ax.text(
            0.98,
            0.80,
            f"{sp:.2f}× faster\n(−{pct:.1f}%)",
            transform=ax.transAxes,
            ha="right",
            va="top",
            fontsize=8.0,
            fontweight="bold",
            color=C_GT,
            linespacing=1.25,
            bbox=dict(facecolor="#FFFFFF", edgecolor="none", pad=1.2, alpha=0.92),
            zorder=5,
        )
        ax.set_xticks(x)
        ax.set_xticklabels(["Unoptimized\nBaseline", "Optimized\ncycles_musa"])
        ax.set_ylim(*ylim)
        ax.set_yticks(yticks)
        ax.set_xlim(-0.55, 1.55)
        ax.set_title(title, pad=10, fontweight="normal", color=C_DARK)

    fig.text(
        0.52,
        0.022,
        "(b) Per-kernel GPU execution latency (msys, preview.blend Frame 123, 4 spp; shade_shadow: 107.5 → 62.4 ms, 1.72×; init_from_camera: 5.29 → 0.39 ms, 13.73×)",
        ha="center",
        va="center",
        fontsize=9.1,
        color=C_DARK,
    )

    out = ASSETS_DIR / "perf_benchmark.png"
    fig.savefig(out, bbox_inches="tight", pad_inches=0.08)
    plt.close(fig)
    print(f"Saved {out}")


def build_multiprocess_scaling(results: dict, baseline: dict) -> None:
    """2-panel scaling & VRAM figure modeled on fig5_soup_controls.pdf."""
    mp = results["multiprocess_single_gpu_sweep"]
    b_prev = baseline["benchmarks"]

    ns = np.array([1, 2, 3, 4])
    raw_steady = np.array([mp["raw_png"][f"n{n}_t8"]["steady_overlap_fps"] for n in ns])
    full_steady = np.array([mp["full_bmp"][f"n{n}_t8"]["steady_overlap_fps"] for n in ns])
    full_e2e = np.array([mp["full_bmp"][f"n{n}_t8"]["e2e_fps"] for n in ns])
    vram_gib = np.array([mp["full_bmp"][f"n{n}_t8"]["vram_delta_mib"] / 1024.0 for n in ns])
    vram_mib = np.array([mp["full_bmp"][f"n{n}_t8"]["vram_delta_mib"] for n in ns])

    cpu_raw_16 = b_prev["cpu_raw_t16_png"]["steady_fps"]
    cpu_full_16 = b_prev["cpu_full_t16_bmp"]["steady_fps"]

    fig = plt.figure(figsize=(10.4, 4.15))
    gs = fig.add_gridspec(1, 2, width_ratios=[1.48, 1.0], wspace=0.28, left=0.065, right=0.98, top=0.80, bottom=0.19)

    # Top centered legend
    l_handles = [
        mpl.lines.Line2D([0], [0], color=C_PLUM, lw=1.8, marker="o", markersize=5.5, label="Raw PNG (Steady Overlap)"),
        mpl.lines.Line2D([0], [0], color=C_BLUE, lw=1.8, marker="s", markersize=5.0, label="Full BMP (+OIDN+IndexOB, Steady)"),
        mpl.lines.Line2D([0], [0], color=C_SAGE, lw=1.5, linestyle="--", marker="D", markersize=4.6, label="Full BMP (End-to-End)"),
        mpl.lines.Line2D([0], [0], color=C_BASE, lw=1.3, linestyle="--", label="16-Core CPU Reference"),
    ]
    fig.legend(
        handles=l_handles,
        loc="upper center",
        bbox_to_anchor=(0.52, 0.985),
        ncol=4,
        frameon=False,
        fontsize=8.2,
        columnspacing=1.4,
    )

    # --- Panel (a): Scaling curves ---
    ax1 = fig.add_subplot(gs[0, 0])
    style_minimal_ax(ax1, grid_axis="y")

    # Soft rose highlight band at N=4 (matching fig5_soup_controls.pdf)
    ax1.axvspan(3.72, 4.28, color=C_PLUM, alpha=0.09, zorder=0)

    ax1.axhline(cpu_raw_16, color=C_BASE, linestyle="--", linewidth=1.2, zorder=2)
    ax1.axhline(cpu_full_16, color=C_TERRA, linestyle=":", linewidth=1.35, zorder=2)

    ax1.plot(ns, raw_steady, color=C_PLUM, lw=1.9, marker="o", markersize=5.5, zorder=5)
    ax1.scatter([4], [raw_steady[-1]], color=C_PLUM, s=68, zorder=6)

    ax1.plot(ns, full_steady, color=C_BLUE, lw=1.9, marker="s", markersize=5.2, zorder=5)
    ax1.scatter([4], [full_steady[-1]], color=C_BLUE, s=54, zorder=6)

    ax1.plot(ns, full_e2e, color=C_SAGE, lw=1.5, linestyle="--", marker="D", markersize=4.8, zorder=4)

    # Non-overlapping right-side CPU labels
    ax1.text(4.32, cpu_raw_16 - 0.025, f"16T CPU Raw ({cpu_raw_16:.2f})", ha="right", va="top", fontsize=7.6, color=C_MUTED)
    ax1.text(4.32, cpu_full_16 - 0.025, f"16T CPU Full ({cpu_full_16:.2f})", ha="right", va="top", fontsize=7.6, color="#9C644C")

    # Point annotations (carefully placed, zero overlaps)
    for n, r_v, f_v, e_v in zip(ns, raw_steady, full_steady, full_e2e):
        if n == 1:
            ax1.text(n - 0.04, r_v + 0.035, f"{r_v:.2f}", ha="right", va="bottom", fontsize=7.9, color=C_GT)
        elif n == 4:
            ax1.text(n, r_v + 0.075, f"{r_v:.2f} fps", ha="center", va="bottom", fontsize=8.4, fontweight="bold", color=C_GT)
        else:
            ax1.text(n, r_v + 0.06, f"{r_v:.2f}", ha="center", va="bottom", fontsize=7.9, color=C_GT)

        if n == 1:
            ax1.text(n, f_v - 0.065, f"{f_v:.2f}", ha="center", va="top", fontsize=7.8, color="#3A668A")
        elif n == 2:
            ax1.text(n + 0.08, f_v - 0.02, f"{f_v:.2f}", ha="left", va="center", fontsize=7.8, color="#3A668A")
        elif n == 3:
            ax1.text(n + 0.06, f_v - 0.055, f"{f_v:.2f}", ha="left", va="top", fontsize=7.8, color="#3A668A")
        else:
            ax1.text(n + 0.09, f_v, f"{f_v:.2f}", ha="left", va="center", fontsize=8.2, fontweight="bold", color="#3A668A")

        if n == 4:
            ax1.text(n + 0.09, e_v, f"{e_v:.2f}", ha="left", va="center", fontsize=7.9, fontweight="bold", color="#48755C")
        else:
            ax1.text(n, e_v - 0.075, f"{e_v:.2f}", ha="center", va="top", fontsize=7.6, color="#48755C")

    ax1.set_xticks(ns)
    ax1.set_xticklabels([f"N={n}\n({n}×8T)" for n in ns])
    ax1.set_xlim(0.72, 4.44)
    ax1.set_ylim(0.70, 2.32)
    ax1.set_yticks([0.8, 1.2, 1.6, 2.0])
    ax1.set_title("Aggregate Throughput (fps) ↑", pad=10, color=C_DARK)
    ax1.text(0.5, -0.24, "(a) Single-GPU multi-process scaling (preview.blend, 4 spp)", transform=ax1.transAxes, ha="center", va="center", fontsize=8.9, color=C_DARK)

    # --- Panel (b): Peak VRAM Delta ---
    ax2 = fig.add_subplot(gs[0, 1])
    style_minimal_ax(ax2, grid_axis="y")

    bar_cols = [C_BLUE, C_INDIGO, C_SAGE, C_PLUM]
    ax2.bar(ns, vram_gib, width=0.50, color=bar_cols, edgecolor="none", zorder=3)
    for n, gib, mib, c in zip(ns, vram_gib, vram_mib, bar_cols):
        pct = (mib / 81920.0) * 100.0
        is_hero = c == C_PLUM
        ax2.text(
            n,
            gib + 0.32,
            f"+{gib:.1f} GiB\n({pct:.1f}%)",
            ha="center",
            va="bottom",
            fontsize=7.9,
            fontweight="bold" if is_hero else "normal",
            color=C_GT if is_hero else C_DARK,
            linespacing=1.2,
        )

    ax2.text(
        0.04,
        0.93,
        "80 GiB HBM capacity\nOnly 10.1% used at N=4",
        transform=ax2.transAxes,
        ha="left",
        va="top",
        fontsize=7.8,
        color=C_MUTED,
        linespacing=1.3,
    )
    ax2.set_xticks(ns)
    ax2.set_xticklabels([f"N={n}" for n in ns])
    ax2.set_ylim(0, 11.4)
    ax2.set_yticks([0, 3, 6, 9])
    ax2.set_title("Peak VRAM Delta (GiB) ↓", pad=10, color=C_DARK)
    ax2.text(0.5, -0.24, "(b) Memory footprint vs. 80 GiB MTT S5000 capacity", transform=ax2.transAxes, ha="center", va="center", fontsize=8.9, color=C_DARK)

    out = ASSETS_DIR / "multiprocess_scaling.png"
    fig.savefig(out, bbox_inches="tight", pad_inches=0.08)
    plt.close(fig)
    print(f"Saved {out}")


def build_parity_card(results: dict, src_grid_path: Path | None) -> None:
    """Clean serif-framed 2x3 visual & numerical parity plate."""
    if src_grid_path is None or not src_grid_path.exists():
        print("Skipping parity card (pass --parity-src to rebuild assets/parity_preview.png)")
        return

    img = np.asarray(Image.open(src_grid_path).convert("RGB"))
    h, w, _ = img.shape
    row_h = h // 2
    col_w = w // 3

    p = results["parity_gate_sync"]["preview_f121_vs_cpu"]
    raw_psnr = p["raw"]["psnr_db"]
    den_psnr = p["denoised"]["psnr_db"]
    idx_pct = p["indexob"]["exact_int_pct"]
    idx_exact = p["indexob"]["exact_int_pixels"]
    idx_tot = p["indexob"]["total_pixels"]

    fig = plt.figure(figsize=(10.6, 4.95))
    gs = fig.add_gridspec(2, 3, wspace=0.04, hspace=0.10, left=0.055, right=0.99, top=0.90, bottom=0.10)

    col_titles = [
        "CPU Cycles (Reference)",
        "MTT S5000 GPU (cycles_musa)",
        "Amplified Difference (|CPU − GPU|)",
    ]
    row_labels = ["RGB Beauty\n(Denoised)", "IndexOB Pass\n(32-bit EXR)"]

    for r in range(2):
        for c in range(3):
            ax = fig.add_subplot(gs[r, c])
            tile = img[r * row_h : (r + 1) * row_h, c * col_w : (c + 1) * col_w]
            ax.imshow(tile)
            ax.set_xticks([])
            ax.set_yticks([])
            for sp in ax.spines.values():
                sp.set_edgecolor(C_SPINE)
                sp.set_linewidth(0.8)
            if r == 0:
                ax.set_title(col_titles[c], fontsize=9.4, fontweight="bold" if c == 1 else "normal", pad=7, color=C_GT if c == 1 else C_DARK)
            if c == 0:
                ax.set_ylabel(row_labels[r], fontsize=8.8, color=C_MUTED, labelpad=7)

    fig.text(
        0.52,
        0.032,
        f"preview.blend Frame 121 (640×360, 4 spp, seed=0)  ·  Denoised PSNR: {den_psnr:.2f} dB  ·  Raw PSNR: {raw_psnr:.2f} dB  ·  IndexOB Exact Match: {idx_pct:.4f}% ({idx_exact:,} / {idx_tot:,} px)",
        ha="center",
        va="center",
        fontsize=8.8,
        color=C_DARK,
    )

    out = ASSETS_DIR / "parity_preview.png"
    fig.savefig(out, bbox_inches="tight", pad_inches=0.06)
    plt.close(fig)
    print(f"Saved {out}")


def main() -> None:
    ap = argparse.ArgumentParser(description="Generate README architecture, benchmark, and parity figures.")
    ap.add_argument("--parity-src", type=Path, default=None, help="Optional 2x3 raw parity grid PNG for architecture thumbnail and parity plate")
    args = ap.parse_args()

    ASSETS_DIR.mkdir(parents=True, exist_ok=True)
    # Remove superseded split-figure files if present
    for old in ("perf_overview.png", "kernel_breakdown.png"):
        old_p = ASSETS_DIR / old
        if old_p.exists():
            old_p.unlink()

    configure_style()
    results = json.loads((BENCH_DIR / "results.json").read_text())
    baseline = json.loads((BENCH_DIR / "baseline.json").read_text())

    build_architecture_overview(args.parity_src)
    build_perf_benchmark(results, baseline)
    build_multiprocess_scaling(results, baseline)
    build_parity_card(results, args.parity_src)


if __name__ == "__main__":
    main()
