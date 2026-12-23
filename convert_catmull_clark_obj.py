import numpy as np
import argparse

def rot(c, o):
    q = c // 4
    return 4 * q + ((c+o) % 4)
    
if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Process OBJ file")
    parser.add_argument("input_obj_path", help="Path to the input OBJ file")
    parser.add_argument("output_file_path", nargs="?", default="scene.obj", help="Optional output file path (default: scene.obj)")
    parser.add_argument("--indexed", action="store_true", help="Optional flag to enable indexed output (default: False)")
    
    args = parser.parse_args()
    
    vertices = []
    faces = []

    face_colors = []
    current_face_color = (1,1,1)
    with open(args.input_obj_path, "r") as file:
        for line in file:
            if line.startswith("o "):
                try:
                    hexstr = line[2:].strip()
                    r = int(hexstr[0:2], 16) / 255.0
                    g = int(hexstr[2:4], 16) / 255.0
                    b = int(hexstr[4:6], 16) / 255.0
                    current_face_color = (r, g, b)
                except Exception:
                    pass

            if line.startswith("v "):
                vertices.append([float(t) for t in line.split(" ")[1:]])
        
            if line.startswith("f "):
                faces.append([int(t.split("/")[0])-1 for t in line.split(" ")[1:]])
                face_colors.append(current_face_color)

                
    vertices = np.array(vertices)
    faces = np.array(faces, dtype=np.int32)
    
    print(vertices.shape)
    print(faces.shape)
    
    edge2corner = dict()
    edge2edgeIdx = dict()
    corners = faces.flatten()
    
    for i, c in enumerate(corners):    
        cnext = corners[rot(i, 1)]
        flip = cnext < c
        key = (int(cnext), int(c)) if flip else (int(c), int(cnext))
        if key not in edge2corner:
            edge2corner[key] = (None, None)
            edge2edgeIdx[key] = len(edge2edgeIdx)

        a, b = edge2corner[key]
        if flip:
            b = i
        else:
            a = i
        edge2corner[key] = (a,b)

    print(len(edge2corner))

    twins = -np.ones_like(corners)
    for a,b in edge2corner.values():
        assert(twins[a] in (b, -1))
        twins[a] = b
        assert(twins[b] in (a, -1))
        twins[b] = a

    for i, e in enumerate(twins):
        assert(twins[e] == -1 or twins[e] == i)

    vertex2corners = [[] for _ in enumerate(vertices)]

    for fi, f in enumerate(faces):
        vertex2corners[f[0]].append(4*fi + 0)
        vertex2corners[f[1]].append(4*fi + 1)
        vertex2corners[f[2]].append(4*fi + 2)
        vertex2corners[f[3]].append(4*fi + 3)

    V = len(vertices)
    E = len(edge2edgeIdx)
    F = len(faces)

    bezier_vertices = np.zeros((V + 2 * E + 4 * F, 3))
    bezier_indices = -np.ones((F, 16), dtype=int)

    for vidx, v in enumerate(bezier_vertices[:V]):
        n = len(vertex2corners[vidx])
        e = np.zeros(3)
        f = np.zeros(3)

        for c in vertex2corners[vidx]:
            e += vertices[corners[rot(c, 1)]]
            f += vertices[corners[rot(c, 2)]]

            cnext = rot(c, 1)
            flip = corners[cnext] < corners[c]
            edge = (corners[cnext], corners[c]) if flip else (corners[c], corners[cnext])
            edgeIdx = edge2edgeIdx[edge]

            bezier_vertices[V + 2 * edgeIdx + flip] += 2 * n * vertices[corners[rot(c, 0)]]
            bezier_vertices[V + 2 * edgeIdx + flip] += 4 * 1 * vertices[corners[rot(c, 1)]]
            bezier_vertices[V + 2 * edgeIdx + flip] += 1 * 1 * vertices[corners[rot(c, 2)]]
            bezier_vertices[V + 2 * edgeIdx + flip] += 2 * 1 * vertices[corners[rot(c, 3)]]
            bezier_vertices[V + 2 * edgeIdx + flip] += 2 * 1 * vertices[corners[rot(twins[c], 2)]]
            bezier_vertices[V + 2 * edgeIdx + flip] += 1 * 1 * vertices[corners[rot(twins[c], 3)]]
            bezier_vertices[V + 2 * edgeIdx + flip] /= 2 * n + 10

            bezier_vertices[V + 2 * E + c] += n * vertices[corners[rot(c, 0)]]
            bezier_vertices[V + 2 * E + c] += 2 * vertices[corners[rot(c, 1)]]
            bezier_vertices[V + 2 * E + c] += 1 * vertices[corners[rot(c, 2)]]
            bezier_vertices[V + 2 * E + c] += 2 * vertices[corners[rot(c, 3)]]
            bezier_vertices[V + 2 * E + c] /= n + 5
        
        bezier_vertices[vidx] = (n*n * vertices[vidx] + 4 * e + f) / (n*(n+5))


    for fidx, f in enumerate(faces):
        bezier_indices[fidx][0] = f[0]
        bezier_indices[fidx][3] = f[1]
        bezier_indices[fidx][15] = f[2]
        bezier_indices[fidx][12] = f[3]

        if f[0] < f[1]:
            edgeIdx = edge2edgeIdx[(f[0], f[1])]
            bezier_indices[fidx][1] = V + 2 * edgeIdx + 0
            bezier_indices[fidx][2] = V + 2 * edgeIdx + 1
        else:
            edgeIdx = edge2edgeIdx[(f[1], f[0])]
            bezier_indices[fidx][1] = V + 2 * edgeIdx + 1
            bezier_indices[fidx][2] = V + 2 * edgeIdx + 0

        if f[1] < f[2]:
            edgeIdx = edge2edgeIdx[(f[1], f[2])]
            bezier_indices[fidx][7]  = V + 2 * edgeIdx + 0
            bezier_indices[fidx][11] = V + 2 * edgeIdx + 1
        else:
            edgeIdx = edge2edgeIdx[(f[2], f[1])]
            bezier_indices[fidx][7]  = V + 2 * edgeIdx + 1
            bezier_indices[fidx][11] = V + 2 * edgeIdx + 0

        if f[2] < f[3]:
            edgeIdx = edge2edgeIdx[(f[2], f[3])]
            bezier_indices[fidx][14] = V + 2 * edgeIdx + 0
            bezier_indices[fidx][13] = V + 2 * edgeIdx + 1
        else:
            edgeIdx = edge2edgeIdx[(f[3], f[2])]
            bezier_indices[fidx][14] = V + 2 * edgeIdx + 1
            bezier_indices[fidx][13] = V + 2 * edgeIdx + 0

        if f[3] < f[0]:
            edgeIdx = edge2edgeIdx[(f[3], f[0])]
            bezier_indices[fidx][8] = V + 2 * edgeIdx + 0
            bezier_indices[fidx][4] = V + 2 * edgeIdx + 1
        else:
            edgeIdx = edge2edgeIdx[(f[0], f[3])]
            bezier_indices[fidx][8] = V + 2 * edgeIdx + 1
            bezier_indices[fidx][4] = V + 2 * edgeIdx + 0

        bezier_indices[fidx][5]  = V + 2 * E + 4 * fidx + 0
        bezier_indices[fidx][6]  = V + 2 * E + 4 * fidx + 1
        bezier_indices[fidx][9]  = V + 2 * E + 4 * fidx + 3
        bezier_indices[fidx][10] = V + 2 * E + 4 * fidx + 2

    with open(args.output_file_path, "w") as file:
        if args.indexed:
            for v in bezier_vertices:
                file.write(f"v {v[0]} {v[1]} {v[2]}\n")
        
            for fidx, patch in enumerate(bezier_indices):
                file.write("f")
                for p in patch:
                    file.write(f" {1 + p}")
                file.write("\n")
        else:
            file.write(f"# numPatches {F + 32 + 3}\n")

            vs = [0,1/3,2/3,1]
            for yi, y in enumerate(vs):
                for xi, x in enumerate(vs[::-1]):
                    file.write(f"v {x * 0.2} {0.1 if (xi, yi) in [(1,1), (2,1), (1,2),(2,2)] else 0} {y * 0.2 + 20}\n")
            file.write(f"v 0.75 0.25 0.25\n")
            
            vs = [0,1/3,2/3,1]
            for yi, y in enumerate(vs):
                for xi, x in enumerate(vs[::-1]):
                    file.write(f"v {x * 0.2 + 0.25} {0} {y * 0.2 + 20}\n")
            file.write(f"v 0.25 0.75 0.25\n")

            vs = [0,0.1,0.9,1]
            for yi, y in enumerate(vs):
                for xi, x in enumerate(vs[::-1]):
                    file.write(f"v {x * 0.2 + 0.5} {0} {y * 0.2 + 20}\n")
            file.write(f"v 0.25 0.25 0.75\n")

            for pidx, patch in enumerate(bezier_indices):
                for vidx in patch:
                    file.write(f"v {bezier_vertices[vidx, 0]} {bezier_vertices[vidx, 1]} {bezier_vertices[vidx, 2]}\n")
                file.write(f"v {face_colors[pidx][0]} {face_colors[pidx][1]} {face_colors[pidx][2]}\n")

            with open("teapot.obj", "r") as tpf:
                cnt = 0
                for line in tpf:
                    if line.startswith("v "):
                        vert = [float(t) for t in line.split(" ")[1:]]
                        vert = [vert[0], vert[2], -vert[1]]
                        vert[0] = vert[0] * .075 - 0.158124
                        vert[1] = vert[1] * .075 + 0.95
                        vert[2] = vert[2] * .075 + 1.25
                        file.write(f"v {vert[0]} {vert[1]} {vert[2]}\n")
                        cnt += 1

                    if cnt == 16:
                        cnt = 0
                        file.write(f"v {1} {1} {1}\n")
                    #vertices.append([float(t) for t in line.split(" ")[1:]])

            


            

