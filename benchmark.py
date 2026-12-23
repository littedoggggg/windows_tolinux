import flip_evaluator
import subprocess
from pathlib import Path
from datetime import datetime
import cv2
import numpy as np
import json

exe = r".\build\bin\Release\WorkGraphsBezierSubdiv.exe"

def flip(a, b):
    terr_error_map, tess_error, _ = flip_evaluator.evaluate(to_flip(a), to_flip(b), "LDR")
    return to_cv(terr_error_map), tess_error

def to_flip(img_cv):
    img = cv2.cvtColor(img_cv, cv2.COLOR_BGR2RGB)
    img = img.astype(np.float32) / 255.0
    img = np.transpose(img, (1, 0, 2))
    return img

def to_cv(img_flip):
    img = np.transpose(img_flip, (1, 0, 2))
    img = (img * 255.0).astype(np.uint8) 
    img = cv2.cvtColor(img, cv2.COLOR_RGB2BGR)
    return img
    
def clear_files(directory):
    for p in Path(directory).iterdir():
        if p.is_file():
            p.unlink()

def newest_timestamp(end, directory="benchmark"):
    directory = Path(directory)
    candidates = []

    for p in directory.iterdir():
        if not p.is_file() or not p.name.endswith(end):
            continue

        try:
            dt = datetime.strptime(p.name, "%Y-%m-%d_%H-%M-%S" + end)
            candidates.append((dt, p))
        except ValueError:
            continue

    if not candidates:
        return None

    return max(candidates, key=lambda x: x[0])[1]

def bytes_to_latex_si(value):
    prefixes = [
        (1024**8, r"\yobi"),
        (1024**7, r"\zebi"),
        (1024**6, r"\exbi"),
        (1024**5, r"\pebi"),
        (1024**4, r"\tebi"),
        (1024**3, r"\gibi"),
        (1024**2, r"\mebi"),
        (1024**1, r"\kibi"),
    ]

    for factor, prefix in prefixes:
        if value >= factor:
            number = value / factor
            return rf"\SI{{{number:.2f}}}{{{prefix}\byte}}"

    return rf"\SI{{{value}}}{{\byte}}" 

