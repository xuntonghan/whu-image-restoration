#include "restore.hpp"
#include "metrics.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <iostream>
#include <iterator>
#include <iomanip>
#include <stdexcept>
#include <string>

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
    const bool compare = argc == 3 && std::string(argv[2]) == "--v2";
    const bool third = argc == 3 && std::string(argv[2]) == "--v3";
    if (argc != 2 && !compare && !third)
        throw std::runtime_error("usage: benchmark input.tif [--v2|--v3]");
    Mat src = imread(argv[1], IMREAD_UNCHANGED);
    if (src.type() != CV_8UC3 || src.empty())
        throw std::runtime_error("RGB8 image required");
    setNumThreads(third ? 4 : 1);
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
                            {"extra_scale", {525, 415}, false, .65, 12, .6, 1024},
                            {"wide", {315, 249}, true, .82, 5, .72, 412},
                            {"zoom", {756, 600}, false, .84, 4, .25, 418},
                            {"zoom_rotated", {600, 480}, true, .91, 0, .93, 419},
                            {"mid", {320, 256}, false, .38, 8, .66, 2853},
                            {"dim", {350, 280}, true, .29, 18, .88, 115},
                            {"check_a", {513, 399}, true, .85, 7, .76, 9271},
                            {"check_b", {640, 512}, false, .73, 0, .42, 9272},
                            {"check_c", {405, 324}, true, .43, 5, .78, 9273},
                            {"check_d", {360, 288}, false, 1, 0, .51, 9274}};
    const size_t count = (compare || third) ? std::size(scenes) : 5;
    for (size_t i = 0; i < count; ++i) {
        const auto &s = scenes[i];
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
        if (third) {
            score("v2", restore(y, v2));
            Params luma = v3;
            luma.stage = Stage::two_sided;
            score("two_sided", restore(y, luma));
            score("v3", restore(y, v3));
            continue;
        }
        if (compare) {
            score("balanced", restore(y));
            auto guided = balanced;
            guided.stage = Stage::guided;
            score("guided", restore(y, guided));
            auto groups = v2;
            groups.stage = Stage::groups;
            score("groups", restore(y, groups));
            score("v2", restore(y, v2));
            continue;
        }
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
