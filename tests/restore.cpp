#include "restore.hpp"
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
    // 常量图必须原样返回，三个不同颜色还可暴露通道次序错误。
    for (auto s : {Size(55, 37), Size(64, 48)}) {
        Mat src(s, CV_8UC3, Scalar(17, 102, 236));
        if (norm(src, whu::restore(src), NORM_INF) != 0)
            throw std::runtime_error("constant image changed");
    }
}
