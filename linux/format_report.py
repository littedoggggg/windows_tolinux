import argparse
import base64
import csv
import html
from pathlib import Path

p=argparse.ArgumentParser()
p.add_argument("--quality",default="results/quality/quality.csv")
p.add_argument("--perf",default="results/perf/benchmark.csv")
p.add_argument("--out",default="results/report.html")
args=p.parse_args()
def read(path):
    with open(path,newline="",encoding="utf-8") as f: return list(csv.DictReader(f))
q=read(args.quality)
b=read(args.perf)
qmap={(int(r["camera"]),float(r["epsilon"]),r["mode"]):float(r["mean_flip"]) for r in q}
# If multiple repeats exist, use the median of the reported per-run medians.
import statistics
def perf(mode,eps,lam,field):
    values=[float(r[field]) for r in b if r["mode"]==mode and float(r["epsilon"])==eps
            and float(r["lambda_value"])==lam and r.get(field,"") not in ("","None")]
    return statistics.median(values) if values else None
def thumb(camera):
    f=Path(args.quality).parent / f"reference_c{camera}.png"
    if f.exists():
        data=base64.b64encode(f.read_bytes()).decode()
        return f'<img alt="Camera {camera}" src="data:image/png;base64,{data}"><small>View {camera+1}</small>'
    return f'<span class="placeholder">View {camera+1}</span>'
qrows=[]
for eps in (.5,1.,2.):
    for index,mode in enumerate(("tess","indirect")):
        cells=[f'<td class="eps" rowspan="2">{eps:g}</td>'] if index==0 else []
        cells.append('<td class="label">'+("Tessellation" if mode=="tess" else "Subdivision")+'</td>')
        for c in range(6):
            v=qmap.get((c,eps,mode))
            other=qmap.get((c,eps,"indirect" if mode=="tess" else "tess"))
            val="—" if v is None else f"{v:.5f}"
            if v is not None and other is not None and v<=other: val=f"<u>{val}</u>"
            cells.append(f"<td>{val}</td>")
        qrows.append('<tr'+(' class="end"' if index else '')+'>'+"".join(cells)+"</tr>")
prows=[]
for eps in (.5,1.,2.):
    timecells=[]; tricells=[]
    for mode,lam in (("tess",.5),("indirect",.5),("indirect",0.)):
        t=perf(mode,eps,lam,"median_gpu_ms")
        n=perf(mode,eps,lam,"median_triangles")
        w=perf(mode,eps,lam,"median_wedge_fraction")
        timecells.append(f"<td>{t:.3f} ms</td>" if t is not None else "<td>—</td>")
        count=f"{n:,.0f}" if n is not None else "—"
        if w is not None: count+=f" ({100*w:.1f}%)"
        tricells.append(f"<td>{count}</td>")
    # Native Work Graphs were not measured.
    timecells.insert(2,"<td class='missing'>—</td>")
    tricells.insert(2,"<td class='missing'>—</td>")
    timecells.append("<td class='missing'>—</td>")
    tricells.append("<td class='missing'>—</td>")
    prows.append(f'<tr><td rowspan="2" class="eps">ε = {eps:g}</td><td class="label">Render time</td>'+"".join(timecells)+"</tr>")
    prows.append('<tr class="end"><td class="label">Triangles (% wedges)</td>'+"".join(tricells)+"</tr>")
doc='''<!doctype html><html lang="en"><meta charset="utf-8">
<title>Vulkan subdivision experiments</title>
<style>
body{font-family:Georgia,"Times New Roman",serif;color:#171717;background:#faf9f5;margin:35px auto;max-width:1450px;padding:0 24px}
h1{text-align:center;font-weight:normal;font-size:27px}h2{font-size:21px;font-weight:normal;margin-top:34px}
table{width:100%;border-collapse:collapse;text-align:center;font-size:clamp(13px,1.65vw,24px);font-variant-numeric:tabular-nums;border-top:2px solid;border-bottom:2px solid}
td,th{padding:9px 7px;white-space:nowrap}th{font-weight:normal}.label{text-align:left}.eps{border-right:0}
.end{border-bottom:1px solid #555}thead{border-bottom:1px solid #333}
img{width:100%;max-width:240px;aspect-ratio:16/9;object-fit:cover}small{display:block;font-size:12px;color:#666}
.placeholder{font-size:16px;color:#666}.missing{color:#888}p{font-size:16px;line-height:1.5}u{text-underline-offset:3px}
@media print{body{margin:0;background:white}table{font-size:13px}}
</style><h1>GPU View-Adaptive Crack-Free Subdivision of Bézier Surfaces</h1>
<h2>Table 1 · Quality evaluation</h2><table><thead><tr><th colspan="2">ε / Method</th>'''
doc+="".join("<th>"+thumb(c)+"</th>" for c in range(6))+"</tr></thead><tbody>"+"".join(qrows)
doc+='''</tbody></table><p>Mean LDR-FLIP error at λ = 0.5. Underlining marks the lower error for each view.
Reference images use maximum tessellation unless external references were supplied.</p>
<h2>Table 2 · Benchmark results</h2><table><thead>
<tr><th colspan="2"></th><th colspan="3">λ = 0.5</th><th colspan="2">λ = 0</th></tr>
<tr><th>ε</th><th>Metric</th><th>Tessellation</th><th>Indirect</th><th>Work Graphs</th><th>Indirect</th><th>Work Graphs</th></tr>
</thead><tbody>'''+"".join(prows)+'''</tbody></table>
<p>GPU timestamp medians for the Vulkan implementation. Dashes indicate unavailable measurements.
Work Graphs was not measured. Triangle and wedge counts are medians across frames.
These results are not native D3D12 benchmark results.</p></html>'''
out=Path(args.out);out.parent.mkdir(parents=True,exist_ok=True);out.write_text(doc,encoding="utf-8")
print(out)
