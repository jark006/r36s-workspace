#!/usr/bin/env python3
"""Generate the looping chiptune used by r36s-crystal-run.

Pure synthesis, no third-party samples. Output is a 16 s mono 16-bit WAV at
22050 Hz; the runtime resamples it to the device rate when loading.
"""

import argparse
import math
import wave
from array import array

RATE = 22050
DURATION = 16.0
BAR = 2.0
SIXTEENTH = 0.125

# (bass root, arpeggio chord tones) for Am, F, C, G.
CHORDS = [
    (110.00, [220.00, 261.63, 329.63, 440.00]),
    (87.31, [174.61, 220.00, 261.63, 349.23]),
    (130.81, [261.63, 329.63, 392.00, 523.25]),
    (98.00, [196.00, 246.94, 293.66, 392.00]),
]

ARP_PATTERN = [0, 1, 2, 3, 2, 1, 3, 2]


def add_note(buffer, start, duration, frequency, amplitude, decay, kind):
    first = int(start * RATE)
    count = int(duration * RATE)
    total = len(buffer)
    attack = 0.005
    release = 0.012
    for index in range(count):
        position = first + index
        if position >= total:
            break
        t = index / RATE
        envelope = 1.0
        if t < attack:
            envelope = t / attack
        elif t > duration - release:
            envelope = max(0.0, (duration - t) / release)
        envelope *= math.exp(-decay * t)
        phase = 2.0 * math.pi * frequency * t
        if kind == "bass":
            sample = math.sin(phase) + 0.35 * math.sin(phase * 2.0)
        elif kind == "lead":
            sample = math.sin(phase) + 0.20 * math.sin(phase * 3.0)
        else:
            sample = math.sin(phase)
        buffer[position] += sample * amplitude * envelope


def build():
    total = int(DURATION * RATE)
    buffer = [0.0] * total
    for section, (bass, notes) in enumerate(CHORDS):
        section_start = section * 2 * BAR
        for beat in range(8):
            add_note(buffer, section_start + beat * 0.5, 0.42, bass, 0.22,
                     1.8, "bass")
        for step in range(32):
            frequency = notes[ARP_PATTERN[step % len(ARP_PATTERN)]]
            if (step // 16) % 2 == 1:
                frequency *= 2.0
            add_note(buffer, section_start + step * SIXTEENTH, 0.11,
                     frequency, 0.16, 7.0, "lead")
    return buffer


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default="assets/music.wav")
    args = parser.parse_args()

    buffer = build()
    peak = max(abs(sample) for sample in buffer)
    scale = 0.70 / peak if peak > 0.0 else 0.0
    samples = array("h", (
        int(max(-1.0, min(1.0, sample * scale)) * 32767) for sample in buffer
    ))
    with wave.open(args.out, "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(samples.tobytes())
    print("wrote %s: %.1f s, peak %.2f" % (args.out, DURATION, scale * peak))


if __name__ == "__main__":
    main()
