#!/usr/bin/env python3
"""Generate Mountain Post's Go Noto atlas and original plucked-string loop."""

import math
from array import array
from pathlib import Path
import subprocess
import sys
import wave

GAME = Path(__file__).resolve().parents[1]
ROOT = GAME.parents[1]
RATE = 24_000
BEAT = 0.75

# Each phrase supplies the bass and melody as MIDI pitches.
PHRASES = (
    (48, (67, 72, 74, 76, 72)),
    (45, (64, 67, 72, 74, 72)),
    (41, (65, 69, 72, 76, 74)),
    (43, (67, 71, 74, 72, None)),
    (48, (67, 72, 76, 79, 76)),
    (45, (69, 72, 76, 74, 72)),
    (41, (65, 69, 72, 74, 69)),
    (43, (67, 71, 74, 67, None)),
)


def write_font():
    sources = "".join(path.read_text(encoding="utf-8") for path in (GAME / "src").glob("*.[ch]pp"))
    glyphs = "".join(sorted({char for char in sources if not char.isascii()}))
    subprocess.run(
        [sys.executable, str(ROOT / "runtime/tools/gen_font.py"),
         "--ascii-size", "19", "--cjk-size", "22", "--atlas-width", "512",
         "--cjk-chars", glyphs, "--out", str(GAME / "assets/font.bin")],
        check=True,
    )


def pluck(track, pitch, start, volume, length):
    frequency = 440 * 2 ** ((pitch - 69) / 12)
    offset = round(start * RATE)
    for frame in range(round(length * RATE)):
        t = frame / RATE
        angle = 2 * math.pi * frequency * t
        attack = min(t / 0.012, 1)
        release = min((length - t) / 0.1, 1)
        decay = math.exp(-3.3 * t)
        fundamental = math.sin(angle)
        partial = 0.27 * math.exp(-4 * t) * math.sin(2 * angle + 0.12)
        partial += 0.10 * math.exp(-7 * t) * math.sin(3 * angle + 0.23)
        sample = attack * release * decay * (fundamental + partial)
        track[(offset + frame) % len(track)] += sample * volume


def write_music():
    samples = [0.0] * round(len(PHRASES) * 4 * BEAT * RATE)
    for measure, (bass, melody) in enumerate(PHRASES):
        start = measure * 4 * BEAT
        for beat, pitch in ((0, bass), (1, bass + 7), (2, bass + 12), (3, bass + 7)):
            pluck(samples, pitch, start + beat * BEAT, 0.14 if beat == 0 else 0.085, 1.5)
        for beat, pitch in zip((0.5, 1.25, 2, 2.75, 3.25), melody, strict=True):
            if pitch is not None:
                pluck(samples, pitch, start + beat * BEAT, 0.25, 1.5)
                pluck(samples, pitch, start + beat * BEAT + 0.27, 0.037, 0.9)
    pcm = array("h", (round(32767 * value) for value in samples))
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(str(GAME / "assets/music.wav"), "wb") as file:
        file.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        file.writeframes(pcm.tobytes())


if __name__ == "__main__":
    write_font()
    write_music()
