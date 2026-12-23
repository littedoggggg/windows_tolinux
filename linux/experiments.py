#!/usr/bin/env python3
"""Headless Vulkan experiment runner. Reference renders are tessellation proxies."""
import argparse
import csv
import json
import statistics
import subprocess
from pathlib import Path

def run(cmd):
    subprocess.run([str(x) for x in cmd], check=True)

def render(args, image, mode, epsilon, camera, lam, frames=1, extra=()):
    run([args.exe, args.mesh, "--headless", image, "--mode", mode,
         "--epsilon", epsilon, "--camera", camera, "--lambda", lam, "--paper-camera", 1,
         "--width", args.width, "--height", args.height, "--frames", frames, *extra])

def write_csv(path, rows):
    if not rows:
        return
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)

def save_render_png(ppm, png):
    # Headless Vulkan writes linear UNORM. FLIP LDR expects sRGB.
    from PIL import Image
    lut = [round(255 * (12.92 * (i / 255) if i / 255 <= 0.0031308
           else 1.055 * (i / 255) ** (1 / 2.4) - 0.055)) for i in range(256)]
    with Image.open(ppm) as im:
        im.convert("RGB").point(lut * 3).save(png)

def quality(args, out):
    import flip_evaluator as flip
    from PIL import Image
    rows = []
    for camera in range(6):
        ref = out / f"reference_c{camera}.png"
        if args.references:
            source = Path(args.references) / f"reference_c{camera}.png"
            with Image.open(source) as im:
                im.convert("RGB").save(ref)
        else:
            ppm = out / f"reference_c{camera}.ppm"
            render(args, ppm, "tess", args.reference_epsilon, camera, 0.5, extra=("--reference", 1))
            save_render_png(ppm, ref)
        for epsilon in (0.5, 1.0, 2.0):
            for mode in (("tess", "indirect", "mesh") if args.include_mesh else ("tess", "indirect")):
                stem = f"{mode}_e{epsilon}_c{camera}"
                ppm, png = out / (stem + ".ppm"), out / (stem + ".png")
                render(args, ppm, mode, epsilon, camera, 0.5)
                save_render_png(ppm, png)
                _, error, _ = flip.evaluate(str(ref), str(png), "LDR")
                rows.append(dict(camera=camera, epsilon=epsilon, mode=mode,
                                 mean_flip=float(error),
                                 reference="external" if args.references else "max_tessellation_proxy"))
                write_csv(out / "quality.csv", rows)
    (out / "quality.json").write_text(json.dumps(rows, indent=2), encoding="utf-8")
    lines = ["% FLIP errors; reference type recorded in quality.csv", r"\begin{tabular}{llrrrrrr}",
             r"\hline", r"$\epsilon$ & Mode & C0 & C1 & C2 & C3 & C4 & C5 \\", r"\hline"]
    for eps in (0.5, 1.0, 2.0):
        for mode in (("tess", "indirect", "mesh") if args.include_mesh else ("tess", "indirect")):
            vals = [r["mean_flip"] for r in rows if r["epsilon"] == eps and r["mode"] == mode]
            lines.append(f"{eps} & {mode} & " + " & ".join(f"{v:.5f}" for v in vals) + r" \\")
        lines.append(r"\hline")
    lines.append(r"\end{tabular}")
    (out / "quality.tex").write_text("\n".join(lines)+"\n", encoding="utf-8")

def benchmark(args, out):
    rows = []
    for lam in (0.5, 0.0):
        for epsilon in (0.5, 1.0, 2.0):
            for mode in (("tess", "indirect", "mesh") if args.include_mesh else ("tess", "indirect")):
                if lam == 0 and mode == "tess":
                    continue
                for repeat in range(args.repeats):
                    stem = f"{mode}_e{epsilon}_l{lam}_r{repeat}"
                    stats = out / (stem + ".csv")
                    total = args.frames + args.warmup
                    render(args, out / (stem+".ppm"), mode, epsilon, 0, lam, total,
                           ("--stats", stats, "--orbit-frames", args.frames))
                    with stats.open(newline="") as f:
                        all_samples = list(csv.DictReader(f))
                    if any(r["overflow"] not in ("", "0") for r in all_samples):
                        raise RuntimeError("Leaf capacity exceeded; results invalid")
                    samples = all_samples[args.warmup:]
                    if len(samples) != args.frames:
                        raise RuntimeError("Unexpected frame count")
                    if any(r["overflow"] not in ("", "0") for r in samples):
                        raise RuntimeError("Leaf capacity exceeded; results invalid")
                    def median(field):
                        v = [float(r[field]) for r in samples if r[field] != ""]
                        return statistics.median(v) if v else None
                    total_ms = statistics.median(float(r["compute_ms"])+float(r["graphics_ms"])
                                                 for r in samples) if samples[0]["compute_ms"] else None
                    triangles = median("triangles")
                    wedge_ratio = statistics.median(
                        int(r["wedges"])/int(r["triangles"]) if int(r["triangles"]) else 0
                        for r in samples) if mode in ("indirect", "mesh") else None
                    rows.append(dict(mode=mode, epsilon=epsilon, lambda_value=lam, repeat=repeat,
                                     frames=len(samples), median_gpu_ms=total_ms,
                                     median_compute_ms=median("compute_ms"),
                                     median_graphics_ms=median("graphics_ms"),
                                     median_triangles=triangles, median_wedge_fraction=wedge_ratio))
                    write_csv(out / "benchmark.csv", rows)
    (out / "benchmark.json").write_text(json.dumps(rows, indent=2), encoding="utf-8")
    lines = [r"\begin{tabular}{rrrrrr}", r"\hline",
             r"$\lambda$ & $\epsilon$ & Mode & GPU ms & Triangles & Wedge fraction \\", r"\hline"]
    def fmt(x):
        return "--" if x is None else f"{x:.4f}"
    for r in rows:
        lines.append(f'{r["lambda_value"]} & {r["epsilon"]} & {r["mode"]} & '
                     + " & ".join(fmt(r[k]) for k in ("median_gpu_ms","median_triangles","median_wedge_fraction"))
                     + r" \\")
    lines.append(r"\end{tabular}")
    (out / "benchmark.tex").write_text("\n".join(lines)+"\n", encoding="utf-8")

def main():
    p = argparse.ArgumentParser()
    p.add_argument("task", choices=["quality", "benchmark"])
    p.add_argument("mesh")
    p.add_argument("--exe", default="./build-headless/bezier_view")
    p.add_argument("--out", default="experiment-results")
    p.add_argument("--width", type=int, default=1920)
    p.add_argument("--height", type=int, default=1080)
    p.add_argument("--include-mesh", action="store_true", help="Include VK_EXT_mesh_shader path (requires support)")
    p.add_argument("--references", help="Directory containing reference_c0.png ... reference_c5.png")
    p.add_argument("--reference-epsilon", type=float, default=0.01)
    p.add_argument("--frames", type=int, default=2000)
    p.add_argument("--warmup", type=int, default=20)
    p.add_argument("--repeats", type=int, default=1)
    args = p.parse_args()
    if min(args.width, args.height, args.frames, args.repeats) < 1 or args.warmup < 0:
        p.error("Invalid dimensions or frame counts")
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    (quality if args.task == "quality" else benchmark)(args, out)

if __name__ == "__main__":
    main()
