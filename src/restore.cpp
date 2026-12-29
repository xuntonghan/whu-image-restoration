#include "restore.hpp"
#include <fftw3.h>
#include <opencv2/imgproc.hpp>
#include <cmath>
#include <stdexcept>

using namespace cv;
namespace whu {
Mat1f psf(bool binary) {
    // 每个像素内做等距采样，得到圆盘覆盖率，再叠加 15 个水平偏移。
    Mat1f kernel(7, 21, 0.f);
    constexpr int n = 128;
    for (int y = -3; y <= 3; ++y)
        for (int x = -3; x <= 3; ++x) {
            int hits = 0;
            if (binary)
                hits = (x * x + y * y <= 9) ? n * n : 0;
            else
                for (int j = 0; j < n; ++j)
                    for (int i = 0; i < n; ++i) {
                        const double u = x + (i + .5) / n - .5, v = y + (j + .5) / n - .5;
                        hits += u * u + v * v <= 9;
                    }
            for (int k = 0; k < 15; ++k)
                kernel(y + 3, x + 3 + k) += hits;
        }
    kernel /= sum(kernel)[0];
    return kernel;
}

namespace {
// 实数 FFT 只存半谱。保持整幅影像原尺寸，避免分块接缝和补零边界。
struct Fourier {
    Mat1f space;
    Mat2f freq;
    fftwf_plan forward, backward;

    explicit Fourier(Size s) : space(s), freq(s.height, s.width / 2 + 1) {
        auto *f = reinterpret_cast<fftwf_complex *>(freq.data);
        forward = fftwf_plan_dft_r2c_2d(s.height, s.width, space[0], f, FFTW_ESTIMATE);
        backward = fftwf_plan_dft_c2r_2d(s.height, s.width, f, space[0], FFTW_ESTIMATE);
        if (!forward || !backward) {
            if (forward)
                fftwf_destroy_plan(forward);
            if (backward)
                fftwf_destroy_plan(backward);
            throw std::runtime_error("FFTW plan failed");
        }
    }
    Fourier(const Fourier &) = delete;
    Fourier &operator=(const Fourier &) = delete;
    ~Fourier() {
        fftwf_destroy_plan(forward);
        fftwf_destroy_plan(backward);
    }
    void transform(const Mat1f &x) {
        x.copyTo(space);
        fftwf_execute(forward);
    }
    void inverse(Mat1f &x) {
        fftwf_execute(backward);
        space.convertTo(x, CV_32F, 1.0 / space.total());
    }
};

// 在 2×2 像素中心计算两个方向的差分，避免横、纵梯度错开半个像素。
struct Gradient {
    Mat2f dual, g;
    Mat3f tensor;
    explicit Gradient(Size s) : dual(s, Vec2f(0, 0)), g(s), tensor(s) {}

