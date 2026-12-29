#include "restore.hpp"
#include "patches.hpp"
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
Vec2f difference(const Mat1f &x, int y, int i) {
    int right = i + 1 < x.cols ? i + 1 : 0, down = y + 1 < x.rows ? y + 1 : 0;
    float a = x(down, right) - x(y, i), b = x(y, right) - x(down, i);
    return {.5f * (a + b), .5f * (a - b)};
}

struct Gradient {
    Mat2f dual, g;
    Mat3f tensor;
    Mat2f guide;
    Mat1f gain, cross;
    Mat2f other;
    Mat1f gain2, cross2, slope;
    Gradient(Size s, const Mat1f &luma, const Mat1f &chroma)
        : dual(s, Vec2f(0, 0)), g(s), tensor(s) {
        if (luma.empty())
            return;
        guide.create(s);
        gain.create(s);
        cross.create(s);
        for (int y = 0; y < s.height; ++y)
            for (int i = 0; i < s.width; ++i) {
                Vec2f u = difference(luma, y, i);
                guide(y, i) = u;
                gain(y, i) = u.dot(u);
            }
        GaussianBlur(gain, gain, Size(7, 7), 1.4);
        if (chroma.empty()) {
            gain = .8f / (gain + 8.f);
            return;
        }
        // 两路引导。先扣掉另一色差与亮度重复的部分，避免同一边缘被放大两次。
        other.create(s);
        gain2.create(s);
        slope.create(s);
        cross2.create(s);
        for (int y = 0; y < s.height; ++y)
            for (int i = 0; i < s.width; ++i) {
                Vec2f v = difference(chroma, y, i);
                other(y, i) = v;
                gain2(y, i) = v.dot(v);
                slope(y, i) = v.dot(guide(y, i));
            }
        GaussianBlur(gain2, gain2, Size(7, 7), 1.4);
        GaussianBlur(slope, slope, Size(7, 7), 1.4);
        for (size_t i = 0; i < luma.total(); ++i) {
            float a = 1.f / (gain[0][i] + 8.f), c = slope[0][i];
            gain[0][i] = .8f * a;
            slope[0][i] = c * a;
            gain2[0][i] = .6f / (.75f + std::max(0.f, gain2[0][i] - c * slope[0][i]));
        }
    }

