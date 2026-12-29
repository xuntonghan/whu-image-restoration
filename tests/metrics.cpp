#include "../src/metrics.hpp"

#include <algorithm>
#include <iostream>

namespace {
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

bool near(double x, double y) { return std::abs(x - y) < 1e-10; }
} // namespace

int main() {
    constexpr int w = 17, h = 25;
    std::vector<std::uint8_t> a(w * h * 3), b(a.size());
    auto score = [&] { return whu::evaluate(a.data(), b.data(), w, h); };

    // 仅红通道由黑变白，检查 RGB 取平均和全图 MSE 的分母。
    for (std::size_t i = 0; i < b.size(); i += 3)
        b[i] = 255;
    auto s = score();
    check(near(s.ssim, (2 + 1.0 / 10001) / 3), "channel averaging");
    check(near(s.psnr, 10 * std::log10(3)), "RGB PSNR");

    for (std::size_t i = 0; i < b.size(); ++i)
        a[i] = b[i] = static_cast<std::uint8_t>(i * 37);
    s = score();
    check(near(s.ssim, 1) && std::isinf(s.psnr) && s.psnr > 0, "identical images");
    for (auto &v : b)
        v = 255 - v;
    check(score().ssim < 0, "negative covariance");

    // 右下角仅影响最后一个窗口。单个白点的局部均值是其高斯权重，方差为 p(1-p)。
    std::fill(a.begin(), a.end(), 0);
    std::fill(b.begin(), b.end(), 0);
    b.back() = 255;
    double sum = 0;
    for (int i = -5; i <= 5; ++i)
        sum += std::exp(-i * i / 4.5);
    const double p = std::exp(-50 / 4.5) / (sum * sum);
    const double local = (0.0001 / (p * p + 0.0001)) * (0.0009 / (p * (1 - p) + 0.0009));
    check(near(score().ssim, 1 - (1 - local) / (3 * (w - 10) * (h - 10))), "last window");
    check(near(score().psnr, 10 * std::log10(3 * w * h)), "last sample");

    auto rejects = [&](const std::uint8_t *reference, int width, int height) {
        try {
            whu::evaluate(reference, b.data(), width, height);
            return false;
        } catch (const std::invalid_argument &) {
            return true;
        }
    };
    check(rejects(nullptr, w, h), "missing image accepted");
    check(rejects(a.data(), 10, h) && rejects(a.data(), w, 10), "invalid size accepted");
    check(!rejects(a.data(), 11, 11), "minimum size rejected");
    std::cout << "SSIM and PSNR tests passed\n";
}
