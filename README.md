# 题目 4 · 遥感影像复原

**动态榜下一次建议只交 [whu_sub2_v3.tif](submission/whu_sub2_v3.tif)**。GitHub 文件页选择 **Download raw file**。程序不会登录或提交到平台。

| 版本 | 主要改动 | 平台 SSIM | 平台 PSNR |
|---|---|---:|---:|
| [首版均衡](submission/whu_sub2_restored.tif) | 频域维纳与方向梯度收缩 | 0.89544517 | 31.661844 dB |
| [V2](submission/whu_sub2_v2.tif) | 相似块协同滤波，亮度引导色差 | **0.90194116** | **31.913862 dB** |
| [V3](submission/whu_sub2_v3.tif) | 块间与块内联合收缩，重新匹配，双引导色差 | 待实测 | 待实测 |

平台分数来自组长提供的两次提交记录。目前没有达到 SSIM ≥ 0.95 和 PSNR > 40 dB 的实测结果。按本地评价定义及同一参考图计算，[这张 V3 的条件上界](docs/v3.md)约为 SSIM 0.92766 和 PSNR 32.99 dB，平台具体实现未公开。三版都从题目输入独立生成，保留 3153 × 2491、单页 RGB8 TIFF、PackBits 无损压缩和 72 dpi。复原代码不使用训练、联网模型或外部图像。

**[V3 方法、文献和失分分析](docs/v3.md)** · [V2 算法](docs/v2.md) · [编译与复现](docs/BUILD.md) · [全尺寸回模糊记录](experiments/diagnostics_v3.txt)

## 本地对照

以下是按样本平均的模拟结果。三个集合的参考影像来源不同，不能将增量直接加到榜单分数上。

| 参考来源 | V2 → V3 平均 SSIM | V2 → V3 平均 PSNR / dB | 两项均提高 |
|---|---:|---:|---:|
| [题图缩放及旋转](experiments/benchmark_v3.csv) | 0.854009 → 0.855709 | 29.748 → 29.832 | 14 / 14 |
| [8 处美国校园航片](experiments/benchmark_naip.csv) | 0.821472 → 0.824470 | 28.974 → 29.096 | 8 / 8 |
| [武大同址影像的九个裁片](experiments/benchmark_campus.csv) | 0.797464 → 0.798526 | 28.897 → 28.953 | 8 / 9 |

同址右上角的密林裁片出现回退。全部单项结果都在表内链接中。公开航片和同址影像只用于测试与分析。

| 题目输入 | V2 | V3 |
|:---:|:---:|:---:|
| ![原始影像](docs/images/before.png) | ![V2 局部](docs/images/v2.png) | ![V3 局部](docs/images/v3.png) |

同一位置原尺寸裁片，左上角为 (1760, 875)，宽 560、高 370 像素。PNG 只作预览。

## 组长提交顺序

1. 在“打榜过程”上传 V3，记录实际 SSIM 和 PSNR，保留 V2 文件。
2. 优先比较平台主指标 SSIM。PSNR 同时对照组内目标 40 dB。首版参数备选放在 [experiments/candidates/](experiments/candidates/)。
3. 在“结果提交”单独上传选定的单张 TIFF。课件规定每组每天可试 5 次，最终提交仅 1 次。动态榜与最终榜的入口分开。

按组长提供的页面截图，时间均为北京时间。

| 入口 | 开始 | 截止 |
|---|---|---|
| 打榜过程 | 2026-12-29 00:00 | 2027-01-01 23:59 |
| 结果提交 | 2027-01-01 00:00 | 2027-01-02 00:00 |

## 小组交付物

