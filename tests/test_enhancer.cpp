#include "ds_llve.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using ds_llve::Enhancer;

// Keep all checks active even when the build defines NDEBUG.
void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

bool equalPixels(const cv::Mat& a, const cv::Mat& b) {
    if (a.size() != b.size() || a.type() != b.type()) return false;
    for (int y = 0; y < a.rows; ++y) {
        if (std::memcmp(a.ptr<cv::Vec3b>(y), b.ptr<cv::Vec3b>(y),
                        a.cols * a.elemSize()) != 0) return false;
    }
    return true;
}

// A moving patch on a dim gradient. No external frames or random state.
cv::Mat scene(int step, int width = 127, int height = 73) {
    cv::Mat frame(height, width, CV_8UC3);
    for (int y = 0; y < height; ++y) {
        auto* row = frame.ptr<cv::Vec3b>(y);
        for (int x = 0; x < width; ++x) {
            const int level = 14 + step % 9 + 32 * x / width + 12 * y / height;
            const bool patch = (x + 5 * step) % width < width / 5 && y > height / 3;
            row[x] = patch ? cv::Vec3b(7, 9, 6) : cv::Vec3b(level, level + 4, level + 2);
        }
    }
    return frame;
}

void sequence() {
    Enhancer first, replay;
    bool changed = false;
    for (int i = 0; i < 12; ++i) {
        const cv::Mat input = scene(i);
        const cv::Mat original = input.clone();
        const cv::Mat output = first.process(input);
        require(output.type() == CV_8UC3 && output.rows == input.rows && output.cols == input.cols,
                "Unexpected frame format");
        require(output.data != input.data && equalPixels(input, original),
                "Input was modified or reused");
        require(equalPixels(output, replay.process(original)),
                "Replay differs at frame " + std::to_string(i));
        changed |= !equalPixels(input, output);
    }
    require(changed, "All dark frames passed through unchanged");
}

void resetAndResize() {
    Enhancer continuing, restarted, resized, fresh;
    for (int i = 0; i < 6; ++i) {
        continuing.process(scene(i));
        restarted.process(scene(i));
        resized.process(scene(i, 160, 90));
    }
    restarted.reset();
    restarted.reset();  // Repeated resets must be harmless.
    bool historyMatters = false;
    for (int i = 6; i < 14; ++i) {
        const cv::Mat input = scene(i);
        const cv::Mat expected = fresh.process(input);
        const auto index = std::to_string(i - 6);
        require(equalPixels(restarted.process(input), expected),
                "Explicit reset left old state at frame " + index);
        require(equalPixels(resized.process(input), expected),
                "Size change left old state at frame " + index);
        historyMatters |= !equalPixels(continuing.process(input), expected);
    }
    require(historyMatters, "The sequence did not exercise temporal state");
}

void boundaries() {
    cv::Mat ramp(32, 256, CV_8UC3);
    for (int y = 0; y < ramp.rows; ++y) {
        auto* row = ramp.ptr<cv::Vec3b>(y);
        for (int x = 0; x < ramp.cols; ++x) {
            row[x] = cv::Vec3b(x / 3, x / 4, x / 5);
            row[x][y % 3] = static_cast<unsigned char>(x);
        }
    }
    Enhancer enhancer;
    const cv::Mat output = enhancer.process(ramp);
    for (int y = 0; y < ramp.rows; ++y) {
        for (int x = 0; x < ramp.cols; ++x) {
            const auto& a = ramp.ptr<cv::Vec3b>(y)[x];
            const auto& b = output.ptr<cv::Vec3b>(y)[x];
            if (x == 0 || x >= 232)
                require(a[0] == b[0] && a[1] == b[1] && a[2] == b[2],
                        "Black or highlight pixel changed");
            require((x >= 254) == (std::max({b[0], b[1], b[2]}) >= 254),
                    "Clipping mask changed");
        }
    }
}

void invalidInputs() {
    Enhancer enhancer, reference;
    enhancer.process(scene(0));
    reference.process(scene(0));
    for (const auto& input : {cv::Mat(), cv::Mat(8, 8, CV_32F), cv::Mat(1, 81, CV_8UC3)}) {
        try {
            enhancer.process(input);
        } catch (const std::invalid_argument&) {
            require(equalPixels(enhancer.process(scene(1)), reference.process(scene(1))),
                    "Rejected input changed the stream state");
            continue;
        }
        throw std::runtime_error("Invalid frame was accepted");
    }
}
} // namespace

int main() {
    try {
        sequence();
        resetAndResize();
        boundaries();
        invalidInputs();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
