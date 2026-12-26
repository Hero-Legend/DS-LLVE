#include "ds_llve.hpp"

#include <opencv2/imgcodecs.hpp>

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    const bool help = argc == 2 && std::string_view(argv[1]) == "--help";
    if (argc != 3) {
        (help ? std::cout : std::cerr) << "Usage: enhance_image INPUT OUTPUT.png\n";
        return help ? 0 : 2;
    }

    try {
        const fs::path input(argv[1]), output(argv[2]);
        if (!fs::is_regular_file(input))
            throw std::runtime_error("Expected a local image file");
        if (output.extension() != ".png")
            throw std::runtime_error("Use a .png output path");
        if (fs::exists(fs::symlink_status(output)))
            throw std::runtime_error("Output already exists");

        const cv::Mat image = cv::imread(input.string(), cv::IMREAD_COLOR);
        if (image.empty()) throw std::runtime_error("Cannot decode the image");

        ds_llve::Enhancer enhancer;
        if (!cv::imwrite(output.string(), enhancer.process(image)))
            throw std::runtime_error("Cannot write the output PNG");
    } catch (const std::exception& e) {
        std::cerr << "enhance_image: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
