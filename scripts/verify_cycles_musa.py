#!/usr/bin/env python3
"""Verification, visual parity, IndexOB exactness, and benchmark runner for Blender 4.5.3 Cycles MUSA."""

import argparse
import json
import math
import os
import time
from pathlib import Path

import bpy
import numpy as np


def configure_device(scene, device_kind: str, threads: int):
    scene.render.engine = "CYCLES"
    if device_kind == "GPU":
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "CUDA"
        prefs.get_devices()
        cuda_devs = [d for d in prefs.devices if d.type == "CUDA"]
        if not cuda_devs:
            raise RuntimeError("No CUDA/MUSA Cycles device found")
        for d in prefs.devices:
            d.use = (d.type == "CUDA")
        scene.cycles.device = "GPU"
        scene.render.threads_mode = "FIXED"
        scene.render.threads = int(threads)
    else:
        scene.cycles.device = "CPU"
        scene.render.threads_mode = "FIXED"
        scene.render.threads = int(threads)


def configure_scene(scene, samples: int, seed: int, use_denoising: bool, persistent: bool):
    scene.render.resolution_x = 640
    scene.render.resolution_y = 360
    scene.render.resolution_percentage = 100
    scene.cycles.samples = int(samples)
    scene.cycles.seed = int(seed)
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.max_bounces = 5
    scene.cycles.transparent_max_bounces = 16
    scene.cycles.volume_bounces = 0
    scene.cycles.light_sampling_threshold = 0.01
    scene.render.use_persistent_data = bool(persistent)
    scene.cycles.use_denoising = bool(use_denoising)
    if use_denoising:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
        scene.cycles.denoising_use_gpu = False
        scene.cycles.denoising_prefilter = "FAST"


def setup_indexob(scene, exr_dir: Path):
    exr_dir.mkdir(parents=True, exist_ok=True)
    for o in scene.objects:
        o.pass_index = int(o.get("person_id", -1)) + 1
    layer = next(v for v in scene.view_layers if v.use)
    layer.use_pass_object_index = True
    layer.pass_alpha_threshold = 0.01
    if hasattr(layer, "update_render_passes"):
        layer.update_render_passes()
    scene.use_nodes = True
    scene.render.use_compositing = True
    tree = scene.node_tree
    tree.nodes.clear()
    rl = tree.nodes.new("CompositorNodeRLayers")
    rl.scene = scene
    rl.layer = layer.name
    comp = tree.nodes.new("CompositorNodeComposite")
    tree.links.new(rl.outputs["Image"], comp.inputs["Image"])
    out = tree.nodes.new("CompositorNodeOutputFile")
    out.base_path = str(exr_dir)
    out.format.file_format = "OPEN_EXR"
    out.format.color_depth = "32"
    out.format.color_mode = "BW"
    out.format.exr_codec = "NONE"
    out.file_slots[0].path = "index_"
    tree.links.new(rl.outputs["IndexOB"], out.inputs[0])
    return exr_dir


def load_image_array(path: str, channels: int = 3) -> np.ndarray:
    im = bpy.data.images.load(path, check_existing=False)
    w, h = im.size
    ch = im.channels
    buf = np.empty(w * h * ch, dtype=np.float32)
    im.pixels.foreach_get(buf)
    bpy.data.images.remove(im)
    return buf.reshape(h, w, ch)[:, :, :channels]


def save_rgb_png(arr: np.ndarray, path: str):
    h, w, _ = arr.shape
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(arr, 0.0, 1.0)
    im = bpy.data.images.new("out_vis", width=w, height=h, alpha=True)
    im.pixels.foreach_set(rgba.ravel())
    im.filepath_raw = path
    im.file_format = "PNG"
    im.save()
    bpy.data.images.remove(im)


def compute_rgb_metrics(cpu_img: np.ndarray, gpu_img: np.ndarray) -> dict:
    assert np.all(np.isfinite(cpu_img)) and np.all(np.isfinite(gpu_img)), "Non-finite pixels!"
    diff = np.abs(cpu_img - gpu_img)
    mse = float(np.mean((cpu_img - gpu_img) ** 2))
    psnr = 99.99 if mse == 0.0 else 10.0 * math.log10(1.0 / mse)
    return {
        "psnr_db": round(psnr, 3),
        "mae": round(float(np.mean(diff)), 6),
        "max_diff": round(float(np.max(diff)), 6),
        "mean_cpu": round(float(cpu_img.mean()), 5),
        "mean_gpu": round(float(gpu_img.mean()), 5),
    }


