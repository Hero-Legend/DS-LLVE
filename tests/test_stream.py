"""Exercise the compiled BGR24 stream filter using only in-memory input."""

import subprocess
import sys
from pathlib import Path


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def main(executable):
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


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python test_stream.py PATH_TO_FILTER")
    main(Path(sys.argv[1]).resolve(strict=True))
