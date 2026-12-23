#!/usr/bin/env python3
"""Run the Vulkan viewer across modes, tolerances and orbit cameras."""
import argparse
import json
import re
import subprocess
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("mesh")
parser.add_argument("--exe", default="./build-linux/bezier_view")
parser.add_argument("--frames", type=int, default=120)
parser.add_argument("--output", default="benchmark-linux.json")
args = parser.parse_args()
results = []
for mode in ("tess", "indirect"):
    for epsilon in (0.5, 1.0, 2.0):
        for camera in range(6):
            cmd = [args.exe, args.mesh, "--mode", mode, "--frames", str(args.frames),
                   "--epsilon", str(epsilon), "--camera", str(camera)]
            run = subprocess.run(cmd, text=True, capture_output=True)
            if run.returncode:
                raise RuntimeError(f"{cmd}\n{run.stderr}")
            match = re.search(r"^BENCHMARK (.+)$", run.stdout, re.MULTILINE)
            if not match:
                raise RuntimeError(f"No benchmark output: {run.stdout}")
            record = dict(part.split("=", 1) for part in match.group(1).split())
            record.update(epsilon=epsilon, camera=camera)
            results.append(record)
            print(mode, epsilon, camera, record)
Path(args.output).write_text(json.dumps(results, indent=2), encoding="utf-8")