    void shrink(const Mat1f &x, float tau, Mat1f &div) {
        const int w = x.cols, h = x.rows;
        for (int y = 0; y < h; ++y)
            for (int i = 0; i < w; ++i) {
                int right = i + 1 < w ? i + 1 : 0, down = y + 1 < h ? y + 1 : 0;
                float a = x(down, right) - x(y, i), b = x(y, right) - x(down, i);
                Vec2f v = Vec2f(.5f * (a + b), .5f * (a - b)) + dual(y, i);
                g(y, i) = v;
                tensor(y, i) = {v[0] * v[0], v[1] * v[1], v[0] * v[1]};
            }
        GaussianBlur(tensor, tensor, Size(7, 7), 1.4);
        const float q = tau * tau;
        // 对结构张量 T，扣除 q(T+qI)^(-1)g，保留强方向。dual 记录本轮扣除量。
        for (size_t i = 0; i < x.total(); ++i) {
            const auto t = tensor[0][i];
            float a = q + t[0], b = q + t[1], c = t[2];
            auto &v = g[0][i];
            dual[0][i] = Vec2f(b * v[0] - c * v[1], a * v[1] - c * v[0]) * (q / (a * b - c * c));
            v -= 2.f * dual[0][i]; // 下一步需要收缩后的梯度减去对偶变量
        }
        // 差分的伴随算子 D^T，把方向场映射回像素。
        for (int y = 0; y < h; ++y)
            for (int i = 0; i < w; ++i) {
                int left = i ? i - 1 : w - 1, up = y ? y - 1 : h - 1;
                auto a = g(up, left) - g(y, i), b = g(y, left) - g(up, i);
                div(y, i) = .5f * (a[0] + a[1] + b[0] - b[1]);
            }
    }
};

struct Model {
    Fourier fft;
    Mat1f h, prior, lap;
    Model(Size s, bool binary) : fft(s), h(fft.freq.size()), prior(h.size()), lap(h.size()) {
        auto kernel = psf(binary);
        Mat1f impulse(s, 0.f);
        // 核中心移到空域原点。中心对称的核只需保存实部。
        for (int y = 0; y < kernel.rows; ++y)
            for (int x = 0; x < kernel.cols; ++x)
                impulse((s.height + y - 3) % s.height, (s.width + x - 10) % s.width) = kernel(y, x);
        fft.transform(impulse);
        for (int y = 0; y < h.rows; ++y)
            for (int x = 0; x < h.cols; ++x) {
                h(y, x) = fft.freq(y, x)[0];
                double u = double(x) / s.width, v = double(std::min(y, s.height - y)) / s.height;
                double f = std::hypot(u, v);
                lap(y, x) =
                    2 - 2 * std::cos(2 * CV_PI * u) * std::cos(2 * CV_PI * v); // D^T D 的频响
                prior(y, x) = .00012 * std::pow(f / .1, 2.7) * (1 + std::pow(f / .225, 6));
            }
    }
    Mat1f solve(const Mat1f &input, const Params &p, float scale) {
        fft.transform(input);
        auto data = fft.freq.clone();
        Mat1f out, inv(h.size());
        float beta = p.beta * scale;
        // 初始化为维纳解。数据项和迭代的分母只算一次。
        for (size_t i = 0; i < h.total(); ++i) {
            float k = h[0][i], a = k * k, q = scale * prior[0][i];
            data[0][i] *= k;
            fft.freq[0][i] = data[0][i] * (1.f / (a + q));
            inv[0][i] = 1.f / (a + q * p.smooth + beta * lap[0][i]);
        }
        fft.inverse(out);
        if (!p.iterations)
            return out;
        Gradient gradient(out.size());
        Mat1f div(out.size());
        for (int it = 0; it < p.iterations; ++it) {
            gradient.shrink(out, p.threshold / std::sqrt(scale), div);
            fft.transform(div);
            for (size_t i = 0; i < h.total(); ++i)
                fft.freq[0][i] = (data[0][i] + beta * fft.freq[0][i]) * inv[0][i];
            fft.inverse(out);
            // 色差允许为负，只对亮度执行区间投影。
            if (scale == 1) {
                cv::max(out, 0., out);
                cv::min(out, 255., out);
            }
        }
        if (p.gain) {
            Mat1f low;
            GaussianBlur(out, low, Size(11, 11), 1.5);
            out += (out - low) * p.gain;
        }
        return out;
    }
};
} // namespace

Mat restore(const Mat &input, Params p, bool binary, bool rgb) {
    CV_Assert(input.type() == CV_8UC3 && input.cols >= 21 && input.rows >= 7);
    CV_Assert(p.beta > 0 && p.threshold > 0 && p.smooth > 0 && p.iterations >= 0);
    Mat src;
    input.convertTo(src, CV_32F);
    // OpenCV 内部为 BGR。各行等长且正交，白噪声经变换后仍不相关。
    const Matx33f basis(1.f / 3, 1.f / 3, 1.f / 3, 1 / sqrtf(6), 0, -1 / sqrtf(6), -1 / sqrtf(18),
                        2 / sqrtf(18), -1 / sqrtf(18));
    if (!rgb)
        transform(src, src, basis);
    Mat planes[3];
    split(src, planes);
    Model model(input.size(), binary);
    constexpr float scales[] = {1, 35, 75};
    for (int i = 0; i < 3; ++i)
        planes[i] = model.solve(planes[i], p, rgb ? 3 : scales[i]);
    merge(planes, 3, src);
    if (!rgb)
        transform(src, src, basis.inv());
    src.convertTo(src, CV_8U);
    return src;
}
} // namespace whu
