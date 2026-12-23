# Linux Vulkan 使用指南

Ubuntu/Debian 桌面环境需要支持 Vulkan 的 AMD 驱动。

```bash
sudo apt update
sudo apt install build-essential cmake git libvulkan-dev vulkan-tools glslang-tools libglfw3-dev
vulkaninfo --summary
cmake -S linux -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux -j
./build-linux/bezier_view teapot.obj
./build-linux/bezier_view scene.obj
```

默认构建会从 GitHub 获取 Dear ImGui v1.89.9。离线构建可提供该版本源码目录

```bash
cmake -S linux -B build-linux -DBEZIER_IMGUI_DIR=/path/to/imgui
```

如不需要参数面板，使用 `-DBEZIER_IMGUI=OFF`。

## 操作

左键拖动旋转，滚轮缩放。2 切换硬件细分和间接绘制模式。
1 切换三角形线框，B 切换曲面边界，T 切换棋盘纹理，0 清除显示选项。
= 和 - 调整像素误差。F5 保存 PPM 截图，Esc 退出。
参数面板提供误差、混合权重和显示选项。

## 测试

```bash
./build-linux/bezier_view scene.obj --mode indirect --frames 120 --epsilon 1
./build-linux/bezier_view scene.obj --mode tess --frames 120 --epsilon 1
python3 linux/benchmark.py scene.obj --frames 120
```

可用 `--lambda 0.5` 调整平坦度混合权重，`--camera 0` 到 `--camera 5`
选择固定轨道视角。测试脚本输出 benchmark-linux.json。
GPU 时间戳支持时输出计算和图形耗时。当前实现逐帧等待 GPU，
结果包含该实现的调度开销。硬件细分模式的叶块统计为零。

## 离线导出

```bash
./build-linux/bezier_vk teapot.obj result.obj 0.01 5 1000000
```

离线程序使用独立的均匀分级原型，参数依次为输入、输出、阈值、
最大深度和单元容量。它未使用查看器的楔形补面算法。

## 实现说明

查看器提供 Vulkan Compute 递归遍历、边缘和中心平坦度判断、视锥及背面
剔除、深度差楔形补面、间接计算和绘制、解析法线与曲面颜色。
硬件细分使用 Vulkan Tessellation Control/Evaluation Shader。
共享边使用规范方向采样。容量达到上限时提高误差阈值。
Work Graphs 由 Compute 调度替代。

尚未在 Linux R9700 上编译和实测。需对照原版检查浮点一致性、
裂缝、细分数量和画面。基准输出采用 JSON，原版论文的 LaTeX 表格、
FLIP 图像比较和完整相机轨迹尚未复现。
