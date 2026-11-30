#!/usr/bin/env python3
"""Regenerate the game font atlas and an original 16-second loop."""

from array import array
import math
from pathlib import Path
import random
import subprocess
import sys
import wave


GAME = Path(__file__).resolve().parents[1]
ROOT = GAME.parents[1]
SAMPLE_RATE = 22050
STEP = SAMPLE_RATE // 8


def generate_font():
    paths = [*sorted((GAME / "src").glob("*.[ch]pp")), ROOT / "runtime/src/menu.cpp"]
    characters = sorted({ch for path in paths for ch in path.read_text() if ord(ch) >= 128})
    subprocess.run(
        [sys.executable, ROOT / "runtime/tools/gen_font.py", "--out", GAME / "assets/font.bin",
         "--ascii-size", "15", "--cjk-size", "17", "--cjk-chars", "".join(characters)],
        check=True,
    )


def generate_music():
    roots = (38, 38, 41, 36, 38, 45, 41, 36)
    bass = (0, None, 0, 12, None, 0, 7, None, 0, None, 0, 12, None, 7, None, 5)
    lead = (0, None, None, 3, None, None, 7, None, None, 5, None, None, 3, None, 2, None)
    noise = random.Random(32)
    samples = array("h")

    def frequency(note):
        return 440 * 2 ** ((note - 69) / 12)

    for bar, root in enumerate(roots):
        for step in range(16):
            bass_hz = frequency(root + bass[step]) if bass[step] is not None else 0
            lead_hz = frequency(root + 24 + lead[step]) if lead[step] is not None and bar % 4 != 0 else 0
            kick = step in (0, 6, 8, 14)
            snare = step in (4, 12)
            for i in range(STEP):
                t = i / SAMPLE_RATE
                attack = min(1, t / 0.004)
                tail = min(1, (STEP - i - 1) / (SAMPLE_RATE * 0.01))
                mix = 0.0
                if bass_hz:
                    phase = math.tau * bass_hz * t
                    mix += 0.31 * (math.sin(phase) + 0.24 * math.sin(phase * 3)) * math.exp(-t * 12)
                if lead_hz:
                    phase = math.tau * lead_hz * t
                    mix += 0.15 * (math.sin(phase) + 0.35 * math.sin(phase * 2)) * math.exp(-t * 26)
                if kick:
                    phase = math.tau * (47 * t + 3 * (1 - math.exp(-t * 30)))
                    mix += 0.51 * math.sin(phase) * math.exp(-t * 32)
                if snare:
                    mix += 0.19 * noise.uniform(-1, 1) * math.exp(-t * 42)
                elif step % 2 == 0:
                    mix += 0.08 * noise.uniform(-1, 1) * math.exp(-t * 95)
                samples.append(round(28000 * max(-1, min(1, mix * attack * tail))))

    if sys.byteorder != "little":
        samples.byteswap()
    with wave.open(str(GAME / "assets/music.wav"), "wb") as output:
        output.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "not compressed"))
        output.writeframes(samples.tobytes())


if __name__ == "__main__":
    generate_font()
    generate_music()