| 用途 | 文件或目录 | 内容 |
|---|---|---|
| 打榜 | [submission/](submission/) | 已打榜的首版、V2 及待打榜的 V3 |
| 课程交代码 | [源码 ZIP](packages/whu_task4_code.zip) | C++17、CMake、测试和编译说明，不含题目数据 |
| 课堂宣讲 | [演示文稿](presentation/restoration.pptx) | 首轮算法与本地实验，后续改动见 V2、V3 导读 |
| 讲解准备 | [算法导读](docs/algorithm.md) · [编译与运行](docs/BUILD.md) | 对应代码的推导、限制与复现方法 |
| 输入 | [data/](data/) | 组长下载的退化 TIFF |
| 实现 | [src/](src/) · [CMakeLists.txt](CMakeLists.txt) | main.cpp 负责读写和核验，restore.cpp 负责复原，patches.hpp 负责块组协同滤波，restore.hpp 定义参数 |
| 检验 | [tests/](tests/) · [metrics.hpp](src/metrics.hpp) | 代理实验、回模糊诊断、SSIM 与 PSNR、单元测试 |
| 结果 | [experiments/](experiments/) | [公共航片及出处](experiments/naip/)、对照 CSV、诊断记录、TIFF 校验值 |
| 课程依据 | [references/](references/) | 原课件与空白报告模板，仅供组内查阅 |
| 本地工作目录 | `build/` | 可执行文件与临时文件，不入库 |

[小组任务](references/小组任务.pptx)第 2、7 页给出限制和退化条件。[实习要求](references/数字图像处理实习要求2026.pptx)第 7–8 页要求小组提交代码并脱稿宣讲，能解释步骤、原理、参数和打榜中的改动。宣讲前请补充实际平台结果。个人任务另交，实习报告按[原模板](references/数字图像处理课程设计报告模板.doc)由成员本人撰写并注明每人贡献，课件明确禁止用 AI 写报告。课件标注的课程成果截止时间为 2027 年 1 月 6 日前。

## 首轮方法与本地验证

题目给定长度 15 的水平运动模糊、半径 3 的散焦模糊和标准差 0.005 的加性高斯噪声。程序按圆盘面积构造点扩散函数，把亮度与两路色差分开做频域维纳复原，再用结构张量按方向收缩梯度，交替校正 20 轮，最后轻度增强细节。全部复原计算使用传统图像处理，无训练、联网模型或手工修图。

下表为 [5 组本地代理实验](experiments/benchmark.csv)各自得分的算术平均。所有参考样本来自同一张输入的缩小版，经不同方向、亮度等处理后再模拟题设退化。原始清晰参考图未公开，**这些数值只能用来对比方案，不能当作平台分数**。

| 方案 | 平均 SSIM ↑ | 平均 PSNR / dB ↑ |
|---|---:|---:|
| 二次退化输入 | 0.486746 | 23.035 |
| 面积核，RGB 独立维纳 | 0.760813 | 27.651 |
| 亮度与色差分开维纳 | 0.794221 | 28.456 |
| 结构张量迭代 4 轮 | 0.820016 | 29.009 |
| 结构张量迭代 20 轮 | 0.825664 | **29.191** |
| **均衡版，含末步增强** | **0.827658** | 29.174 |
| 细节版 | 0.824612 | 28.967 |
| 平滑版 | 0.824187 | 29.128 |

均衡版的平均 SSIM 最高。暗部样本上，平滑版高于均衡版。旋转且保留原对比度的样本上，细节版表现更好。[全尺寸回模糊检查](experiments/diagnostics.txt)给出的均方根误差为 1.2985 个灰度级，只衡量与退化输入的一致性。

## 快速复现

需要 OpenCV、FFTW 单精度库和 CMake。复原、测试和诊断均可离线运行。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
./build/restore data/whu_sub2_degradation.tif build/result.tif v3
```

开发时按 [Ponytail](https://github.com/DietrichGebert/ponytail/blob/main/skills/ponytail/SKILL.md) 的精简原则复用现有库，各版本共用一份求解器。OpenCV 负责图像操作，FFTW 复用正反变换计划，clang-format 统一 C++ 格式。这些开发辅助工具不参与评分。