with open(r"\\wsl.localhost\Ubuntu-22.04\home\vm\BezierSubdivPaper\tabs\flip_data.tex", "w", encoding="utf-8") as eps_file, \
     open(r"\\wsl.localhost\Ubuntu-22.04\home\vm\BezierSubdivPaper\tabs\perf_data.tex", "w", encoding="utf-8") as perf_file: 
    for eps_idx, epsilon in enumerate([0.5,1.0,2.0]):
        epsilon_chr = chr(ord("A")+eps_idx)

        clear_files("benchmark")
        subprocess.run([exe, r".\scene.obj", "--benchmark", "benchmark", "--EPSILON", str(epsilon)]) # , "--BACK_QUAD_CULLING", "0"
        
        json_path = newest_timestamp(".json")
        print("loading for 0.5", json_path)
        with open(json_path, "r", encoding="utf-8") as f:
            data = json.load(f)

            if eps_idx == 0:
                perf_file.write(fr"\newcommand{{\Adapter}}{{{data["adapter"]}}}"+"\n")

            for ac, tag in [("Ts", "Tessellation"), ("Ei", "ExecuteIndirect"), ("Wg", "WorkGraphs")]:
                elem = data[tag]
                summary = elem["Summary"]

                if eps_idx == 0:
                    value_string = bytes_to_latex_si(elem["Backing Memory"])
                    perf_file.write(fr"\newcommand{{\{ac}Memory}}{{{value_string}}}"+"\n")

                value_string = fr"\num{{{int(summary["pnumVertices"]["median"])}}}"
                perf_file.write(fr"\newcommand{{\{ac}Eps{epsilon_chr}VerticesMedian}}{{{value_string}}}"+"\n")

                value_string = fr"\num{{{int(summary["pnumTriangles"]["median"])}}}"
                perf_file.write(fr"\newcommand{{\{ac}Eps{epsilon_chr}TrianglesMedian}}{{{value_string}}}"+"\n")

                print(value_string)

                value_string = fr"\SI{{{summary["pwedgeRatio"]["median"] * 100:.1f}}}{{\percent}}"
                perf_file.write(fr"\newcommand{{\{ac}Eps{epsilon_chr}WedgeRatioMedian}}{{{value_string}}}"+"\n")

                value_string = fr"\num{{{summary["pmaxDepth"]["max"]}}}"
                perf_file.write(fr"\newcommand{{\{ac}Eps{epsilon_chr}MaxDepthMax}}{{{value_string}}}"+"\n")

                value_string = rf"\SI{{{summary["tf2f"]["median"]:.3f}}}{{\milli\second}}"
                perf_file.write(fr"\newcommand{{\{ac}Eps{epsilon_chr}FtofMedian}}{{{value_string}}}"+"\n")

                value_string = rf"\SI{{{summary["tf2f"]["mean"]:.3f}}}{{\milli\second}}"
                perf_file.write(fr"\newcommand{{\{ac}Eps{epsilon_chr}FtofMean}}{{{value_string}}}"+"\n")


        clear_files("benchmark")
        subprocess.run([exe, r".\scene.obj", "--benchmark", "benchmark", "--EPSILON", str(epsilon), "--LAMBDA", "0"])
        json_path = newest_timestamp(".json")
        print("loading for shadow", json_path)
        with open(json_path, "r", encoding="utf-8") as f:
            data = json.load(f)
            for ac, tag in [("Ts", "Tessellation"), ("Ei", "ExecuteIndirect"), ("Wg", "WorkGraphs")]:
                elem = data[tag]
                summary = elem["Summary"]
            
                value_string = fr"\num{{{int(summary["pnumVertices"]["median"])}}}"
                perf_file.write(fr"\newcommand{{\Shadow{ac}Eps{epsilon_chr}VerticesMedian}}{{{value_string}}}"+"\n")

                value_string = fr"\num{{{int(summary["pnumTriangles"]["median"])}}}"
                perf_file.write(fr"\newcommand{{\Shadow{ac}Eps{epsilon_chr}TrianglesMedian}}{{{value_string}}}"+"\n")

                print(value_string)

                value_string = fr"\SI{{{summary["pwedgeRatio"]["median"] * 100:.1f}}}{{\percent}}"
                perf_file.write(fr"\newcommand{{\Shadow{ac}Eps{epsilon_chr}WedgeRatioMedian}}{{{value_string}}}"+"\n")

                value_string = fr"\num{{{summary["pmaxDepth"]["max"]}}}"
                perf_file.write(fr"\newcommand{{\Shadow{ac}Eps{epsilon_chr}MaxDepthMax}}{{{value_string}}}"+"\n")

                value_string = rf"\SI{{{summary["tf2f"]["median"]:.3f}}}{{\milli\second}}"
                perf_file.write(fr"\newcommand{{\Shadow{ac}Eps{epsilon_chr}FtofMedian}}{{{value_string}}}"+"\n")

                value_string = rf"\SI{{{summary["tf2f"]["mean"]:.3f}}}{{\milli\second}}"
                perf_file.write(fr"\newcommand{{\Shadow{ac}Eps{epsilon_chr}FtofMean}}{{{value_string}}}"+"\n")




        
        
        #exit(0)

#python3 flip.py 


#for i in range(6):
#    cam_chr = chr(ord("A")+i)
#    truth = cv2.imread(newest_timestamp(f"_{i}_Truth.ppm"))        
#    tess  = cv2.imread(newest_timestamp(f"_{i}_Tessellation.ppm"))
#    EI    = cv2.imread(newest_timestamp(f"_{i}_ExecuteIndirect.ppm"))
#    WG    = cv2.imread(newest_timestamp(f"_{i}_WorkGraphs.ppm"))
#    
#    tess_map, tess_err = flip(truth, tess)
#    EI_map,   EI_err = flip(truth, EI)
#    WG_map,   WG_err = flip(truth, WG)
#    
#    print(i,":")
#    print(f"{'Tessellation:':<16} {tess_err:>6}")
#    print(f"{'ExecuteIndirect:':<16} {EI_err:>6}")
#    print(f"{'Work Graphs:':<16} {WG_err:>6}")
#                
#    eps_file.write(fr"\newcommand{{\TSeps{epsilon_chr}cam{cam_chr}}}{{{tess_err:.5f}}}"+"\n")
#    eps_file.write(fr"\newcommand{{\EIeps{epsilon_chr}cam{cam_chr}}}{{{EI_err:.5f}}}"+"\n")
#    eps_file.write(fr"\newcommand{{\WGeps{epsilon_chr}cam{cam_chr}}}{{{WG_err:.5f}}}"+"\n")