def main():
    # Blender passes "--" before user args
    argv = []
    if "--" in os.sys.argv:
        argv = os.sys.argv[os.sys.argv.index("--") + 1 :]
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_ren = sub.add_parser("render")
    p_ren.add_argument("--blend", default="")
    p_ren.add_argument("--device", choices=["CPU", "GPU"], required=True)
    p_ren.add_argument("--threads", type=int, default=16)
    p_ren.add_argument("--samples", type=int, default=4)
    p_ren.add_argument("--seed", type=int, default=0)
    p_ren.add_argument("--denoise", type=int, default=1)
    p_ren.add_argument("--indexob", type=int, default=0)
    p_ren.add_argument("--camera", default="")
    p_ren.add_argument("--frames", default="1")
    p_ren.add_argument("--out-dir", required=True)
    p_ren.add_argument("--fmt", default="PNG")
    p_ren.add_argument("--persistent", type=int, default=1)
    p_ren.add_argument("--timings-json", default="")

    p_cmp = sub.add_parser("compare")
    p_cmp.add_argument("--cpu-raw", required=True)
    p_cmp.add_argument("--gpu-raw", required=True)
    p_cmp.add_argument("--cpu-den", required=True)
    p_cmp.add_argument("--gpu-den", required=True)
    p_cmp.add_argument("--cpu-exr", default="")
    p_cmp.add_argument("--gpu-exr", default="")
    p_cmp.add_argument("--out-png", required=True)
    p_cmp.add_argument("--out-json", default="")

    args = ap.parse_args(argv)

    if args.cmd == "render":
        out_dir = Path(args.out_dir)
        out_dir.mkdir(parents=True, exist_ok=True)
        t0_load = time.perf_counter()
        if args.blend:
            bpy.ops.wm.open_mainfile(filepath=args.blend)
        load_s = time.perf_counter() - t0_load

        s = bpy.context.scene
        configure_device(s, args.device, args.threads)
        configure_scene(s, args.samples, args.seed, bool(args.denoise), bool(args.persistent))
        if args.camera and args.camera in bpy.data.objects:
            s.camera = bpy.data.objects[args.camera]
            if args.camera.startswith("EgoCamera_") and args.blend:
                cam_id = int(args.camera.split("_")[-1])
                hm_path = Path(args.blend).parent / "head-materials.json"
                if hm_path.exists():
                    head_materials = json.loads(hm_path.read_text())
                    for j, names in enumerate(head_materials):
                        for n in names:
                            if n in bpy.data.materials and "EGO_HIDE_SWITCH" in bpy.data.materials[n].node_tree.nodes:
                                bpy.data.materials[n].node_tree.nodes["EGO_HIDE_SWITCH"].inputs[1].default_value = int(cam_id == j)
                head_kw = ("hair", "eye", "lash", "teeth", "brow", "headphone", "hat")
                for o in s.objects:
                    if o.type == "MESH" and o.get("person_id", -1) == cam_id and any(k in o.name.lower() for k in head_kw):
                        o.visible_camera = False

        s.render.image_settings.file_format = args.fmt.upper()
        if args.fmt.upper() == "PNG":
            s.render.image_settings.compression = 0
        ext = ".bmp" if args.fmt.upper() == "BMP" else ".png"

        if args.indexob:
            setup_indexob(s, out_dir / "exr")

        frames = [int(x) for x in args.frames.split(",") if x.strip()]
        per_frame_s = []
        steady_start_ts = None
        for idx, fr in enumerate(frames):
            if idx == 1 or (idx == 0 and len(frames) == 1):
                steady_start_ts = time.monotonic()
            s.frame_set(fr)
            s.render.filepath = str(out_dir / f"frame_{fr:04d}{ext}")
            tf0 = time.perf_counter()
            bpy.ops.render.render(write_still=True)
            dt = time.perf_counter() - tf0
            per_frame_s.append(dt)
            print(f"FRAME_DONE frame={fr} idx={idx} sec={dt:.4f}", flush=True)
        steady_end_ts = time.monotonic()

        summary = {
            "device": args.device,
            "threads": args.threads,
            "samples": args.samples,
            "denoise": bool(args.denoise),
            "indexob": bool(args.indexob),
            "fmt": args.fmt.upper(),
            "load_s": load_s,
            "frames": frames,
            "per_frame_s": per_frame_s,
            "warmup_ms": per_frame_s[0] * 1000.0 if per_frame_s else 0.0,
            "steady_start_ts": steady_start_ts,
            "steady_end_ts": steady_end_ts,
        }
        steady = per_frame_s[1:] if len(per_frame_s) > 1 else per_frame_s
        steady_sorted = sorted(steady)
        mean_s = sum(steady) / len(steady)
        med_s = steady_sorted[len(steady_sorted) // 2]
        p90_s = steady_sorted[min(len(steady_sorted) - 1, int(0.9 * len(steady_sorted)))]
        summary["steady_mean_ms"] = mean_s * 1000.0
        summary["steady_median_ms"] = med_s * 1000.0
        summary["steady_p90_ms"] = p90_s * 1000.0
        summary["steady_fps"] = 1.0 / mean_s if mean_s > 0 else 0.0
        if args.timings_json:
            Path(args.timings_json).write_text(json.dumps(summary, indent=2))
        print("TIMING_SUMMARY", json.dumps(summary), flush=True)

    elif args.cmd == "compare":
        cr = load_image_array(args.cpu_raw, 3)
        gr = load_image_array(args.gpu_raw, 3)
        cd = load_image_array(args.cpu_den, 3)
        gd = load_image_array(args.gpu_den, 3)
        res = {
            "raw": compute_rgb_metrics(cr, gr),
            "denoised": compute_rgb_metrics(cd, gd),
        }

        if args.cpu_exr and args.gpu_exr:
            ci_f = load_image_array(args.cpu_exr, 1)[:, :, 0]
            gi_f = load_image_array(args.gpu_exr, 1)[:, :, 0]
            ci = np.rint(ci_f).astype(np.int32)
            gi = np.rint(gi_f).astype(np.int32)
            n_px = int(ci.size)
            exact_int = int(np.sum(ci == gi))
            exact_f32 = int(np.sum(ci_f == gi_f))
            mismatch = (ci != gi).astype(np.float32)
            res["indexob"] = {
                "total_pixels": n_px,
                "exact_int_pixels": exact_int,
                "exact_int_pct": round(100.0 * exact_int / n_px, 6),
                "exact_f32_pixels": exact_f32,
                "exact_f32_pct": round(100.0 * exact_f32 / n_px, 6),
                "cpu_nonzero_pixels": int(np.sum(ci > 0)),
                "gpu_nonzero_pixels": int(np.sum(gi > 0)),
                "mismatch_pixels": n_px - exact_int,
            }
            # Visual grid: top = CPU den | GPU den | 10x diff, bottom = CPU IndexOB | GPU IndexOB | mismatch
            dd = np.clip(np.abs(cd - gd) * 10.0, 0.0, 1.0)
            row_top = np.concatenate([cd, gd, dd], axis=1)

            def colorize_id(arr):
                out = np.zeros((arr.shape[0], arr.shape[1], 3), dtype=np.float32)
                out[arr == 1] = [0.2, 0.85, 0.3]
                out[arr == 2] = [0.25, 0.55, 1.0]
                out[arr >= 3] = [1.0, 0.6, 0.1]
                return out

            mm_vis = np.stack([mismatch, np.zeros_like(mismatch), mismatch * 0.5], axis=-1)
            row_bot = np.concatenate([colorize_id(ci), colorize_id(gi), mm_vis], axis=1)
            grid = np.concatenate([row_bot, row_top], axis=0)
        else:
            dr = np.clip(np.abs(cr - gr) * 10.0, 0.0, 1.0)
            dd = np.clip(np.abs(cd - gd) * 10.0, 0.0, 1.0)
            row_top = np.concatenate([cr, gr, dr], axis=1)
            row_bot = np.concatenate([cd, gd, dd], axis=1)
            grid = np.concatenate([row_bot, row_top], axis=0)

        save_rgb_png(grid, args.out_png)
        if args.out_json:
            Path(args.out_json).write_text(json.dumps(res, indent=2))
        print("COMPARE_RESULT", json.dumps(res), flush=True)


if __name__ == "__main__":
    main()
