#!/usr/bin/env python3
"""Render matching indirect/mesh images and record pixel differences."""
import argparse
import csv
import json
import subprocess
from pathlib import Path

def pixels(path):
    with path.open("rb") as f:
        if f.readline().strip() != b"P6":
            raise ValueError("Expected P6 PPM")
        width, height = map(int, f.readline().split())
        if f.readline().strip() != b"255":
            raise ValueError("Expected 8-bit PPM")
        data = f.read()
    if len(data) != width * height * 3:
        raise ValueError("Invalid PPM size")
    return (width, height), data

def main():
    p = argparse.ArgumentParser()
    p.add_argument("mesh")
    p.add_argument("--exe", default="./build-mesh/bezier_view")
    p.add_argument("--out", default="results/mesh-check")
    p.add_argument("--width", type=int, default=640)
    p.add_argument("--height", type=int, default=480)
    p.add_argument("--camera", type=int, default=0)
    p.add_argument("--epsilon", type=float, default=0.5)
    p.add_argument("--lambda-value", type=float, default=0.5)
    a = p.parse_args()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    images = {}
    for mode in ("indirect", "mesh"):
        image = out / (mode + ".ppm")
        stats = out / (mode + ".csv")
        subprocess.run([a.exe, a.mesh, "--headless", str(image), "--mode", mode,
                        "--paper-camera", "1", "--camera", str(a.camera),
                        "--epsilon", str(a.epsilon), "--lambda", str(a.lambda_value),
                        "--width", str(a.width), "--height", str(a.height),
                        "--frames", "1", "--stats", str(stats)], check=True)
        with stats.open(newline="") as f:
            row = next(csv.DictReader(f))
        if row["overflow"] not in ("", "0"):
            raise RuntimeError(mode + " leaf capacity exceeded")
        images[mode] = pixels(image)
    size, x = images["indirect"]
    size2, y = images["mesh"]
    if size != size2:
        raise RuntimeError("Image dimensions differ")
    diffs = [abs(a-b) for a,b in zip(x,y)]
    changed = sum(any(diffs[i:i+3]) for i in range(0,len(diffs),3))
    result = dict(width=size[0], height=size[1],
                  mean_absolute_channel_difference=sum(diffs)/len(diffs),
                  max_channel_difference=max(diffs),
                  changed_pixel_fraction=changed/(size[0]*size[1]))
    (out / "comparison.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps(result, indent=2))

if __name__ == "__main__":
    main()
