#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

namespace whu {

struct Metrics {
    double ssim;
    double psnr;
};

// 两幅等大、连续存储的 RGB8 影像。PSNR 用全部样本，完全相同返回正无穷。
// 本地 SSIM 约定：逐通道，11×11 高斯窗，σ=1.5，只统计完整窗口，采用总体方差。
inline Metrics evaluate(const std::uint8_t* reference, const std::uint8_t* result,
                        int width, int height) {
    constexpr int n = 11;
    if (!reference || !result || width < n || height < n)
        throw std::invalid_argument("SSIM requires two RGB8 images of at least 11x11");

    std::array<double, n> kernel{};
    double sum = 0;
    for (int i = 0; i < n; ++i) {
        const double d = (i - n / 2) / 1.5;
        kernel[i] = std::exp(-0.5 * d * d);
        sum += kernel[i];
    }
    for (double& k : kernel) k /= sum;

    constexpr double c1 = 2.55 * 2.55, c2 = 7.65 * 7.65;
    const int cols = width - n + 1;
    // 分离卷积同时求 E[X], E[Y], E[X²], E[Y²], E[XY]，缓存最近 11 行。
    using Moments = std::array<double, 5>;
    std::vector<Moments> rows(std::size_t(n) * cols);
    double total = 0, squaredError = 0;
    for (int c = 0; c < 3; ++c) {
        for (int y = 0; y < height; ++y) {
            const auto start = std::size_t(y) * width * 3 + c;
            for (int x = 0; x < width; ++x) {
                const auto i = start + std::size_t(x) * 3;
                const double diff = reference[i] - result[i];
                squaredError += diff * diff;
            }
            for (int x = 0; x < cols; ++x) {
                Moments h{};
                for (int j = 0; j < n; ++j) {
                    const auto i = start + std::size_t(x + j) * 3;
                    const double a = reference[i], b = result[i], k = kernel[j];
                    h[0] += k * a;
                    h[1] += k * b;
                    h[2] += k * a * a;
                    h[3] += k * b * b;
                    h[4] += k * a * b;
                }
                rows[std::size_t(y % n) * cols + x] = h;
                if (y < n - 1) continue;

                Moments m{};
                for (int j = 0; j < n; ++j) {
                    const auto& row = rows[std::size_t((y - j) % n) * cols + x];
                    for (std::size_t t = 0; t < m.size(); ++t)
                        m[t] += kernel[j] * row[t];
                }
                const auto [a, b, aa, bb, ab] = m;
                const double luminance = (2 * a * b + c1) / (a * a + b * b + c1);
                const double structure = (2 * (ab - a * b) + c2)
                                       / ((aa - a * a) + (bb - b * b) + c2);
                total += luminance * structure;
            }
        }
    }
    const double mse = squaredError / (3.0 * width * height);
    const double psnr = mse == 0 ? std::numeric_limits<double>::infinity()
                                 : 10 * std::log10(255.0 * 255.0 / mse);
    return {total / (3.0 * cols * (height - n + 1)), psnr};
}

}  // namespace whu
