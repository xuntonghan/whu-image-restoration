#include "restore.hpp"
#include "metrics.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <iostream>
#include <iomanip>
#include <stdexcept>

using namespace cv;
using namespace whu;

static Mat degrade(const Mat &src, int seed) {
    Mat tmp, blurred, noise(src.size(), CV_32FC3);
    copyMakeBorder(src, tmp, 3, 3, 10, 10, BORDER_WRAP);
    filter2D(tmp, blurred, CV_32F, psf());
    RNG(seed).fill(noise, RNG::NORMAL, Scalar::all(0), Scalar::all(.005 * 255));
    Mat noisy = blurred(Rect(10, 3, src.cols, src.rows)) + noise;
    noisy.convertTo(noisy, CV_8U);
    return noisy;
}

int main(int argc, char **argv) try {
    if (argc != 2)
        throw std::runtime_error("usage: benchmark input.tif");
    Mat src = imread(argv[1], IMREAD_UNCHANGED);
    if (src.type() != CV_8UC3 || src.empty())
        throw std::runtime_error("RGB8 image required");
    setNumThreads(1);
    std::cout << "sample,method,ssim,psnr_db\n" << std::fixed << std::setprecision(6);
    // 不使用榜单真值。缩图后改变方向或对比度，考察不同影像条件下的表现。
    struct Scene {
        const char *name;
        Size size;
        bool rotate;
        double contrast, offset, blur;
        int seed;
    };
    const Scene scenes[] = {{"rotated", {480, 384}, true, 1, 0, 0, 2026},
                            {"muted_rotated", {400, 320}, true, .53, 22, .52, 2029},
                            {"muted", {400, 320}, false, .53, 22, .52, 2030},
                            {"dark", {400, 320}, true, .24, 0, .52, 2031},
                            {"extra_scale", {525, 415}, false, .65, 12, .6, 1024}};
    for (auto &s : scenes) {
        Mat ref;
        resize(src, ref, s.size, 0, 0, INTER_AREA);
        if (s.rotate)
            rotate(ref, ref, ROTATE_90_CLOCKWISE);
        if (s.blur > 0)
            GaussianBlur(ref, ref, Size(5, 5), s.blur);
        ref.convertTo(ref, CV_8U, s.contrast, s.offset);
        Mat y = degrade(ref, s.seed);
        auto score = [&](const char *name, const Mat &result) {
            auto v = evaluate(ref.data, result.data, ref.cols, ref.rows);
            std::cout << s.name << ',' << name << ',' << v.ssim << ',' << v.psnr << '\n';
            return v.ssim;
        };
        double initial = score("degraded", y);
        Params p = balanced;
        p.iterations = 0;
        score("binary_rgb", restore(y, p, true, true));
        score("area_rgb", restore(y, p, false, true));
        score("wiener", restore(y, p));
        p.iterations = 4;
        p.gain = 0;
        score("tensor_4", restore(y, p));
        p.iterations = 20;
        score("tensor_20", restore(y, p));
        double final = score("balanced", restore(y));
        score("detail", restore(y, whu::detail));
        score("smooth", restore(y, smooth));
        if (!(final > initial))
            throw std::runtime_error("expected a proxy SSIM improvement");
    }
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
