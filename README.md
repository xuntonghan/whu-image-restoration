# 题目 4 · 遥感影像复原

**首次打榜请上传 [whu_sub2_restored.tif](submission/whu_sub2_restored.tif)**。打开 GitHub 文件页后选 **Download raw file** 下载原文件。平台每次只收一张图，不要上传 ZIP 或对比截图。

首选图为单页 TIFF，宽 3153、高 2491，RGB 三通道，每通道 8 位，采用与输入一致的 PackBits 无损压缩。已回读核对全部像素。程序不登录平台，不消耗提交次数。

| 题目输入 | 均衡版复原 |
|:---:|:---:|
| ![原始影像中的屋顶和球场](docs/images/before.png) | ![复原后可辨认的球场和屋顶边界](docs/images/after.png) |

同一位置原尺寸裁片，左上角为 (1760, 875)，宽 560、高 370 像素。预览 PNG 仅作对比。

## 组长提交顺序

1. 在“打榜过程”上传均衡版，记录平台 SSIM 与 PSNR。
2. 有余量时分别测试 [偏细节版](experiments/candidates/detail.tif) 和 [偏平滑版](experiments/candidates/smooth.tif)。三份均满足单图要求。用同一平台的 SSIM 选择最终文件，PSNR 作参考。
3. 在“结果提交”单独上传实测 SSIM 最高的那张。课件规定每组每天可试 5 次，最终提交仅 1 次。动态榜与最终榜的入口分开。

按组长提供的页面截图，时间均为北京时间。

| 入口 | 开始 | 截止 |
|---|---|---|
| 打榜过程 | 2026-12-29 00:00 | 2027-01-01 23:59 |
| 结果提交 | 2027-01-01 00:00 | 2027-01-02 00:00 |

## 小组交付物

| 用途 | 文件或目录 | 内容 |
|---|---|---|
| 打榜 | [submission/](submission/) | 只放首选 TIFF |
| 课程交代码 | [源码 ZIP](packages/whu_task4_code.zip) | C++17、CMake、测试和编译说明，不含题目数据 |
| 课堂宣讲 | [演示文稿](presentation/restoration.pptx) | 退化分析、算法、参数和本地实验 |
| 讲解准备 | [算法导读](docs/algorithm.md) · [编译与运行](docs/BUILD.md) | 对应代码的推导、限制与复现方法 |
| 输入 | [data/](data/) | 组长下载的退化 TIFF |
| 实现 | [src/](src/) · [CMakeLists.txt](CMakeLists.txt) | main.cpp 负责读写和核验，restore.cpp 负责复原，restore.hpp 定义三组参数 |
| 检验 | [tests/](tests/) · [metrics.hpp](src/metrics.hpp) | 代理实验、回模糊诊断、SSIM 与 PSNR、单元测试 |
| 结果 | [experiments/](experiments/) | 参数备选、对照 CSV、诊断记录、TIFF 校验值 |
| 课程依据 | [references/](references/) | 原课件与空白报告模板，仅供组内查阅 |
| 本地工作目录 | `build/` | 可执行文件与临时文件，不入库 |

[小组任务](references/小组任务.pptx)第 2、7 页给出限制和退化条件。[实习要求](references/数字图像处理实习要求2026.pptx)第 7–8 页要求小组提交代码并脱稿宣讲，能解释步骤、原理、参数和打榜中的改动。宣讲前请补充实际平台结果。个人任务另交，实习报告按[原模板](references/数字图像处理课程设计报告模板.doc)由成员本人撰写并注明每人贡献，课件明确禁止用 AI 写报告。课件标注的课程成果截止时间为 2027 年 1 月 6 日前。

## 方法与本地验证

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
./build/restore data/whu_sub2_degradation.tif build/result.tif
```

开发时按 [Ponytail](https://github.com/DietrichGebert/ponytail/blob/main/skills/ponytail/SKILL.md) 的精简原则复用现有库，三个参数版本共用一份求解器。OpenCV 负责图像操作，FFTW 复用正反变换计划，clang-format 统一 C++ 格式。这些开发辅助工具不参与评分。
