#include "restore.hpp"
#include "metrics.hpp"
#include "error_profile.hpp"
#include <fstream>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <cmath>

using namespace cv;

// 独立于复原器，利用 4096 个竖条的积分近似像素内圆盘面积。
Mat1d disk() {
    Mat1d k(7, 7, 0.);
    constexpr int n = 4096;
    for (int x = -3; x <= 3; ++x) {
        for (int i = 0; i < n; ++i) {
            double u = x - .5 + (i + .5) / n, v = std::sqrt(std::max(0., 9 - u * u));
            for (int y = -3; y <= 3; ++y)
                k(y + 3, x + 3) += std::max(0., std::min(v, y + .5) - std::max(-v, y - .5));
        }
    }
    return k / sum(k)[0];
}
Mat simulate(const Mat &src, int seed) {
    Mat tmp, blur, noise(src.size(), CV_32FC3);
    copyMakeBorder(src, tmp, 3, 3, 10, 10, BORDER_WRAP);
    boxFilter(tmp, blur, CV_32F, Size(15, 1));
    filter2D(blur, blur, CV_32F, disk());
    RNG(seed).fill(noise, RNG::NORMAL, Scalar::all(0), Scalar::all(.005 * 255));
    Mat noisy = blur(Rect(10, 3, src.cols, src.rows)) + noise;
    noisy.convertTo(noisy, CV_8U);
    return noisy;
}
// 既可比较 8 幅独立航片，也可对另一时相的武汉影像做九宫格取样。
int main(int argc, char **argv) try {
    if (argc < 3)
        throw std::runtime_error("usage: external profile.csv image1.png ... | campus.jpg");
    if (std::filesystem::path(argv[1]).extension() != ".csv")
        throw std::runtime_error("profile must be a .csv file");
    setNumThreads(4);
    std::cout << "sample,seed,method,ssim,psnr_db\n" << std::fixed << std::setprecision(8);
    whu::ErrorProfile oldProfile, newProfile;
    auto test = [&](const Mat &ref, const std::string &name, int seed) {
        Mat y = simulate(ref, seed);
        auto score = [&](const char *method, const Mat &result) {
            const auto v = whu::evaluate(ref.data, result.data, ref.cols, ref.rows);
            std::cout << name << ',' << seed << ',' << method << ',' << v.ssim << ',' << v.psnr
                      << std::endl;
        };
        score("input", y);
        auto v2 = whu::restore(y, whu::v2);
        auto v3 = whu::restore(y, whu::v3);
        score("v2", v2);
        score("v3", v3);
        oldProfile.add(ref, v2);
        newProfile.add(ref, v3);
    };
    for (int j = 2; j < argc; ++j) {
        Mat src = imread(argv[j], IMREAD_COLOR);
        if (src.empty() || src.type() != CV_8UC3)
            throw std::runtime_error("expected RGB8 sample");
        if (src.size() == Size(3160, 2508) && argc == 3) {
            for (int i = 0; i < 9; ++i) {
                int x = src.cols * (2 * (i % 3) + 1) / 6 - 224;
                int y = src.rows * (2 * (i / 3) + 1) / 6 - 224;
                test(src(Rect(x, y, 448, 448)).clone(), "campus_" + std::to_string(i + 1),
                     82101 + i);
            }
        } else {
            if (src.size() != Size(448, 448))
                throw std::runtime_error("expected 448x448 samples or one 3160x2508 campus image");
            auto name = std::filesystem::path(argv[j]).stem().string();
            test(src.clone(), name, 72100 + std::stoi(name.substr(0, 2)));
        }
    }
    std::ofstream out(argv[1]);
    out << std::setprecision(9);
    whu::ErrorProfile::header(out);
    oldProfile.print(out, "v2");
    newProfile.print(out, "v3");
    if (!out)
        throw std::runtime_error("cannot save profile");
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
