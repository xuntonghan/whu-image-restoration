#include "restore.hpp"
#include <opencv2/imgcodecs.hpp>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char **argv) try {
    namespace fs = std::filesystem;
    if (argc < 3 || argc > 4)
        throw std::runtime_error(
            "usage: restore input.tif output.tif [balanced|smooth|detail|v2|v3]");
    std::string mode = argc == 4 ? argv[3] : "balanced";
    whu::Params p = whu::balanced;
    if (mode == "v3")
        p = whu::v3;
    else if (mode == "v2")
        p = whu::v2;
    else if (mode == "smooth")
        p = whu::smooth;
    else if (mode == "detail")
        p = whu::detail;
    else if (mode != "balanced")
        throw std::runtime_error("unknown preset: " + mode);
    if (fs::path(argv[2]).extension() != ".tif")
        throw std::runtime_error("output must end in .tif");
    if (fs::exists(argv[2]) && fs::equivalent(argv[1], argv[2]))
        throw std::runtime_error("cannot overwrite input");
    auto input = cv::imread(argv[1], cv::IMREAD_UNCHANGED);
    if (input.type() != CV_8UC3 || input.size() != cv::Size(3153, 2491))
        throw std::runtime_error("expected the 3153 x 2491 RGB8 task image");
    auto output = whu::restore(input, p);
    // TIFF PackBits 为无损压缩，32773 对应原文件的 Compression 标签。
    if (!cv::imwrite(argv[2], output,
                     {cv::IMWRITE_TIFF_COMPRESSION, 32773, cv::IMWRITE_TIFF_RESUNIT, 2,
                      cv::IMWRITE_TIFF_XDPI, 72, cv::IMWRITE_TIFF_YDPI, 72}))
        throw std::runtime_error("image write failed");
    auto check = cv::imread(argv[2], cv::IMREAD_UNCHANGED);
    if (check.size() != input.size() || check.type() != input.type() ||
        cv::norm(check, output, cv::NORM_INF))
        throw std::runtime_error("lossless round trip failed");
    std::cout << mode << " " << check.size() << " RGB8 verified\n";
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
