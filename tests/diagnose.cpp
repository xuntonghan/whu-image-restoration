#include "restore.hpp"
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <cstdio>
using namespace cv;

// 跨越上下接缝的 7 次行差分，各自在总阶跃方向上的投影系数。
static void checkSeam(const Mat &input, const Mat1f &area, const Mat1f &binary) {
    Mat1f rows(8, input.cols);
    for (int i = 0; i < 8; ++i) {
        Mat3f line;
        input.row((input.rows + i - 4) % input.rows).convertTo(line, CV_32F);
        transform(line, rows.row(i), Matx13f(1.f / 3, 1.f / 3, 1.f / 3));
    }
    Mat1f jump = rows.row(7) - rows.row(0);
    const double energy = jump.dot(jump);
    if (!energy) {
        std::puts("No seam contrast, kernel comparison unavailable.");
        return;
    }
    double areaError = 0, binaryError = 0;
    std::puts("row   measured      area    binary");
    for (int i = 0; i < 7; ++i) {
        Mat1f diff = rows.row(i + 1) - rows.row(i);
        double observed = diff.dot(jump) / energy;
        double a = sum(area.row(i))[0], b = sum(binary.row(i))[0];
        areaError += std::abs(observed - a);
        binaryError += std::abs(observed - b);
        std::printf("%3d   %8.6f  %8.6f  %8.6f\n", i - 3, observed, a, b);
    }
    std::printf("MAE   area=%.6f  binary=%.6f\n", areaError / 7, binaryError / 7);
}

static void checkReblur(const Mat &input, const Mat &restored, const Mat1f &kernel) {
    const int x = kernel.cols / 2, y = kernel.rows / 2;
    Mat padded, blurred, residual;
    copyMakeBorder(restored, padded, y, y, x, x, BORDER_WRAP);
    // 核中心对称，相关等价于卷积。仅取有效范围，直至计算残差都保留浮点值。
    filter2D(padded, blurred, CV_32F, kernel);
    subtract(blurred(Rect(x, y, input.cols, input.rows)), input, residual, noArray(), CV_32F);
    Scalar mse = mean(residual.mul(residual));
    std::printf("Reblur RMSE (0-255)   R=%.6f  G=%.6f  B=%.6f  overall=%.6f\n", std::sqrt(mse[2]),
                std::sqrt(mse[1]), std::sqrt(mse[0]), std::sqrt((mse[0] + mse[1] + mse[2]) / 3));
}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage: diagnose input.tif output.tif\n");
        return 2;
    }
    Mat input = imread(argv[1], IMREAD_UNCHANGED), restored = imread(argv[2], IMREAD_UNCHANGED);
    if (input.type() != CV_8UC3 || restored.type() != CV_8UC3 || input.size() != restored.size() ||
        input.rows < 8 || input.cols < 21) {
        std::fprintf(stderr, "Expected matching 8-bit RGB images, at least 21 x 8.\n");
        return 1;
    }
    auto area = whu::psf(false);
    checkSeam(input, area, whu::psf(true));
    checkReblur(input, restored, area);
}
