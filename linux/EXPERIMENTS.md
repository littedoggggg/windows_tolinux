# 离屏实验

在项目根目录运行。viewer.cpp 更新后需要重新编译。

逐帧数据

```bash
./build-headless/bezier_view scene.obj --headless frame.ppm --mode indirect --frames 2000 --orbit-frames 2000 --stats frames.csv
```

自动性能实验

```bash
python3 linux/experiments.py benchmark scene.obj --frames 2000 --warmup 20 --out results/perf
```

使用固定轨道，输出逐帧 CSV、汇总 CSV、JSON 和 LaTeX。统计时间为 GPU
时间戳中位数。间接模式三角形数为 2*叶块数+楔形数，排除退化三角形。
硬件细分的实际三角形数量尚未采集，相关列留空。

画质评估需要 Pillow 和 NVIDIA flip-evaluator。建议在用户虚拟环境安装。

```bash
python3 -m venv ~/flip-env
source ~/flip-env/bin/activate
pip install pillow flip-evaluator
python3 linux/experiments.py quality scene.obj --out results/quality
```

默认参考图由低阈值硬件细分产生，仅供近似比较。可用 `--references DIR`
指定六张外部 sRGB 参考图，文件名为 reference_c0.png 至 reference_c5.png。
参考图须与渲染的相机、尺寸、着色和颜色空间一致。

目前轨道及六个视角为自定义参数。论文原始轨迹、参考图及原生 Work Graphs
结果尚未复现。容量溢出的性能样本会被拒绝。

## 原版相机与统计更新

实验脚本使用从原项目移植的六个相机预设和 Perlin 噪声飞行轨迹，
并使用原版水平视场角。参考图采用强制 64×64 硬件细分，属于近似参考。
支持 pipelineStatisticsQuery 时，硬件细分三角形数使用裁剪阶段输入计数。
不支持该功能时该列为空。计时包含当前 Vulkan 实现的开销。