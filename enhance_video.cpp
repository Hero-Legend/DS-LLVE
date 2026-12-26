#include "ds_llve.hpp"

#include <opencv2/videoio.hpp>

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

namespace {
int codecFor(const fs::path& extension) {
    if (extension == ".mp4") return cv::VideoWriter::fourcc('m', 'p', '4', 'v');
    if (extension == ".avi") return cv::VideoWriter::fourcc('M', 'J', 'P', 'G');
    if (extension == ".mkv") return cv::VideoWriter::fourcc('F', 'F', 'V', '1');
    throw std::runtime_error("Use a .mp4, .avi or .mkv output path");
}
} // namespace

int main(int argc, char** argv) {
    const bool help = argc == 2 && std::string_view(argv[1]) == "--help";
    if (argc != 3) {
        (help ? std::cout : std::cerr)
            << "Usage: enhance_video INPUT OUTPUT.{mp4|avi|mkv}\n";
        return help ? 0 : 2;
    }

    try {
        const fs::path input(argv[1]), output(argv[2]);
        if (!fs::is_regular_file(input))
            throw std::runtime_error("Expected a local video file");
        const int codec = codecFor(output.extension());
        if (fs::exists(fs::symlink_status(output)))
            throw std::runtime_error("Output already exists");

        cv::VideoCapture reader(input.string());
        cv::Mat frame;
        if (!reader.isOpened() || !reader.read(frame))
            throw std::runtime_error("Cannot decode the first frame");
        const double fps = reader.get(cv::CAP_PROP_FPS);
        if (!std::isfinite(fps) || fps <= 0)
            throw std::runtime_error("Missing or invalid frame rate");
        const cv::Size size = frame.size();
        // Some video backends silently truncate the last row or column.
        if (size.width % 2 || size.height % 2)
            throw std::runtime_error("Video width and height must both be even");

        cv::VideoWriter writer(output.string(), codec, fps, size);
        if (!writer.isOpened())
            throw std::runtime_error("Cannot open output. Check the path and codec support");

        ds_llve::Enhancer enhancer;
        do {
            if (frame.size() != size)
                throw std::runtime_error("Video dimensions changed during decoding");
            writer.write(enhancer.process(frame));
        } while (reader.read(frame));
        writer.release();
        if (fs::file_size(output) == 0)
            throw std::runtime_error("Video writer produced an empty file");
    } catch (const std::exception& e) {
        std::cerr << "enhance_video: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
