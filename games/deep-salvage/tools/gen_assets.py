#!/usr/bin/env python3
"""Generate original ambient music and a game-specific Chinese glyph atlas.

Music is pure synthesis, without samples. Font generation uses the workspace
generator (Pillow) with the shared Go Noto Kurrent font; see assets/LICENSE.md.
Run using a uv venv with Pillow installed. No Python dependency is needed to play.
"""
import math
from pathlib import Path
import struct
import subprocess
import sys
import wave

MODULE = Path(__file__).resolve().parents[1]
ROOT = MODULE.parents[1]
RATE = 22050
SECONDS = 24


def music():
    pcm = bytearray()
    # All oscillator frequencies are integer cycles per loop, for seamless looping.
    for index in range(RATE * SECONDS):
        t = index / RATE
        swell = 0.64 + 0.22 * math.sin(2 * math.pi * t / SECONDS)
        value = 0.0
        for freq, amplitude in ((55, 0.14), (82.5, 0.085), (110, 0.05), (165, 0.045)):
            value += math.sin(2 * math.pi * freq * t) * amplitude * swell
        for freq, offset in ((220, 0), (275, 8), (330, 16)):
            position = (t - offset) % SECONDS
            envelope = math.sin(math.pi * min(position / 6, 1)) ** 2 if position < 6 else 0
            value += math.sin(2 * math.pi * freq * t) * envelope * 0.048
        value += math.sin(2 * math.pi * 440 * t) * (0.5 + 0.5 * math.sin(2 * math.pi * t / 8)) * 0.012
        pcm.extend(struct.pack("<h", round(max(-1, min(1, value)) * 32767)))
    path = MODULE / "assets/music.wav"
    with wave.open(str(path), "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(pcm)
    print(f"wrote {path}: {SECONDS}s original ambient loop")


def main():
    (MODULE / "assets").mkdir(exist_ok=True)
    chars = sorted({char for file in (MODULE / "src").glob("*.*")
                    for char in file.read_text(encoding="utf-8") if ord(char) >= 128})
    subprocess.run([sys.executable, str(ROOT / "runtime/tools/gen_font.py"),
                    "--out", str(MODULE / "assets/deep-font.bin"),
                    "--cjk-chars", "".join(chars)], check=True)
    music()


if __name__ == "__main__":
    main()
