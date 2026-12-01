#!/usr/bin/env python3
"""Build the Chinese UI atlas and two original music loops."""

from array import array
from math import exp, pi, sin
from pathlib import Path
import subprocess
import sys
import wave

MODULE = Path(__file__).resolve().parents[1]
GEN_FONT = MODULE.parents[1] / "runtime/tools/gen_font.py"


def build_font():
    sources = (MODULE / "src").glob("*.?pp")
    glyphs = {char for source in sources for char in source.read_text() if not char.isascii()}
    subprocess.run(
        [sys.executable, str(GEN_FONT), "--out", str(MODULE / "assets/font.bin"),
         "--atlas-width", "512", "--cjk-size", "20", "--ascii-size", "18", "--cjk-chars", "".join(sorted(glyphs))],
        check=True,
    )


def build_music(filename, chords, lead, beat, radio=False):
    rate = 22050
    size = round(rate * beat * 4 * len(chords))
    mix = [0.0] * size

    def pluck(at, midi, volume, duration, decay, bright):
        start_sample = round(at * beat * rate)
        frequency = 440 * 2 ** ((midi - 69) / 12)
        for sample in range(round(duration * rate)):
            seconds = sample / rate
            attack = min(1.0, seconds / 0.016)
            tail = min(1.0, (duration - seconds) / 0.11)
            phase = 2 * pi * frequency * seconds
            tone = sin(phase) + bright * sin(2 * phase) + bright * 0.35 * sin(3 * phase)
            mix[(start_sample + sample) % size] += volume * tone * attack * tail * exp(-seconds * decay)

    for bar, notes in enumerate(chords):
        at = bar * 4
        pluck(at, notes[0], 0.115, 1.45, 2.3, 0.26)
        pluck(at + 2, notes[1], 0.067, 1.25, 2.6, 0.18)
        for order, offset in enumerate((0.5, 1, 1.5, 2.5, 3, 3.5)):
            pluck(at + offset, notes[(1, 2, 3, 2, 1, 3)[order]], 0.077, 0.92, 3.9, 0.31)
        for note, offset in zip(lead[bar], (0, 1.5, 2.75)):
            pluck(at + offset, note, 0.086, 1.09, 3.5 if radio else 4.18, 0.48 if radio else 0.19)
            pluck(at + offset + 0.375, note, 0.018, 0.74, 5.1, 0.13)

    samples = array("h", (round(max(-1, min(1, value)) * 32767) for value in mix))
    if sys.byteorder != "little":
        samples.byteswap()
    with wave.open(str(MODULE / "assets" / filename), "wb") as output:
        output.setparams((1, 2, rate, size, "NONE", "not compressed"))
        output.writeframes(samples.tobytes())


if __name__ == "__main__":
    build_font()
    build_music(
        "music.wav",
        ((48, 55, 64, 67), (45, 55, 60, 64), (41, 53, 60, 64), (43, 55, 62, 69),
         (48, 55, 62, 64), (43, 55, 59, 67), (45, 52, 60, 64), (41, 48, 57, 64),
         (50, 57, 60, 65), (43, 53, 59, 62), (48, 55, 60, 67), (43, 50, 57, 59)),
        ((76, 74, 72), (72, 69, 67), (69, 72, 76), (74, 71, 67),
         (72, 74, 76), (79, 74, 71), (72, 69, 64), (65, 69, 72),
         (74, 77, 76), (74, 67, 69), (72, 76, 79), (74, 71, 67)),
        0.56,
    )
    build_music(
        "radio.wav",
        ((43, 55, 59, 62), (47, 54, 57, 62), (48, 55, 60, 64), (45, 52, 60, 64),
         (50, 57, 62, 66), (48, 55, 64, 67), (43, 50, 59, 62), (50, 57, 62, 66)),
        ((71, 74, 79), (78, 74, 69), (67, 72, 76), (72, 69, 64),
         (66, 69, 74), (76, 79, 76), (74, 71, 67), (69, 74, 78)),
        0.66,
        radio=True,
    )
