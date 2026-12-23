# Vulkan Mesh Shader 实验指南

## 范围

新增 `--mode mesh` 使用原有 Compute 分类与裂缝修补数据，随后通过
`VK_EXT_mesh_shader` 和 `vkCmdDrawMeshTasksIndirectEXT` 直接生成三角形。
原有 `indirect` 和 `tess` 模式保留。此路径没有实现 D3D12 Work Graphs、
VK_AMDX_shader_enqueue 或 task shader 调度。Mesh Shader 由间接绘制命令启动。

要求 Vulkan 1.2、支持 VK_EXT_mesh_shader 且 meshShader=true 的设备、
较新的 Vulkan 头文件和支持 GL_EXT_mesh_shader 的 glslangValidator。
构建仍使用 GLFW；离屏运行无需显示服务。运行时会检查设备能力。

## 构建

在已有项目根目录执行。沿用此前本地解包的依赖。

```bash
export VKROOT="$HOME/vk-local/root"
export PATH="$VKROOT/usr/bin:$PATH"
export LD_LIBRARY_PATH="$VKROOT/usr/lib/x86_64-linux-gnu:$VKROOT/usr/lib/llvm-20/lib:${LD_LIBRARY_PATH:-}"
export VK_DRIVER_FILES="$VKROOT/usr/share/vulkan/icd.d/radeon_icd.json"

cmake -S linux -B build-mesh \
  -DCMAKE_BUILD_TYPE=Release -DBEZIER_IMGUI=OFF \
  -DVulkan_INCLUDE_DIR="$VKROOT/usr/include" \
  -DVulkan_LIBRARY="$VKROOT/usr/lib/x86_64-linux-gnu/libvulkan.so"
cmake --build build-mesh -j4
```

## 检查与测量

```bash
mkdir -p results
python3 linux/mesh_check.py scene.obj
cat results/mesh-check/comparison.json

python3 linux/experiments.py benchmark scene.obj \
  --exe ./build-mesh/bezier_view --include-mesh \
  --frames 3 --warmup 1 --width 640 --height 480 --out results/mesh-smoke
cat results/mesh-smoke/benchmark.csv

python3 linux/experiments.py benchmark scene.obj \
  --exe ./build-mesh/bezier_view --include-mesh \
  --frames 2000 --warmup 20 --out results/mesh-perf
cat results/mesh-perf/benchmark.csv
```

可选质量实验需要此前使用的 Pillow 与 flip_evaluator。

```bash
python3 linux/experiments.py quality scene.obj \
  --exe ./build-mesh/bezier_view --include-mesh --out results/mesh-quality
cat results/mesh-quality/quality.csv
```

## 结果解释

设备启动时应显示 Mesh shader: supported。未支持时 mesh 模式会报错。
mesh_check 对相同视角的两张图计算 8 位 RGB 差异，数值越小越接近。
图像差异需要结合图像检查，不能单凭该指标证明无裂缝。
实验 CSV 中的 GPU 时间为现有时间戳区间的中位数。mesh 模式的曲面求值
发生在图形阶段，indirect 模式发生在 Compute 阶段，因此优先比较
median_gpu_ms。该值为两个区间耗时之和，不包含 CPU、读回与文件写入。
三角形数量统计为有效三角形的逻辑计数，mesh 路径还输出退化三角形占位。
如果出现 overflow，结果无效，应检查容量限制。
质量实验默认参考图是高细分 tessellation 代理图，不能视作论文原始真值。
没有在目标 GPU 实测前，无法给出性能提升或论文复现结论。
