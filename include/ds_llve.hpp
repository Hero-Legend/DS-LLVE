#pragma once

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ds_llve {

// One instance per video stream. Pass frames in display order.
class Enhancer {
public:
    Enhancer() {
        for (int j = 0; j < 17; ++j) {
            ratios_[j] = std::exp(std::log(1.55f) + j * std::log(maxRatio / 1.55f) / 16);
            const float gamma = std::pow(ratios_[j], -0.3293f);
            const float beta = std::exp(1.1258f * (1 - gamma));
            for (int i = 0; i < 256; ++i)
                response_[j][i] = 255 * beta * std::pow(i / 255.f, gamma);
        }
    }

    // Do not silently share cv::Mat state between streams.
    Enhancer(const Enhancer&) = delete;
    Enhancer& operator=(const Enhancer&) = delete;

    void reset() {
        logRatio_ = -1;
        illumination_.release();
        frameSize_ = {};
    }

    cv::Mat process(const cv::Mat& frame) {
        if (frame.empty() || frame.dims != 2 || frame.type() != CV_8UC3)
            throw std::invalid_argument("Expected a nonempty 8-bit BGR image");
        if (frame.rows > std::numeric_limits<int>::max() / 160 ||
            80 * frame.rows / frame.cols < 1 ||
            80 * frame.rows / frame.cols > std::numeric_limits<int>::max() / 80)
            throw std::invalid_argument("Unsupported thumbnail dimensions");
        if (frame.size() != frameSize_) {
            reset();
            frameSize_ = frame.size();
        }

        cv::Mat pre, small, gray;
        cv::resize(frame, pre, {160, 160 * frame.rows / frame.cols}, 0, 0, cv::INTER_LINEAR);
        cv::resize(pre, small, {80, 80 * frame.rows / frame.cols}, 0, 0, cv::INTER_AREA);
        cv::cvtColor(small, gray, cv::COLOR_BGR2GRAY);

        const float target = std::log(selectRatio(gray));
        if (logRatio_ < 0) logRatio_ = target;
        const float rate = tau + (1 - tau) * ramp((std::abs(target - logRatio_) - 0.36f) / 0.82f);
        logRatio_ += rate * (target - logRatio_);

        const float ratio = std::exp(logRatio_);
        const float gamma = std::pow(ratio, -0.3293f);
        const float beta = std::exp(1.1258f * (1 - gamma));
        float curve[256];
        for (int i = 0; i < 256; ++i) {
            float z = 255 * beta * std::pow(i / 255.f, gamma);
            if (z > 196) z = 196 + 54 * (1 - std::exp((196 - z) / 54));
            curve[i] = std::max(0.f, z - i);
        }

        cv::Mat weights;
        cv::resize(updateWeights(gray), weights, frame.size());
        return reconstruct(frame, weights, curve);
    }

private:
    static constexpr float maxRatio = 5.5f;
    static constexpr float midCap = 160.f;
    static constexpr float tau = 0.14f;
    static constexpr float noise = 0.45f;
    static constexpr float penalty = 1.5f;

    float ratios_[17], response_[17][256];
    float logRatio_ = -1;
    cv::Mat illumination_;
    cv::Size frameSize_;

    static float ramp(float x) {
        x = std::clamp(x, 0.f, 1.f);
        return x * x * (3 - 2 * x);
    }

    float selectRatio(const cv::Mat& gray) const {
        int hist[256] = {};
        const float count = static_cast<float>(gray.total());
        for (int i = 0; i < gray.rows; ++i) {
            const auto* row = gray.ptr<unsigned char>(i);
            for (int j = 0; j < gray.cols; ++j) ++hist[row[j]];
        }
        int cumulative = 0, q98 = 0;
        for (int v = 0; v < 256; ++v) {
            cumulative += hist[v];
            if (cumulative < 0.98 * count) q98 = v + 1;
        }

        float best = -1e10f, chosen = 1.55f;
        for (int j = 0; j < 17; ++j) {
            // The extra bin handles the zero-weight neighbor of bin 63.
            float bins[65] = {}, weight = 0, loss = 0, visibility = 0;
            for (int v = 1; v <= 255; ++v) {
                if (!hist[v]) continue;
                const float z = response_[j][v], w = hist[v] * ramp((142 - v) / 60.f);
                const float pos = std::min(63.f, z * 0.247f);
                const int b = static_cast<int>(pos);
                bins[b] += w * (1 - (pos - b));
                bins[b + 1] += w * (pos - b);
                weight += w;
                visibility += w * ramp((z - 4) / 70) * ramp((248 - z) / 75);
                const float h = std::max(0.f, z - midCap) / 60;
                loss += hist[v] * std::min(4.f, h * h) * ramp((160 - v) / 65.f)
                        * ramp((v - 5) / 20.f);
            }
            float entropy = 0;
            for (float b : bins) {
                if (b > 0) {
                    const float p = b / weight;
                    entropy -= p * std::log(p);
                }
            }
            const float q = std::max(0.f, (response_[j][q98] - 194) / 50);
            const float score = entropy + 0.40f * visibility / std::max(1.f, weight)
                - penalty * (loss / count + 0.12f * q * q * ramp((200 - q98) / 75.f));
            if (score > best) {
                best = score;
                chosen = ratios_[j];
            }
        }
        return chosen;
    }

    static cv::Mat guide(const cv::Mat& x, int k, float eps) {
        cv::Mat mu, v, a, b;
        cv::blur(x, mu, {k, k});
        cv::blur(x.mul(x), v, {k, k});
        v -= mu.mul(mu);
        cv::max(v, 0, v);
        cv::divide(v, v + eps, a);
        b = mu - a.mul(mu);
        cv::blur(a, a, {k, k});
        cv::blur(b, b, {k, k});
        return a.mul(x) + b;
    }

    cv::Mat updateWeights(const cv::Mat& gray) {
        cv::Mat a;
        gray.convertTo(a, CV_32F);
        cv::Mat current = 0.66f * guide(a, 5, 48) + 0.34f * guide(a, 15, 185);
        cv::Mat alpha(current.size(), CV_32F);
        if (illumination_.empty()) illumination_ = current.clone();
        for (int i = 0; i < current.rows; ++i) {
            const float* u = current.ptr<float>(i);
            float* z = illumination_.ptr<float>(i);
            float* o = alpha.ptr<float>(i);
            for (int j = 0; j < current.cols; ++j) {
                const float r = tau + (1 - tau) * ramp((std::abs(z[j] - u[j]) - 1.5f) / 14);
                z[j] += r * (u[j] - z[j]);
                o[j] = 1 - 0.68f * std::min(1.f, std::max(0.f, z[j] / 255));
            }
        }
        return alpha;
    }

    static cv::Mat reconstruct(const cv::Mat& frame, const cv::Mat& weights,
                               const float (&curve)[256]) {
        cv::Mat blurred, out(frame.size(), CV_8UC3);
        cv::GaussianBlur(frame, blurred, {3, 3}, 0.85);
        cv::parallel_for_(cv::Range(0, frame.rows), [&](const cv::Range& range) {
            for (int i = range.start; i < range.end; ++i) {
                const auto* row = frame.ptr<cv::Vec3b>(i);
                const auto* sm = blurred.ptr<cv::Vec3b>(i);
                const auto* g = weights.ptr<float>(i);
                auto* dst = out.ptr<cv::Vec3b>(i);
                for (int j = 0; j < frame.cols; ++j) {
                    const cv::Vec3b v = row[j], s = sm[j];
                    const float peak = std::max({v[0], v[1], v[2]});
                    const float u = g[j] * (1 - ramp((peak - 120) / 112));
                    if (u <= 0.0001f || peak == 0) {
                        dst[j] = v;
                        continue;
                    }
                    const int lum = (29 * v[0] + 150 * v[1] + 77 * v[2] + 128) >> 8;
                    const float boost = u * curve[lum];
                    float mult = 1 + boost / std::max(1.f, float(lum));
                    mult = std::min(14.f, mult);

                    const float edge = float(v[0] + 2*v[1] + v[2] - s[0] - 2*s[1] - s[2]) * 0.25f;
                    const float f = noise * ramp((mult - 1) / 2.2f) * 36 / (36 + edge * edge);
                    float blue = v[0] + f * (s[0] - v[0]);
                    float green = v[1] + f * (s[1] - v[1]);
                    float red = v[2] + f * (s[2] - v[2]);
                    const float chroma = std::max({blue, green, red}) - std::min({blue, green, red});
                    const float damp = 0.86f * ramp((mult - 2) / 4) * (1 - ramp((chroma - 2) / 6));
                    const float gray = 0.114f * blue + 0.587f * green + 0.299f * red;
                    blue += damp * (gray - blue);
                    green += damp * (gray - green);
                    red += damp * (gray - red);

                    // Apply a single peak limit to the filtered BGR triplet.
                    const float h = std::max({blue, green, red}), p = h * mult;
                    if (p > 206) {
                        const float a = std::max(206.f, h), d = p - a, room = 252 - a;
                        mult = h >= 252 ? 1 : (a + room * d / (room + d)) / h;
                    }
                    dst[j] = cv::Vec3b(cv::saturate_cast<unsigned char>(blue * mult),
                                       cv::saturate_cast<unsigned char>(green * mult),
                                       cv::saturate_cast<unsigned char>(red * mult));
                }
            }
        });
        return out;
    }
};

} // namespace ds_llve
