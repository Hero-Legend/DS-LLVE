"""Check the BGR24 filter and optional file tools with generated frames."""

import argparse
import subprocess
import tempfile
from pathlib import Path


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def check_stream(executable):
    width, height = 96, 54
    size = width * height * 3
    dimensions = (str(width), str(height))

    def run(data, args=dimensions, status=0):
        proc = subprocess.run(
            [str(executable), *args], input=data, capture_output=True, timeout=30
        )
        require(proc.returncode == status, f"Exit {proc.returncode}: {proc.stderr!r}")
        require(bool(proc.stderr) == (status != 0), "Unexpected diagnostic stream")
        return proc.stdout

    # Include bytes affected by text-mode streams and vary the brightest channel.
    highlights = bytes([255, 10, 13, 26, 232, 0, 0, 13, 254]) * (size // 9)
    dark = bytes([18, 20, 16]) * (width * height)
    frames = dark + highlights + dark
    output = run(frames)
    require(len(output) == len(frames), "Incorrect frame count or byte count")
    require(output[:size] != dark, "Dark frame was not enhanced")
    require(output[size:2 * size] == highlights, "BGR frame boundary or byte order changed")
    require(run(frames) == output, "Fresh processes produced different output")
    require(run(b"") == b"", "Empty stream produced output")
    require(run(dark + highlights[:-1], status=1) == output[:size],
            "Incomplete frame was emitted or complete frame was lost")
    require(run(b"", args=(), status=2) == b"", "Missing arguments produced output")
    for invalid in [("0", "8"), ("81", "1"), ("8x", "8"), ("8", "16385")]:
        require(run(b"", args=invalid, status=1) == b"", "Invalid size produced output")


def check_media(stream, image, video, ffmpeg):
    def run(*args, data=b"", status=0):
        proc = subprocess.run(args, input=data, capture_output=True, timeout=30)
        require(proc.returncode == status, f"{args[0]}: {proc.returncode} {proc.stderr!r}")
        return proc.stdout

    width, height = 96, 54
    frames = [
        bytes([12 + i, 18 + i, 9 + i]) * (width * height - 1) + bytes([252, 7, 29])
        for i in range(8)
    ]
    raw = b"".join(frames)
    reference = run(stream, str(width), str(height), data=raw)
    require(len(reference) == len(raw) and reference != raw, "Invalid reference stream")
    fresh = run(stream, str(width), str(height), data=frames[-1])
    require(reference[-len(fresh):] != fresh, "Test sequence lacks temporal variation")

    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for tool, ext, codec, data in [
            (image, ".png", ["-c:v", "png"], frames[0]),
            (video, ".mkv", ["-c:v", "ffv1", "-pix_fmt", "bgr0"], raw),
        ]:
            src, dst = root / ("in file" + ext), root / ("out file" + ext)
            run(ffmpeg, "-v", "error", "-f", "rawvideo", "-pix_fmt", "bgr24",
                "-s", f"{width}x{height}", "-r", "25", "-i", "-", *codec, src, data=data)
            run(tool, src, dst)
            decoded = run(ffmpeg, "-v", "error", "-i", dst, "-vsync", "0",
                          "-f", "rawvideo", "-pix_fmt", "bgr24", "-")
            require(decoded == reference[:len(data)], f"{ext} differs from stream output")
            before = dst.read_bytes()
            run(tool, src, dst, status=1)
            require(dst.read_bytes() == before, "Existing output changed")
            run(tool, src, root / "invalid.ext", status=1)
            run(tool, root / "missing", root / ("missing" + ext), status=1)
            run(tool, status=2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stream", type=Path)
    parser.add_argument("--media", nargs=3, type=Path, metavar=("IMAGE", "VIDEO", "FFMPEG"))
    args = parser.parse_args()
    stream = args.stream.resolve(strict=True)
    if args.media:
        check_media(stream, *(path.resolve(strict=True) for path in args.media))
    else:
        check_stream(stream)
