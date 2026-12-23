import numpy as np
import argparse

def rot(c, o):
    q = c // 4
    return 4 * q + ((c+o) % 4)
    
if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Process OBJ file")
    parser.add_argument("input_rebibem_path", help="Path to the input OBJ file")
    parser.add_argument("output_file_path", nargs="?", default="output.obj", help="Optional output file path (default: output.obj)")
    parser.add_argument("--indexed", action="store_true", help="Optional flag to enable indexed output (default: False)")
    
    args = parser.parse_args()
    
    vertices = []
    with open(args.input_rebibem_path) as f:
        num_surfaces = int(next(f))
        vertices = [tuple(map(float, line.split())) for line in f if line.strip()]

    F = len(vertices) // 16
    with open(args.output_file_path, "w") as file:
        file.write(f"# numPatches {F}\n")
        for v in vertices:
            file.write(f"v {v[0]} {v[1]} {v[2]}\n")
