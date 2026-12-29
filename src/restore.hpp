#pragma once
#include <opencv2/core.hpp>

namespace whu {
enum class Stage { original, guided, groups, adaptive, two_sided, coupled };
struct Params {
    float beta = .0045f;    // 梯度一致性权重
    float threshold = 3.6f; // 方向收缩尺度，单位为灰度级
    float smooth = .14f;    // 迭代中保留的频谱正则比例
    float gain = .12f;      // 反锐化掩模增益
    int iterations = 20;
    Stage stage = Stage::original;
};
inline constexpr Params balanced{}, smooth{.006f, 3.1f, .28f, .05f},
    detail{.0025f, 4.3f, .08f, .20f};
inline constexpr Params v2{.0045f, 3.6f, .14f, .10f, 20, Stage::adaptive};
inline constexpr Params v3{.0045f, 3.6f, .14f, .06f, 20, Stage::coupled};

// binary 和 rgb 用于消融实验，分别换成二值圆盘和三个独立颜色通道。
cv::Mat1f psf(bool binary = false);
cv::Mat restore(const cv::Mat &input, Params p = balanced, bool binary = false, bool rgb = false);
} // namespace whu
