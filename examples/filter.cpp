#include "ds_llve.hpp"

#include <charconv>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <system_error>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {
int dimension(const char* s) {
    int n = 0;
    const auto end = s + std::strlen(s);
    const auto parsed = std::from_chars(s, end, n);
    if (parsed.ec != std::errc{} || parsed.ptr != end || n <= 0 || n > 16384)
        throw std::invalid_argument("Width and height must be integers in [1, 16384]");
    return n;
}
} // namespace

// Packed BGR24 frames in display order. Diagnostics go only to stderr.
int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: dsllve WIDTH HEIGHT < input.bgr > output.bgr\n";
        return 2;
    }
    try {
        const int width = dimension(argv[1]), height = dimension(argv[2]);
        if (80 * height < width)
            throw std::invalid_argument("Frame is too wide for the thumbnail");
#ifdef _WIN32
        if (_setmode(_fileno(stdin), _O_BINARY) == -1 ||
            _setmode(_fileno(stdout), _O_BINARY) == -1)
            throw std::runtime_error("Cannot set binary stream mode");
#endif
        std::ios::sync_with_stdio(false);
        std::cin.tie(nullptr);
        ds_llve::Enhancer filter;
        cv::Mat frame(height, width, CV_8UC3);
        const auto bytes = static_cast<std::streamsize>(frame.total() * frame.elemSize());
        while (true) {
            std::cin.read(reinterpret_cast<char*>(frame.data), bytes);
            if (std::cin.bad()) throw std::runtime_error("Input read failed");
            if (std::cin.eof() && std::cin.gcount() == 0) break;
            if (std::cin.gcount() != bytes) throw std::runtime_error("Incomplete BGR frame");
            const cv::Mat output = filter.process(frame);
            std::cout.write(reinterpret_cast<const char*>(output.data), bytes);
            if (!std::cout.flush()) throw std::runtime_error("Output write failed");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
