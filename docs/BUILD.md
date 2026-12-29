# 从源码复现题目 4

复原程序和实验程序均为 C++17。运行时不访问网络，不需要权重、GPU 或 Python。开发环境需要 CMake 3.18 以上、支持 C++17 的编译器、OpenCV 的 core、imgproc、imgcodecs 三个组件和 FFTW 的单精度库 fftw3f。OpenCV 要支持 TIFF。

## 准备环境

本次在 Apple Silicon 上以 Apple Clang 21、OpenCV 5.0.0、FFTW 3.3.11 和 CMake 4.5.2 构建并测试。已有依赖可以直接使用。下面的安装方式供其他环境配置，Windows 未在本次实测。

**macOS** 可用 Homebrew 安装依赖。

```sh
brew install cmake opencv fftw
```

**Ubuntu / Debian** 可安装开发包。

```sh
sudo apt install build-essential cmake libopencv-dev libfftw3-dev
```

**Windows / VS 2022** 可使用已配置的 OpenCV 和单精度 FFTW。CMake 中的 OpenCV_DIR 指向含 OpenCVConfig.cmake 的目录。FFTW_INCLUDE_DIR 指向含 fftw3.h 的目录，FFTW_LIBRARY 指向对应架构的单精度导入库。运行时将所需 DLL 的目录加入 PATH。课程配套的 opencv_world450d 是 Debug 库，缺少 FFTW，不能单独满足本项目的 Release 构建。若已装 vcpkg，也可以用安装了 opencv4 和 fftw3 的 x64-windows 环境，并在配置时指定其工具链文件。

## 编译和运行

在项目根目录执行。若只拿到源码压缩包，把平台的原始 TIFF 放到 `data/whu_sub2_degradation.tif`，再配置项目。完整仓库中已含此文件。输出写入 build/，不会改动已归档的打榜文件。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure

./build/restore data/whu_sub2_degradation.tif build/whu_sub2_v3.tif v3
./build/restore data/whu_sub2_degradation.tif build/whu_sub2_v2.tif v2
./build/restore data/whu_sub2_degradation.tif build/balanced.tif
./build/restore data/whu_sub2_degradation.tif build/detail.tif detail
./build/restore data/whu_sub2_degradation.tif build/smooth.tif smooth

./build/benchmark data/whu_sub2_degradation.tif > build/benchmark.csv
./build/benchmark data/whu_sub2_degradation.tif --v2 > build/benchmark_v2.csv
./build/benchmark data/whu_sub2_degradation.tif --v3 > build/benchmark_v3.csv
./build/diagnose data/whu_sub2_degradation.tif build/whu_sub2_v3.tif
```

Visual Studio 多配置构建的可执行文件在 `build/Release/`，例为 `.\build\Release\restore.exe data\whu_sub2_degradation.tif build\balanced.tif`。若非标准安装路径，首次配置可加 `-DOpenCV_DIR=...`、`-DFFTW_INCLUDE_DIR=...` 和 `-DFFTW_LIBRARY=...`。

## 输出与检查

- restore 只接收本题尺寸的 8 位三通道图像。不写参数则使用首轮均衡版，第二轮请加 v2，第三轮请加 v3，详见 [V3 导读](v3.md)，文件名需以 .tif 结尾，已存在的同名输出会被覆盖。程序阻止输入输出指向同一文件，写出后回读并逐像素核对。
- benchmark 从输入构造五组代理实验，逐组输出九种处理阶段或参数的 SSIM 和 PSNR。加 --v2 则将首版与第二轮各阶段放在同样的 14 组样本上比较。加 --v3 比较 V2、双侧块组滤波和完整 V3。diagnose 检查原图上下边界亮度响应，并计算复原图再模糊与输入间的均方根误差。可选第三个参数为已打榜的 V2，追加基于已知分数的条件上界检查，要求基准分数与文件对应。
- CTest 包含指标边界情况、PSF 归一化与对称性、周期纹理消除、奇偶尺寸常量图保真、串行与并行对照、五组本地 SSIM 回归测试。
- 对完整仓库执行 `shasum -a 256 -c experiments/SHA256SUMS`，可检查六张归档 TIFF。不同编译器、FFT 实现和 TIFF 编码器可能改变末位舍入或文件头，重新生成的文件可再做像素比较。


## 外部验证

完整仓库包含 8 张验证航片，源码包不含图片。external 以第一个参数指定误差剖析 CSV，逐样本评分写入标准输出。

```sh
./build/external build/profile_naip.csv experiments/naip/*.png > build/benchmark_naip.csv
```

武汉校园的另一时相地图仅在本地测试，来源、导出范围和重现命令见 [V3 导读](v3.md)。复原题图无需任何验证航片。
