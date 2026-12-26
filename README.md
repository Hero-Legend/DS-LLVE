# DS-LLVE: Dual-State Low-Light Video Enhancement

DS-LLVE enhances low-light images and video on the CPU. It tracks exposure
and illumination across frames and filters the current frame according to
the requested gain. A shared color-channel gain protects highlights.
No training, model weights or configuration files are required.

[Build](#build) | [Image](#enhance-an-image) | [Video](#enhance-a-video) | [C++ API](#frame-api) | [Raw streams](#raw-bgr-streams) | [Tests](#run-the-tests)

## Project layout

| Path | Purpose |
| --- | --- |
| [enhance_image.cpp](enhance_image.cpp) | Enhance a single image and save a PNG |
| [enhance_video.cpp](enhance_video.cpp) | Decode, enhance and write a video file |
| [core/ds_llve.hpp](core/ds_llve.hpp) | Header-only C++ API |
| [examples/stream_filter.cpp](examples/stream_filter.cpp) | Packed BGR24 filter for binary pipes |
| [tests/test_enhancer.cpp](tests/test_enhancer.cpp) | In-memory checks for frame handling and state |
| [tests/test_stream.py](tests/test_stream.py) | Stream and file tool checks |
| [CMakeLists.txt](CMakeLists.txt) | Build options and CTest registration |
| [.gitignore](.gitignore) | Allowlist of project files |
| [LICENSE](LICENSE) | MIT license |

## Build

Use a C++17 compiler with `std::filesystem` support, CMake 3.16 or later and
the OpenCV 4 C++ development files. The core needs `core` and `imgproc`.
The two file tools also need `imgcodecs` and `videoio`. A Python OpenCV package
alone does not provide these files. If needed, set `OpenCV_DIR` to the directory
containing `OpenCVConfig.cmake` when configuring.

Run these commands from the project root.

```sh
cmake -S . -B ../dsllve-build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build ../dsllve-build --config Release
```

The commands below assume a single-configuration generator. For Visual Studio,
use the executables in `../dsllve-build/Release/` with the `.exe` suffix.
Make sure OpenCV DLLs are on the executable search path. For MinGW in Git
Bash, put the matching compiler runtime ahead of Git's DLLs in `PATH`.

To build only the raw filter and core tests, add `-DDS_LLVE_BUILD_MEDIA=OFF`.
To use only the `ds_llve` interface target, also set
`-DDS_LLVE_BUILD_EXAMPLE=OFF -DBUILD_TESTING=OFF`. Applications using the
header directly should add `core/` to their include path and link OpenCV.

## Enhance an image

```sh
../dsllve-build/enhance_image input.jpg enhanced.png
```

The tool decodes one local image as 8-bit BGR, applies the enhancer with
fresh state and writes a PNG at the decoded dimensions. Alpha and image
metadata are discarded. Higher bit depths are converted to 8 bits on read.

## Enhance a video

```sh
../dsllve-build/enhance_video input.mp4 enhanced.mp4
```

Use a local video with a fixed, even width and height and a valid frame rate.
The tool opens the first decoded frame, creates a writer at the reported
frame rate and processes frames in order with one enhancer per invocation.
Odd dimensions are rejected to prevent silent cropping by video backends.

| Output suffix | Requested codec | Use |
| --- | --- | --- |
| `.mp4` | MPEG-4 Part 2 (`mp4v`) | Compressed playback |
| `.avi` | Motion JPEG (`MJPG`) | Frame-by-frame compressed output |
| `.mkv` | FFV1 | Lossless coding where supported |

Codec support and color conversion depend on the OpenCV backend. Lossy
encoding can change pixel values. The output is video only, at a constant
rate. Audio, metadata and variable frame timestamps are discarded. Use the
[frame API](#frame-api) with a timestamp-aware writer if you need them.

For both file tools, use lowercase output suffixes and a new filename in an
existing directory. Run either tool with `--help` for usage. They reject
existing output files and return a nonzero status on detected errors. A
failed write can leave a partial file. OpenCV can report a decode error as
end of input, so check the output frame count for important conversions.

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

## Raw BGR streams

Use the optional `dsllve` executable to control decoding and encoding with
FFmpeg. It reads and writes **raw bytes**. Each complete frame has exactly
`WIDTH * HEIGHT * 3` bytes in row-major B, G, R order without headers or
padding. Each dimension must be an integer from 1 to 16384, subject to the
aspect ratio limit above. Use one process per clip at a fixed resolution.
Restart it to reset state.

<details>
<summary>FFmpeg pipeline and output checks</summary>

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

</details>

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
- `stream` runs when the raw filter is enabled and CMake finds Python 3.8
  or later. It checks byte counts, channel order, fresh processes, empty
  input, incomplete frames and invalid arguments.
- `image_help` and `video_help` check the file tools' help commands when built.
- `media` is registered when both file tools, the raw filter, Python and
  FFmpeg are available. It requires PNG and lossless BGR FFV1 support in
  both OpenCV and FFmpeg. It decodes the generated image and video, compares
  their pixels byte for byte with the raw filter, and checks error handling
  and overwrite protection. Set `FFMPEG_EXECUTABLE` at configure time if
  FFmpeg is outside the search path.

The tests generate their own inputs at runtime. The Python checks use only
the standard library and the specified executables. To run them directly
from Bash after building, use:

```bash
BIN=../dsllve-build
python3 tests/test_stream.py "$BIN/dsllve"
python3 tests/test_stream.py "$BIN/dsllve" --media \
  "$BIN/enhance_image" "$BIN/enhance_video" "$(command -v ffmpeg)"
```

## Verification status

The local verification environment lacked CMake, CTest and the OpenCV 4 C++
development files. The native build and CTest execution remain unverified.

Synthetic API, stream, image and video checks passed with a temporary adapter
calling OpenCV 5 through Python. These checks cannot validate native OpenCV 4
compilation, linking, codec support or CTest registration. The adapter is
not part of this project.

## License

[MIT license](LICENSE)
