
# GPU View-Adaptive Crack-Free Subdivision of Bézier Surfaces 

Paper Authors: Seyedmasih Tabaei, Bastian Kuth, Max Oberberger, Quirin Meyer

![Teaser Image](./assets/figures/teaser.png)

> **Note**  
> The provided source code is **research code** intended to ensure reproducibility and to support the results and claims of the submission to *Eurographics Symposium on Rendering 2026*.
> Further engineering and optimization are encouraged before using this code in a production environment.

> **Important**  
> This project is licensed under the **MIT License**.

This repository provides source code, a kitchen test scene, benchmarking tools, and supplementary material for the paper.

## Work Graphs Compatibility Note

This application compiled from this source code supports three rendering modes:

- **Tessellation**
- **Execute Indirect**
- **Work Graphs**

The **Tessellation** and **Execute Indirect** modes are expected to run on a broad range of modern GPUs.

The **Work Graphs** mode requires hardware support for **Mesh Nodes**.  
Our Work Graphs implementation was tested on an **AMD Radeon RX 7900 XTX**.

If your GPU does not support Work Graphs with Mesh Nodes, the application will still start and remain fully functional; however, the **Work Graphs mode will be disabled** automatically.

Importantly, all **algorithmic contributions** described in the paper are available in both the **Execute Indirect** and **Work Graphs** modes.  
The application is intentionally designed such that **Work Graphs and Execute Indirect share large parts of the shader codebase**.

As a result, the **visual output** of the Work Graphs and Execute Indirect modes is nearly identical.  
Minor differences can occur due to variations in shader compilation, but see paper for details.

As a fallback, pass `--warp` as a command line argument to enable software rasterization, but beware: it is slow because it is not using the GPU.

## Repository Structure

```text
work-graphs-bezier-subdiv
├── assets
│   └── figures        # Images used in the documentation
├── imported           # Third-party source code
├── include            # Header files
├── shader             # HLSL shader code
└── src                # C++ source code
```

## Build

### Requirements

The following tools and components are required to build the project:

1. **CMake**  
   Tested with version **3.30.4** and **4.3.1**

2. **Visual Studio**  
   The following versions were tested successfully:
   - Visual Studio Community **2022** (v17.14.29)
   - Visual Studio **Insiders 2026**, aka Visual Studio 18, (build 11626.173)

3. **Windows 11**  
   Developer Mode must be enabled.

4. **Windows SDK**  
   A recent **Windows SDK 11** installation is required.

### Build Instructions

Using CMake, generate the Visual Studio solution in a `build` directory located next to this `README.md` file:

```bash
mkdir build
cmake -S . -B build
```
This will create a Visual Studio solution compatible with both Visual Studio 2022 and 2026.

After successfully generating the solution, open the Visual Studio solution file: `build/WorkGraphsBezierSubdiv.sln` (Visual Studio 2022) or `build/WorkGraphsBezierSubdiv.slnx` (Visual Studio 2026) and build it.


## Execution

Once the solution is built, ensure that **WorkGraphsBezierSubdiv** is selected as the **startup project**.

Select the desired build configuration (e.g., `Debug` or `Release`) and start the application using the corresponding run button in Visual Studio.

The scene file (`scene.obj`) is passed automatically as a command-line argument via CMake and does not need to be specified manually.

### Output

After starting the application, two windows will appear:

1. **Main Window**  
   Displays the interactive rendering output.

2. **Console Window**  
   Shows informational messages, warnings, and error output.

If you get any runtime errors, pass  `--warp` as additional command line argument to revert to slow software rasterization.

### Input

During rendering, the following interactive inputs are available.

#### Keyboard Controls

| Key | Action | Notes |
|---|---|---|
| ESC | Exit application | |
| 1 | Switch to tessellation mode | If supported |
| 2 | Switch to Execute Indirect mode | If supported |
| 3 | Switch to Work Graphs mode | If supported |
| 4 | All modes | Renders all modes in a single frame (for performance measurements) |
| Z | Toggle wireframe | Cycles through none, triangle, and quad wireframe modes |
| C | Toggle cage | Work Graphs mode only |
| Numpad 1 | Switch to camera 0 | |
| Numpad 2 | Switch to camera 1 | |
| Numpad 3 | Switch to camera 2 | |
| Numpad 4 | Switch to camera 3 | |
| Numpad 5 | Switch to camera 4 | |
| Numpad 6 | Switch to camera 5 | |
| Numpad 7 | Switch to camera 6 | |
| Numpad 8 | Switch to camera 7 | |
| F5 | Start screenshot mode | |
| F6 | Stop screenshot mode | |
| B | Toggle borders | |
| T | Toggle textured rendering | |
| V | Toggle VSync | |
| L | Log camera parameters | |

