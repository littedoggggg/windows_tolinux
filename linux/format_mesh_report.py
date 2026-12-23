#!/usr/bin/env python3
"""Create a self-contained HTML report from Vulkan experiment CSV files."""
import argparse
import base64
import csv
import html
import io
import statistics
from pathlib import Path


def read_csv(path):
    with Path(path).open(encoding="utf-8-sig", newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError(f"Empty CSV: {path}")
    return rows


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--quality", default="results/mesh-quality-final/quality.csv")
    p.add_argument("--perf", default="results/mesh-perf-final/benchmark.csv")
    p.add_argument("--out", default="results/mesh-report.html")
    p.add_argument("--device", default="未填写")
    a = p.parse_args()
    q, b = read_csv(a.quality), read_csv(a.perf)
    quality = {(int(r["camera"]), float(r["epsilon"]), r["mode"]): float(r["mean_flip"])
               for r in q}
    modes = [("tess", "Tessellation"), ("indirect", "Indirect"), ("mesh", "Mesh Shader")]
    epsilons = (0.5, 1.0, 2.0)

    def thumbnail(camera):
        path = Path(a.quality).parent / f"reference_c{camera}.png"
        if not path.exists():
            return f"View {camera + 1}"
        from PIL import Image
        with Image.open(path) as image:
            image.thumbnail((320, 180))
            buf = io.BytesIO()
            image.convert("RGB").save(buf, format="PNG")
        encoded = base64.b64encode(buf.getvalue()).decode("ascii")
        return f'<img alt="View {camera + 1}" src="data:image/png;base64,{encoded}"><small>View {camera + 1}</small>'

    def metric(mode, eps, lam, field):
        values = [float(r[field]) for r in b
                  if r["mode"] == mode and float(r["epsilon"]) == eps
                  and float(r["lambda_value"]) == lam and r.get(field) not in (None, "", "None")]
        return statistics.median(values) if values else None

    def fmt(value, kind):
        if value is None:
            return "—"
        if kind == "time":
            return f"{value:.3f} ms"
        return f"{value:,.0f}"

    qrows = []
    for eps in epsilons:
        for i, (mode, label) in enumerate(modes):
            cells = ['<td rowspan="3">' + f"{eps:g}</td>"] if i == 0 else []
            cells.append(f'<td class="label">{label}</td>')
            for camera in range(6):
                values = [quality[(camera, eps, m)] for m, _ in modes if (camera, eps, m) in quality]
                v = quality.get((camera, eps, mode))
                value = "—" if v is None else f"{v:.5f}"
                if v is not None and len(values) == len(modes) and v == min(values):
                    value = f"<u>{value}</u>"
                cells.append(f"<td>{value}</td>")
            qrows.append('<tr' + (' class="end"' if i == 2 else '') + '>' + "".join(cells) + "</tr>")

    columns = [("tess", .5, "Tessellation"), ("indirect", .5, "Indirect"),
               ("mesh", .5, "Mesh Shader"), ("indirect", 0., "Indirect"),
               ("mesh", 0., "Mesh Shader")]
    prows = []
    for eps in epsilons:
        times, counts = [], []
        for mode, lam, _ in columns:
            times.append("<td>" + fmt(metric(mode, eps, lam, "median_gpu_ms"), "time") + "</td>")
            count = fmt(metric(mode, eps, lam, "median_triangles"), "count")
            wedge = metric(mode, eps, lam, "median_wedge_fraction")
            if wedge is not None:
                count += f" ({100*wedge:.1f}%)"
            counts.append(f"<td>{count}</td>")
        prows.append(f'<tr><td rowspan="2">ε = {eps:g}</td><td class="label">GPU time</td>' + "".join(times) + "</tr>")
        prows.append('<tr class="end"><td class="label">Triangles (% wedges)</td>' + "".join(counts) + "</tr>")

    refs = ", ".join(sorted({r.get("reference", "unknown") for r in q}))
    doc = """<!doctype html><html lang="zh"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vulkan subdivision experiments</title><style>
body{font-family:Georgia,"Times New Roman",serif;color:#171717;background:#faf9f5;margin:35px auto;max-width:1500px;padding:0 24px}
h1{text-align:center;font-size:27px;font-weight:normal}h2{font-size:22px;font-weight:normal;margin-top:34px}
.scroll{overflow-x:auto}table{width:100%;border-collapse:collapse;text-align:center;font-variant-numeric:tabular-nums;border-top:2px solid;border-bottom:2px solid;font-size:clamp(13px,1.5vw,23px)}
td,th{padding:9px 7px;white-space:nowrap}th{font-weight:normal}thead,.end{border-bottom:1px solid #555}.label{text-align:left}
img{width:100%;max-width:220px;aspect-ratio:16/9;object-fit:cover}small{display:block;font-size:12px;color:#666}
p{font-size:16px;line-height:1.5}u{text-underline-offset:3px}
@media print{body{margin:0;background:white}table{font-size:12px}}
</style><h1>GPU View-Adaptive Crack-Free Subdivision of Bézier Surfaces</h1>"""
    doc += "<p>设备 " + html.escape(a.device) + "</p>"
    doc += '<h2>Table 1 · Quality evaluation</h2><div class="scroll"><table><thead><tr><th colspan="2">ε / Method</th>'
    doc += "".join("<th>" + thumbnail(c) + "</th>" for c in range(6))
    doc += "</tr></thead><tbody>" + "".join(qrows) + "</tbody></table></div>"
    doc += "<p>Mean LDR-FLIP，λ = 0.5。三种方法数据齐全时，下划线标记最小值。参考类型 "
    doc += html.escape(refs) + "。</p>"
    doc += '<h2>Table 2 · Benchmark results</h2><div class="scroll"><table><thead><tr><th colspan="2"></th><th colspan="3">λ = 0.5</th><th colspan="2">λ = 0</th></tr><tr><th>ε</th><th>Metric</th>'
    doc += "".join("<th>" + label + "</th>" for _, _, label in columns)
    doc += "</tr></thead><tbody>" + "".join(prows) + "</tbody></table></div>"
    doc += "<p>GPU 时间来自 Vulkan 时间戳。多个重复实验取各次中位数的中位数。破折号表示缺少数据。Mesh Shader 为 Vulkan 间接绘制路径，未测量原生 D3D12 Work Graphs。</p></html>"
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(doc, encoding="utf-8")
    print(out.resolve())


if __name__ == "__main__":
    main()
