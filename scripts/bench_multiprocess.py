#!/usr/bin/env python3
"""Multi-process concurrency benchmark for Blender 4.5.3 Cycles MUSA on a single MTT S5000 GPU."""

import argparse
import json
import os
import re
import shutil
import subprocess
import threading
import time
from pathlib import Path


DEFAULT_REPO = str(Path(__file__).resolve().parent.parent)
DEFAULT_BLENDER = os.environ.get("BLENDER_BIN") or shutil.which("blender") or "blender"
DEFAULT_DEPS = os.environ.get("CYCLES_MUSA_BLENDER_DEPS", "")
DEFAULT_BLEND = os.environ.get("CYCLES_MUSA_BLEND", "")
DEFAULT_FRAMES = "121,123,125,127,129,131,133,135,137,139,141"


def sample_gmi(gpu_idx: int) -> tuple[int, int]:
    """Return (gpu_util_pct, vram_used_mib) for the given GPU index."""
    out = subprocess.check_output(["mthreads-gmi", "-i", str(gpu_idx)], text=True, stderr=subprocess.DEVNULL)
    for line in out.splitlines():
        if "MTT S5000" in line:
            m_util = re.search(r"\|\s*(\d+)%\s+(\d+)MiB\(", line)
            if m_util:
                return int(m_util.group(1)), int(m_util.group(2))
    return -1, -1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--n", type=int, required=True, help="Number of concurrent Blender processes")
    ap.add_argument("--threads", type=int, default=8, help="Blender CPU threads per process")
    ap.add_argument("--denoise", type=int, default=1)
    ap.add_argument("--indexob", type=int, default=1)
    ap.add_argument("--fmt", default="BMP")
    ap.add_argument("--frames", default=DEFAULT_FRAMES)
    ap.add_argument("--samples", type=int, default=4)
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--gpu", type=int, default=0)
    ap.add_argument("--tag", required=True)
    ap.add_argument("--repo", "--poc", dest="poc", default=DEFAULT_REPO, help="Path to cycles_musa repository root")
    ap.add_argument("--blender", default=DEFAULT_BLENDER)
    ap.add_argument("--deps", default=DEFAULT_DEPS, help="Optional extra shared library dir for Blender dependencies")
    ap.add_argument("--blend", default=DEFAULT_BLEND, help="Path to .blend file (or set CYCLES_MUSA_BLEND)")
    ap.add_argument("--kernel", default="")
    ap.add_argument("--max-block-size", default="")
    ap.add_argument("--out-dir", default="/tmp/mp_bench")
    ap.add_argument("--out-json", default="")
    args = ap.parse_args()

    if not args.blend:
        ap.error("--blend is required (or set CYCLES_MUSA_BLEND)")

    poc = Path(args.poc)
    kernel = args.kernel or os.environ.get("CYCLES_MUSA_KERNEL") or str(poc / "kernel_mp_31.mubin")
    run_root = Path(args.out_dir) / args.tag
    if run_root.exists():
        shutil.rmtree(run_root)
    run_root.mkdir(parents=True, exist_ok=True)

    _, guard_base_mib = sample_gmi(args.gpu)

    env = os.environ.copy()
    for bad in ("CYCLES_MUSA_SHIM_SYNC", "CYCLES_MUSA_SHIM_DEBUG", "MUSA_LAUNCH_BLOCKING"):
        env.pop(bad, None)
    env["MUSA_VISIBLE_DEVICES"] = str(args.gpu)
    env["MTHREADS_VISIBLE_DEVICES"] = str(args.gpu)
    env["CYCLES_MUSA_KERNEL"] = kernel
    env["MKL_NUM_THREADS"] = "1"
    if args.max_block_size:
        env["CYCLES_MUSA_MAX_BLOCK_SIZE"] = str(args.max_block_size)
    ld_parts = [str(poc / "shim")]
    if args.deps:
        ld_parts.append(args.deps)
    ld_parts.append("/usr/local/musa/lib")
    if env.get("LD_LIBRARY_PATH"):
        ld_parts.append(env["LD_LIBRARY_PATH"])
    env["LD_LIBRARY_PATH"] = ":".join(ld_parts)

    stop_evt = threading.Event()
    utils: list[int] = []
    vrams: list[int] = []

    def sampler():
        while not stop_evt.is_set():
            try:
                u, m = sample_gmi(args.gpu)
                if u >= 0:
                    utils.append(u)
                    vrams.append(m)
            except Exception:
                pass
            stop_evt.wait(0.2)

    th = threading.Thread(target=sampler, daemon=True)
    th.start()

    procs = []
    log_files = []
    t0_wall = time.monotonic()
    for w in range(args.n):
        w_dir = run_root / f"w{w}"
        w_dir.mkdir(parents=True, exist_ok=True)
        t_json = w_dir / "timings.json"
        log_f = open(w_dir / "blender.log", "w")
        log_files.append(log_f)
        cmd = [
            args.blender,
            "-b",
            "--python",
            str(poc / "scripts" / "verify_cycles_musa.py"),
            "--",
            "render",
            "--blend",
            args.blend,
            "--device",
            "GPU",
            "--threads",
            str(args.threads),
            "--samples",
            str(args.samples),
            "--seed",
            str(args.seed),
            "--denoise",
            str(args.denoise),
            "--indexob",
            str(args.indexob),
            "--camera",
            "EgoCamera_0",
            "--frames",
            args.frames,
            "--fmt",
            args.fmt,
            "--persistent",
            "1",
            "--out-dir",
            str(w_dir),
            "--timings-json",
            str(t_json),
        ]
        procs.append(subprocess.Popen(cmd, env=env, stdout=log_f, stderr=subprocess.STDOUT))

    rcs = [p.wait() for p in procs]
    wall_s = time.monotonic() - t0_wall
    stop_evt.set()
    th.join(timeout=2.0)
    for f in log_files:
        f.close()

    frames = [int(x) for x in args.frames.split(",") if x.strip()]
    last_frame = frames[-1]
    ext = ".bmp" if args.fmt.upper() == "BMP" else ".png"
    steady_count_per_worker = max(1, len(frames) - 1)

    workers = []
    for w in range(args.n):
        w_dir = run_root / f"w{w}"
        log_text = (w_dir / "blender.log").read_text(errors="replace")
        has_musa_err = ("Illegal address" in log_text) or ("CUDA queue" in log_text and "error" in log_text.lower())
        img_path = w_dir / f"frame_{last_frame:04d}{ext}"
        exr_path = w_dir / "exr" / f"index_{last_frame:04d}.exr"
        img_ok = img_path.exists() and img_path.stat().st_size > 0
        exr_ok = (not args.indexob) or (exr_path.exists() and exr_path.stat().st_size > 0)
        t_json = w_dir / "timings.json"
        ts = json.loads(t_json.read_text()) if t_json.exists() else {}
        workers.append(
            {
                "worker": w,
                "rc": rcs[w],
                "musa_err": has_musa_err,
                "img_ok": img_ok,
                "exr_ok": exr_ok,
                "load_s": ts.get("load_s"),
                "warmup_ms": ts.get("warmup_ms"),
                "steady_mean_ms": ts.get("steady_mean_ms"),
                "steady_median_ms": ts.get("steady_median_ms"),
                "steady_p90_ms": ts.get("steady_p90_ms"),
                "steady_fps": ts.get("steady_fps"),
                "steady_start_ts": ts.get("steady_start_ts"),
                "steady_end_ts": ts.get("steady_end_ts"),
            }
        )

    all_ok = all(w["rc"] == 0 and not w["musa_err"] and w["img_ok"] and w["exr_ok"] and w["steady_mean_ms"] for w in workers)
    if not all_ok:
        result = {"tag": args.tag, "ok": False, "n": args.n, "workers": workers}
        print(json.dumps(result, indent=2))
        raise SystemExit(1)

    st_starts = [w["steady_start_ts"] for w in workers]
    st_ends = [w["steady_end_ts"] for w in workers]
    overlap_s = max(st_ends) - min(st_starts)
    agg_steady_overlap = (steady_count_per_worker * args.n) / overlap_s
    agg_steady_sum = sum(1000.0 / w["steady_mean_ms"] for w in workers)
    agg_e2e = (len(frames) * args.n) / wall_s
    peak_vram = max(vrams) if vrams else guard_base_mib

    result = {
        "tag": args.tag,
        "ok": True,
        "n": args.n,
        "threads_per_worker": args.threads,
        "denoise": bool(args.denoise),
        "indexob": bool(args.indexob),
        "fmt": args.fmt.upper(),
        "frames": frames,
        "wall_s": round(wall_s, 3),
        "steady_overlap_s": round(overlap_s, 3),
        "aggregate_steady_fps_overlap": round(agg_steady_overlap, 4),
        "aggregate_steady_fps_sum": round(agg_steady_sum, 4),
        "aggregate_e2e_fps": round(agg_e2e, 4),
        "per_worker_steady_mean_ms_avg": round(sum(w["steady_mean_ms"] for w in workers) / args.n, 2),
        "per_worker_steady_p90_ms_max": round(max(w["steady_p90_ms"] for w in workers), 2),
        "per_worker_steady_fps_avg": round(sum(w["steady_fps"] for w in workers) / args.n, 4),
        "guard_base_mib": guard_base_mib,
        "peak_vram_mib": peak_vram,
        "vram_delta_mib": peak_vram - guard_base_mib,
        "mean_gpu_util_pct": round(sum(utils) / len(utils), 1) if utils else 0.0,
        "max_gpu_util_pct": max(utils) if utils else 0,
        "workers": workers,
    }
    if args.out_json:
        Path(args.out_json).parent.mkdir(parents=True, exist_ok=True)
        Path(args.out_json).write_text(json.dumps(result, indent=2))
    print("MP_BENCH_RESULT", json.dumps(result), flush=True)


if __name__ == "__main__":
    main()
