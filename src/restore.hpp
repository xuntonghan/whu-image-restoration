#pragma once
#include <opencv2/core.hpp>
namespace whu {
struct Params {
    float regularity = 1;
    int iterations = 12;
    float beta = 0.0015f;
    float threshold = 2.0f;
    float smooth = .20f;
    float gain = 0;
    float radius = .8f;
    float power = 1;
};
cv::Mat1f psf(bool binary = false);
cv::Mat restore(const cv::Mat& input, Params p = {}, bool binary = false, bool rgb = false);
}
