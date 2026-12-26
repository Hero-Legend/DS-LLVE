# DS-LLVE

CPU filter for low-light BGR video. Supply your own decoded frames. No weights
or configuration files are required.

## Use the header

Use C++17 and link OpenCV 4 (core and imgproc). Add `include/` to your include
path, or use the CMake interface target `ds_llve`.

```cpp
#include "ds_llve.hpp"

ds_llve::Enhancer enhancer;
for (const cv::Mat& frame : frames) {
    cv::Mat enhanced = enhancer.process(frame);
    // Send the enhanced frame to your display or writer.
}
enhancer.reset();
```

Pass nonempty 8-bit, three-channel BGR frames in display order. The output is
a new matrix of the same size and type. Use a separate instance for each stream.
Reset it after seeking or starting an unrelated clip. A size change resets it
automatically. Do not call the same instance concurrently.

## Build the optional stream filter

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

The example reads tightly packed BGR24 frames from standard input and writes
BGR24 to standard output. Pass the actual width and height as arguments.
For multi-configuration builds, look for the executable under `build/Release`.

For a constant-frame-rate video, set WIDTH, HEIGHT and FPS to the decoded
video dimensions and frame rate in a POSIX shell. Then run:

```sh
ffmpeg -v error -i input.mp4 -an -f rawvideo -pix_fmt bgr24 - |
  ./build/dsllve "$WIDTH" "$HEIGHT" |
  ffmpeg -v error -f rawvideo -pixel_format bgr24 -video_size "${WIDTH}x${HEIGHT}" -framerate "$FPS" -i - -c:v ffv1 output.mkv
```

The raw stream carries no audio or timestamps. Use a binary-safe shell for
piping. FFmpeg is only needed for the example above.
