#include "restore.hpp"
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <stdexcept>

using namespace cv;
int main() {
    for (bool binary : {false, true}) {
        Mat1f k = whu::psf(binary), flipped;
        flip(k, flipped, -1);
        if (k.size() != Size(21, 7) || std::abs(sum(k)[0] - 1) > 1e-6 || countNonZero(k < 0) ||
            norm(k, flipped, NORM_INF) > 1e-7)
            throw std::runtime_error("invalid kernel");
    }
    // 题图宽 3153 恰好是 3 的倍数。相反的周期 3 纹理经水平 15 点均值后完全重合。
    const int pattern[] = {6, 0, -6};
    Mat1f stripes(9, 3153), blurred;
    for (int x = 0; x < stripes.cols; ++x)
        stripes.col(x).setTo(pattern[x % 3]);
    Mat1f wrapped;
    copyMakeBorder(stripes, wrapped, 3, 3, 10, 10, BORDER_WRAP);
    filter2D(wrapped, blurred, CV_32F, whu::psf());
    if (norm(blurred(Rect(10, 3, stripes.cols, stripes.rows)), NORM_INF) > 1e-5 ||
        std::abs(norm(stripes, NORM_L2SQR) / stripes.total() - 24) > 1e-6)
        throw std::runtime_error("period-3 cancellation failed");
    // 常量图必须原样返回，三个不同颜色还可暴露通道次序错误。
    for (auto s : {Size(55, 37), Size(64, 48)}) {
        Mat src(s, CV_8UC3, Scalar(17, 102, 236));
        if (norm(src, whu::restore(src), NORM_INF) != 0 ||
            norm(src, whu::restore(src, whu::v2), NORM_INF) != 0 ||
            norm(src, whu::restore(src, whu::v3), NORM_INF) != 0)
            throw std::runtime_error("constant image changed");
    }
    Mat image(241, 97, CV_8UC3);
    RNG(721).fill(image, RNG::UNIFORM, 0, 256);
    for (auto method : {whu::v2, whu::v3}) {
        setNumThreads(1);
        Mat serial = whu::restore(image, method);
        setNumThreads(4);
        Mat parallel = whu::restore(image, method);
        if (norm(serial, parallel, NORM_INF) > 1)
            throw std::runtime_error("thread count affected block aggregation");
    }
}
