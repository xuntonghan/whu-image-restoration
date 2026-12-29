#pragma once
#include "restore.hpp"
#include <opencv2/imgproc.hpp>
#include <array>
#include <cmath>
#include <ostream>

namespace whu {
struct ErrorProfile {
    struct Bin {
        size_t count = 0, centers = 0;
        double loss = 0, energy = 0;
    };
    std::array<Bin, 4> texture{};
    std::array<Bin, 3> transfer{};

    void add(const cv::Mat &ref, const cv::Mat &result, const cv::Mat &kernel = psf()) {
        using namespace cv;
        CV_Assert(ref.type() == CV_8UC3 && result.type() == ref.type() &&
                  ref.size() == result.size());
        CV_Assert(ref.cols >= 21 && ref.rows >= 11);
        auto mean = [](const Mat &a) {
            Mat1d out;
            GaussianBlur(a, out, Size(11, 11), 1.5, 0, BORDER_REFLECT_101);
            return out;
        };
        auto power = [](const Mat &a) {
            Mat2d z;
            dft(a, z, DFT_COMPLEX_OUTPUT);
            Mat1d f[2];
            split(z, f);
            return Mat1d(f[0].mul(f[0]) + f[1].mul(f[1]));
        };

        Mat1d a[3], b[3];
        Mat tmp;
        ref.convertTo(tmp, CV_64F);
        split(tmp, a);
        result.convertTo(tmp, CV_64F);
        split(tmp, b);
        Mat1d y = (a[0] + a[1] + a[2]) / 3, my = mean(y), var = mean(y.mul(y)) - my.mul(my);
        Mat1d energy(ref.size(), 0.), loss(ref.size(), 0.), spectrum(ref.size(), 0.);
        for (int c = 0; c < 3; ++c) {
            Mat1d x = a[c], z = b[c], u = mean(x), v = mean(z), e = x - z;
            energy += e.mul(e) / 3;
            spectrum += power(e) / (3. * ref.total()); // Parseval，空间和频域总能量相同
            Mat1d l = (2 * u.mul(v) + 6.5025) / (u.mul(u) + v.mul(v) + 6.5025);
            Mat1d s = (2 * (mean(x.mul(z)) - u.mul(v)) + 58.5225) /
                      (mean(x.mul(x)) - u.mul(u) + mean(z.mul(z)) - v.mul(v) + 58.5225);
            loss += (1. - l.mul(s)) / 3.;
        }
        double total = sum(energy)[0];
        CV_Assert(std::abs(total - sum(spectrum)[0]) < 1.e-8 * (1. + total));

        // 只用频响模长，核在空域的平移不改变分组。
        Mat1d h(ref.size(), 0.);
        kernel.convertTo(h(Rect(0, 0, kernel.cols, kernel.rows)), CV_64F);
        Mat1d h2 = power(h);
        for (int i = 0; i < ref.rows; ++i)
            for (int j = 0; j < ref.cols; ++j) {
                double q = var(i, j), f = h2(i, j);
                Bin &t = texture[q < 25 ? 0 : q < 225 ? 1 : q < 900 ? 2 : 3];
                ++t.count;
                t.energy += energy(i, j);
                if (i >= 5 && i < ref.rows - 5 && j >= 5 && j < ref.cols - 5) {
                    ++t.centers;
                    t.loss += std::max(0., loss(i, j));
                }
                Bin &r = transfer[f < .01 * .01 ? 0 : f < .05 * .05 ? 1 : 2];
                ++r.count;
                r.energy += spectrum(i, j);
            }
    }
    static void header(std::ostream &out) {
        out << "method,domain,range,count,ssim_centers,ssim_loss_pct,mse_pct\n";
    }
    void print(std::ostream &out, const char *method) const {
        double loss = 0, energy = 0;
        for (const auto &t : texture) {
            loss += t.loss;
            energy += t.energy;
        }
        auto pct = [](double v, double total) { return total > 0 ? 100 * v / total : 0.; };
        const char *sigma[] = {"<5", "5..<15", "15..<30", ">=30"};
        const char *response[] = {"<0.01", "0.01..<0.05", ">=0.05"};
        for (size_t i = 0; i < texture.size(); ++i) {
            auto t = texture[i];
            out << method << ",sigma," << sigma[i] << ',' << t.count << ',' << t.centers << ','
                << pct(t.loss, loss) << ',' << pct(t.energy, energy) << '\n';
        }
        for (size_t i = 0; i < transfer.size(); ++i) {
            auto t = transfer[i];
            out << method << ",abs_H," << response[i] << ',' << t.count << ",,,"
                << pct(t.energy, energy) << '\n';
        }
    }
};
} // namespace whu