#### Camera Controls

The camera can be controlled interactively as follows:

- **Movement**: `W`, `A`, `S`, `D`
- **Look around**: Left mouse button + mouse movement
- **Movement speed**: Mouse wheel
- **Move up**: Left Shift
- **Move down**: Space
- **Free movement**: Left Shift + middle mouse button + mouse movement
``
### Shader Parameters

The demo supports **shader hot reloading**.

This means that all HLSL shader files can be edited while the application is running. 
When an HLSL file is saved, the shader is automatically recompiled at runtime.

The result is applied immediately and will either:

- produce a compilation error reported in the console and main window, or
- update the rendering output if the shader is compiled successfully.

In case of an error, the most recently successfully compiled shader will be used.

#### common.hlsl

At the top of `common.hlsl`, the following configuration parameters and compile-time defines are exposed:

```hlsl
static const float uv_weight = LAMBDA;
static const float pixelThreshold = EPSILON;

//#define SLITHER_TRIANGLES 1
//#define WATERTIGHT 1
//#define PATCH_FRUSTUM_CULLING 1
//#undef BACK_QUAD_CULLING
//#define BACK_QUAD_CULLING 0
//#define DYNAMIC_GRID 1
//#define PROFILING 1
//#define FORCE_RECURSE 1 // DANGER
```

You can edit and sav while the application is running.

They have the following meaning:

| Keyboard Combination | Allowed values | Notes |
|---|---|---|
| `SLITHER_TRIANGLES` | `0` or `1` | Turns off (`0`) or on (`1`) rendering of wedge-triangles as described in Sec. 3.4 "Crack-free Quad node Rendering with Wedges".|
`WATERTIGHT`| `0` or `1` | Turns off (`0`) or on (`1`) water-tight evaluation as described in Sec. 3.3 "Subdivision Through Reconstruction". |
`PATCH_FRUSTUM_CULLING`| `0` or `1` | Turns off (`0`) or on (`1`) view frustum culling for patches. |
`BACK_QUAD_CULLING`| `0` or `1` | Turns off (`0`) or on (`1`) culling quads that are back-faced from the camera |
`DYNAMIC_GRID`| `0` or `1` | Uses a static (`0`) or dynamic (`1`) dispatch grid.  |
`PROFILING`| `0` or `1` | Writes out a profiling information using atomic adds. |
`FORCE_RECURSE`| `0` or `1` | Tessellate or subdivide the living hell out of the patches. Can be slow or crash! |
`EPSILON`| $> 0$ | Maximum allowed error in pixels. See Sec. "4.1 Comparison" |
`LAMBDA`| $[0; 1]$ | Trades between pure geometric error ($\lambda=0$) and parametric distances ($\lambda=1$), see Sec. 3.2 "Subdivision Criterion"|

### Command-Line Arguments

```
Usage: Usage: WorkGraphsBezierSubdiv.exe <scene path> [--warp] [--benchmark <path>] [--DEFINE <int>] ...
``` 

### Command-Line Arguments

**Mandatory parameter**

- `<path>`  
  Path to the scene file.

#### Scene File Format

The scene file is defined as follows:

- **17 lines per patch**
- Each line starts with `v` followed by three floating-point values
  - Lines **1–16**: Bézier patch control points
  - Line **17**: Patch color
- All other lines are ignored

#### Optional parameters
- `--warp`  
  Forces software rasterization (SLOW!)

- `--benchmark <path>`  
  Generates benchmark data and stores the resulting files in the specified directory `<path>`.

- `--DEFINE <int>`  
  Sets a shader compile-time `DEFINE` to the given value.  
  For example: ` --WATERTIGHT 1` enables watertight evaluation.
For a complete list of available defines, see #shader-parameters.