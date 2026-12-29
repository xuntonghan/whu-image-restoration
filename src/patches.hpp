#pragma once
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace whu {
// 8×8 参考块及其最相似的 7 个邻块。匹配结果一直复用到下一次更新。
class PatchGroups {
    static constexpr int n = 8;
    bool twoSided;
    int stride, radius;
    using Block = cv::Matx<float, n, n>;
    using Group = std::array<int, n>;
    using Stack = std::array<Block, n>;
    Block basis, transpose;
    int w, h, nx, ny;
    std::vector<Group> groups;

    Group match(const cv::Mat1f &low, int x, int y) const {
        Group ids;
        ids.fill(y * w + x);
        float best[n];
        std::fill_n(best, n, 1e30f);
        best[0] = 0;
        for (int b = std::max(0, y - radius); b <= std::min(h - n, y + radius); ++b)
            for (int a = std::max(0, x - radius); a <= std::min(w - n, x + radius); ++a) {
                if (a == x && b == y)
                    continue;
                // 比较 16 个 2×2 小块的均值，降低噪声对邻块选择的影响。
                float dist = 0;
                for (int i = 0; i < n; i += 2)
                    for (int j = 0; j < n; j += 2) {
                        float diff = low(y + i, x + j) - low(b + i, a + j);
                        dist += diff * diff;
                    }
                if (dist >= best[n - 1])
                    continue;
                int k = n - 1;
                while (k > 1 && best[k - 1] > dist) {
                    best[k] = best[k - 1];
                    ids[k] = ids[k - 1];
                    --k;
                }
                best[k] = dist;
                ids[k] = b * w + a;
            }
        return ids;
    }

    static void hadamard(Stack &s) {
        for (int span = 1; span < n; span *= 2)
            for (int start = 0; start < n; start += 2 * span)
                for (int k = start; k < start + span; k++) {
                    Block a = s[k], b = s[k + span];
                    s[k] = a + b;
                    s[k + span] = a - b;
                }
    }

    void analyze(const cv::Mat1f &src, const Group &ids, Stack &s) const {
        for (int k = 0; k < n; k++) {
            Block a;
            for (int i = 0; i < n; ++i)
                std::copy_n(src[0] + ids[k] + i * w, n, a.val + i * n);
            s[k] = basis * a * transpose;
        }
        hadamard(s);
    }

    // 同时使用逐系数维纳增益和组内相关矩阵。组变换未归一化，能量放大 n 倍。
    float filter(Stack &values, const Stack &pilot, float sigma) const {
        float q = sigma * sigma * n;
        if (twoSided) {
            // Hadamard 把能量放大 n 倍。除以块数与每块像素数后得到平均块内方差。
            float ac = 0;
            for (const auto &block : pilot)
                for (int l = 1; l < n * n; ++l)
                    ac += block.val[l] * block.val[l];
            float variance = ac / (n * n * n * n);
            q *= std::pow((variance + 64.f) / 464.f, -.08f);
        }
        Block gram;
        for (int i = 0; i < n; i++)
            for (int j = 0; j <= i; j++) {
                float dot = 0;
                for (int l = 1; l < n * n; l++)
                    dot += pilot[i].val[l] * pilot[j].val[l];
                gram(j, i) = gram(i, j) = dot / (q * 32);
            }
        const Block identity = Block::eye();
        bool ok = false;
        const Block inv = (gram + identity).inv(cv::DECOMP_CHOLESKY, &ok);
        CV_Assert(ok);
        const Block matrix = identity - inv;
        // V 为当前系数，P 为引导系数。先算 VPᵀ，避免构造 63×63 的块内矩阵。
        Block right;
        if (twoSided) {
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    float dot = 0;
                    for (int l = 1; l < n * n; ++l)
                        dot += values[i].val[l] * pilot[j].val[l];
                    right(i, j) = dot / (q * 32);
                }
            right = (.375f * identity + .25f * inv) * (right * inv);
        }
        float energy = 1;
        for (int j = 0; j < n * n; j++) {
            cv::Vec<float, n> v;
            for (int k = 0; k < n; k++)
                v[k] = values[k].val[j];
            // 块均值跳过相关矩阵滤波，组的总均值原样通过。
            auto joint = j == 0 ? v : matrix * v;
            if (twoSided && j != 0) {
                cv::Vec<float, n> column;
                for (int k = 0; k < n; ++k)
                    column[k] = pilot[k].val[j];
                // 左侧利用块间相关性，右侧利用块内系数相关性，重合部分只补偿一次。
                joint = .375f * joint + right * column;
            }
            for (int k = 0; k < n; k++) {
                float z = pilot[k].val[j];
                float gain = (j == 0 && k == 0) ? 1.f : z * z / (z * z + q);
                values[k].val[j] = twoSided && j != 0 ? (.25f * gain * v[k] + joint[k]) / n
                                                      : (gain * v[k] + joint[k]) / (2 * n);
                energy += gain * gain;
            }
        }
        return 1.f / energy;
    }

  public:
    explicit PatchGroups(const cv::Mat1f &guide, bool both = false)
        : twoSided(both), stride(both ? 2 : 3), radius(both ? 26 : 17), w(guide.cols),
          h(guide.rows), nx((w - n + stride - 1) / stride + 1),
          ny((h - n + stride - 1) / stride + 1), groups(nx * ny) {
        CV_Assert(w >= n && h >= n);
        for (int a = 0; a < n; ++a)
            for (int b = 0; b < n; ++b)
                basis(a, b) = std::sqrt((a ? 2. : 1.) / n) * std::cos(CV_PI / n * a * (b + .5));
        transpose = basis.t();
        cv::Mat1f low;
        cv::blur(guide, low, cv::Size(2, 2), cv::Point(0, 0));
        cv::parallel_for_(cv::Range(0, ny), [&](const cv::Range &rows) {
            for (int j = rows.start; j < rows.end; ++j)
                for (int i = 0; i < nx; ++i)
                    groups[j * nx + i] =
                        match(low, std::min(w - n, i * stride), std::min(h - n, j * stride));
        });
    }

    cv::Mat1f denoise(const cv::Mat1f &src, const cv::Mat1f &guide, float sigma) const {
        CV_Assert(src.isContinuous() && guide.isContinuous() && src.size() == cv::Size(w, h) &&
                  guide.size() == src.size());
        cv::Mat1f out(h, w, 0.f), weight(h, w, 0.f);
        // 间隔一个条带并行写回，避免重叠块同时修改同一个像素。
        const int band = twoSided ? 32 : 24;
        CV_Assert(band * stride > 2 * radius + n);
        int stripes = (ny + band - 1) / band;
        for (int parity = 0; parity < 2; ++parity) {
            cv::parallel_for_(cv::Range(0, (stripes + 1 - parity) / 2), [&](const cv::Range &r) {
                for (int b = r.start; b < r.end; ++b) {
                    int row = (2 * b + parity) * band;
                    for (int index = row * nx; index < std::min(row + band, ny) * nx; index++) {
                        const auto &ids = groups[index];
                        Stack values, pilot;
                        analyze(src, ids, values);
                        analyze(guide, ids, pilot);
                        float a = filter(values, pilot, sigma);
                        hadamard(values);
                        for (int k = 0; k < n; k++) {
                            Block block = transpose * values[k] * basis;
                            for (int i = 0; i < n; ++i)
                                for (int j = 0; j < n; ++j) {
                                    int pos = ids[k] + i * w + j;
                                    out[0][pos] += block(i, j) * a;
                                    weight[0][pos] += a;
                                }
                        }
                    }
                }
            });
        }
        return out / weight;
    }
};
} // namespace whu