    void shrink(const Mat1f &x, float tau, Mat1f &div) {
        const int w = x.cols, h = x.rows;
        for (int y = 0; y < h; ++y)
            for (int i = 0; i < w; ++i) {
                Vec2f v = difference(x, y, i) + dual(y, i);
                if (!guide.empty())
                    cross(y, i) = v.dot(guide(y, i));
                if (!other.empty())
                    cross2(y, i) = v.dot(other(y, i));
                g(y, i) = v;
                tensor(y, i) = {v[0] * v[0], v[1] * v[1], v[0] * v[1]};
            }
        GaussianBlur(tensor, tensor, Size(7, 7), 1.4);
        if (!guide.empty())
            GaussianBlur(cross, cross, Size(7, 7), 1.4);
        if (!other.empty())
            GaussianBlur(cross2, cross2, Size(7, 7), 1.4);
        const float q = tau * tau;
        // 对结构张量 T，扣除 q(T+qI)^(-1)g，保留强方向。dual 记录本轮扣除量。
        for (size_t i = 0; i < x.total(); ++i) {
            const auto t = tensor[0][i];
            float a = q + t[0], b = q + t[1], c = t[2];
            auto &v = g[0][i];
            // 亮度梯度与色差梯度可同向或反向，仅收缩扣除相关分量后的残差。
            auto r = v;
            if (!guide.empty())
                r -= guide[0][i] * (gain[0][i] * cross[0][i]);
            if (!other.empty()) {
                const float c = slope[0][i];
                const float w = gain2[0][i] * (cross2[0][i] - c * cross[0][i]);
                r -= (other[0][i] - guide[0][i] * c) * w;
            }
            dual[0][i] = Vec2f(b * r[0] - c * r[1], a * r[1] - c * r[0]) * (q / (a * b - c * c));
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
    // 以第一版的张量解为引导，在已知频响与块组收缩之间迭代。
    Mat1f refine(const Mat2f &data, const Mat1f &start, bool both = false) {
        constexpr float beta = .0025f, sigma = 11.f;
        const float alpha = both ? .06f : .08f;
        const int rounds = both ? 14 : 6;
        PatchGroups patches(start, both);
        Mat1f x, z = start.clone(), dual(start.size(), 0.f), inv(h.size());
        for (size_t i = 0; i < h.total(); ++i) {
            float k = h[0][i];
            inv[0][i] = 1.f / (k * k + beta + alpha * prior[0][i]);
        }
        for (int it = 0; it < rounds; ++it) {
            if (both && it == 6)
                patches = PatchGroups(z, true);
            fft.transform(z - dual);
            for (size_t i = 0; i < h.total(); ++i)
                fft.freq[0][i] = (data[0][i] + beta * fft.freq[0][i]) * inv[0][i];
            fft.inverse(x);
            cv::max(x, 0., x);
            cv::min(x, 255., x);
            Mat1f previous = z;
            z = patches.denoise(x + dual, z, sigma);
            dual += .7f * (x - z);
            if (both && it + 1 < rounds)
                z += .25f * (z - previous);
        }
        return z;
    }

    // 保留中频轮廓，弱纹理区更强地衰减二次高通分量。
    static Mat1f contrast(const Mat1f &x, float gain) {
        auto blur = [](const Mat &src, double sd) {
            Mat1f dst;
            GaussianBlur(src, dst, Size(), sd);
            return dst;
        };
        Mat1f mean = blur(x, 3), var = blur(x.mul(x), 3) - mean.mul(mean);
        cv::max(var, 0., var);
        Mat1f high = x - blur(x, 1);
        Mat1f fine = high - blur(high, 1);
        Mat1f mid = blur(x, 1.8) - blur(x, 4.2);
        // 灰度标准差达到 11 和 24 时，两项自适应权重各减半。
        const Mat1f damping = .12f + (.55f * 121.f) / (var + 121.f);
        const Mat1f boost = (.10f * 576.f) / (var + 576.f);
        return x + gain * (x - blur(x, 1.5)) - fine.mul(damping) + mid.mul(boost);
    }

    Mat1f solve(const Mat1f &input, const Params &p, float scale, const Mat1f &luma = {},
                const Mat1f &chroma = {}) {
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
        Gradient gradient(out.size(), luma, chroma);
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
        if (scale == 1 && p.stage >= Stage::groups) {
            if (p.stage >= Stage::two_sided) {
                const auto dense = refine(data, out, true);
                const auto base = refine(data, out);
                return .65f * contrast(dense, p.gain) + .35f * contrast(base, v2.gain);
            }
            out = refine(data, out);
            if (p.stage == Stage::adaptive)
                return contrast(out, p.gain);
        }
        if (p.gain && luma.empty()) {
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
    bool guided = !rgb && p.stage != Stage::original;
    const float scales[] = {1, guided ? 21.f : 35.f, guided ? 45.f : 75.f};
    if (guided && p.stage == Stage::coupled) {
        planes[0] = model.solve(planes[0], p, 1);
        // 先求 C2 初值，再用 Y 与另一色差的梯度依次引导 C1 和 C2。
        auto c2 = model.solve(planes[2], p, scales[2], planes[0]);
        planes[1] = model.solve(planes[1], p, 1.25f * scales[1], planes[0], c2);
        c2.release();
        planes[2] = model.solve(planes[2], p, 1.25f * scales[2], planes[0], planes[1]);
    } else {
        for (int i = 0; i < 3; ++i)
            planes[i] = model.solve(planes[i], p, rgb ? 3 : scales[i],
                                    guided && i ? Mat1f(planes[0]) : Mat1f());
    }
    merge(planes, 3, src);
    if (!rgb)
        transform(src, src, basis.inv());
    src.convertTo(src, CV_8U);
    return src;
}
} // namespace whu
