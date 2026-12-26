# DS-LLVE

A CPU filter for low-light BGR video. It processes one decoded frame at a time
and keeps state between calls. No weights, configuration files or sample
downloads are required.

## Files

| Path | Purpose |
| --- | --- |
| `include/ds_llve.hpp` | Header-only C++ API |
| `examples/filter.cpp` | Command-line filter for packed BGR24 streams |
| `tests/test_enhancer.cpp` | In-memory sequence and state checks |
| `tests/test_stream.py` | Optional checks for the compiled stream filter |
| `CMakeLists.txt` | Interface library, example and CTest registration |
| `LICENSE` | MIT license |
| `.gitignore` | Allowlist for source, tests, documentation and the license |

## Build

Use a C++17 compiler, CMake 3.16 or later and the OpenCV 4 C++ development
files for `core` and `imgproc`. A Python OpenCV package alone does not provide
these files. If needed, set `OpenCV_DIR` to the directory containing
`OpenCVConfig.cmake` when configuring.

Run from the project root. These commands put generated files outside it.

```sh
cmake -S . -B ../dsllve-build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build ../dsllve-build --config Release
```

The `ds_llve` interface target supplies the header path, C++ standard and
OpenCV dependencies. The `dsllve` executable is the example. Multi-configuration
generators usually put it under `Release/`. On Windows, use `dsllve.exe` and
make sure the OpenCV DLLs are on the executable search path. If using MinGW
in Git Bash, put the matching compiler runtime ahead of Git's DLLs in `PATH`.

To use only the interface target, configure with
`-DDS_LLVE_BUILD_EXAMPLE=OFF -DBUILD_TESTING=OFF`. You can also include the
header directly and link OpenCV in your application.

## Frame API

```cpp
#include "ds_llve.hpp"

ds_llve::Enhancer enhancer;
for (const cv::Mat& frame : frames) {  // Decoded BGR frames in display order
    cv::Mat enhanced = enhancer.process(frame);
    // Display the enhanced frame or pass it to a writer.
}
enhancer.reset();  // Before reusing this instance for another clip
```

- `process(const cv::Mat& frame)` accepts a nonempty 2-D `CV_8UC3` image
  in BGR order. Convert RGB, grayscale or higher bit depths before calling.
  It returns a separate `cv::Mat` of the same size and type. The input is
  unchanged. There is no frame queue to flush.
- Invalid inputs and unsupported thumbnail dimensions throw
  `std::invalid_argument`. The width cannot exceed 80 times the height.
- Keep one noncopyable instance per stream. The first frame initializes
  exposure and illumination. Later calls update both from earlier state and
  the current frame. Do not call the same instance concurrently.
- Call `reset()` after seeking, switching sources or starting an unrelated clip,
  even at the same resolution. The next frame starts with fresh state.
  A width or height change resets state automatically. Resetting before
  every frame disables temporal continuity.

## Process a video

The executable reads **raw bytes**, not a video container. For each complete
frame it reads and writes exactly `WIDTH * HEIGHT * 3` bytes, in row-major
B, G, R order without headers or padding. Each dimension must be an integer
from 1 to 16384, subject to the aspect ratio limit above. Use one process per
clip at a fixed resolution. Restart it to reset state.

### 1. Inspect the input

Use FFprobe to check the first video stream. The example below assumes a
constant frame rate and fixed dimensions. Check the source timing if the
reported rates differ. A raw pipe cannot preserve variable timestamps.

```sh
ffprobe -v error -select_streams v:0 \
  -show_entries stream=width,height,r_frame_rate,avg_frame_rate \
  -of default=noprint_wrappers=1 input.mp4
```

### 2. Decode, enhance and encode

Use Bash with binary-safe pipes and a recent FFmpeg with FFV1 and Matroska
support. Check that the FFprobe build can also read Matroska files.
Replace the example dimensions and frame rate with the values for your clip.
Keep fractional rates as fractions. Adjust `FILTER` for your build layout.

```bash
set -eo pipefail
WIDTH=640
HEIGHT=360
FPS=25
FILTER=../dsllve-build/dsllve

ffmpeg -v error -noautorotate -i input.mp4 -map 0:v:0 -an \
  -fps_mode passthrough -pix_fmt bgr24 -f rawvideo - |
  "$FILTER" "$WIDTH" "$HEIGHT" |
  ffmpeg -v error -n -f rawvideo -pixel_format bgr24 \
    -video_size "${WIDTH}x${HEIGHT}" -framerate "$FPS" -i - \
    -c:v ffv1 -pix_fmt bgr0 enhanced.mkv
```

The decoder uses stored pixel orientation so the dimensions match the probe.
The output is a video-only Matroska file. FFV1 preserves the filtered color
samples. Audio, rotation metadata and original timestamps do not travel
through the pipe. Use the frame API with a timestamp-aware decoder and writer
if you need to preserve timing. The output command refuses to overwrite files.

### 3. Check the output

```sh
ffprobe -v error -count_frames -select_streams v:0 \
  -show_entries stream=width,height,avg_frame_rate,nb_read_frames \
  -of default=noprint_wrappers=1 enhanced.mkv
```

Check the dimensions, rate and frame count against the source. For a direct
frame count comparison, run the same command on the input. Incorrect dimensions
can silently regroup bytes into different frames.

If FFprobe lacks Matroska support, decode the file with FFmpeg instead.
Read the final `frame` count at `progress=end`:

```sh
ffmpeg -v error -nostats -progress pipe:1 -i enhanced.mkv -map 0:v:0 -fps_mode passthrough -f null -
```

For an existing packed BGR24 file, skip the container steps and use
`"$FILTER" "$WIDTH" "$HEIGHT" < input.bgr > output.bgr`. The filter sends
diagnostics to standard error. It exits with 0 at clean end of input, 2 for
an incorrect argument count and 1 for invalid dimensions, a partial final
frame or a caught processing error. A partial frame is never written.

## Run the tests

After building with testing enabled, run from the project root:

```sh
(cd ../dsllve-build && ctest -C Release --output-on-failure)
```

- `enhancer` generates moving patterns and channel ramps in memory. It checks
  output shape and type, independent output storage, input preservation,
  repeatable playback, explicit and automatic reset, black and highlight
  handling, clipping and invalid inputs. A continuous run must differ from
  a fresh start for the reset sequence. Checks remain active in Release builds.
- `stream` runs when the example is enabled and CMake finds Python 3.8 or later.
  It uses only the Python standard library. It checks byte counts, binary
  channel order, fresh processes, empty input, incomplete frames and invalid
  arguments. To run it directly after setting `FILTER`, use
  `python3 tests/test_stream.py "$FILTER"`.

Both tests generate their own inputs at runtime. Neither requires FFmpeg,
external media or stored reference outputs.

## Verification status

The local machine lacked CMake, CTest and the OpenCV 4 C++ development files.
A direct C++ build stopped at the missing `opencv2/core.hpp` header. The
native build and CTest execution remain unverified.

For a local check, we compiled the C++ sources with a temporary adapter that
called OpenCV 5 through Python. We ran the synthetic API and stream tests
directly and checked the FFmpeg workflow using a generated video. These checks
passed under the adapter. They do not validate native OpenCV 4 compilation,
linking or CTest registration. The adapter is not part of this project.
