#!/usr/bin/env python3
"""Generate the ambient loop used by r36s-lunar-relay.

Pure synthesis with the standard library: a slow four-chord pad, a low drone
and sparse bell arpeggios. Output is a 32 s mono 16-bit WAV at 22050 Hz.
"""

import argparse
import math
import wave
from array import array

RATE = 22050
DURATION = 32.0
CHORD_SECONDS = 8.0

# Am7, Fmaj7, Cmaj7, G6: (drone, chord tones)
CHORDS = [
    (55.00, [220.00, 261.63, 329.63, 392.00]),
    (43.65, [174.61, 220.00, 261.63, 329.63]),
    (65.41, [196.00, 261.63, 329.63, 392.00]),
    (49.00, [196.00, 246.94, 293.66, 329.63]),
]


def add_tone(buffer, start, duration, frequency, amplitude, attack, release, partials):
    first = int(start * RATE)
    count = int(duration * RATE)
    for index in range(count):
        position = first + index
        if position >= len(buffer):
            break
        t = index / RATE
        if t < attack:
            envelope = t / attack
        elif t > duration - release:
            envelope = max(0.0, (duration - t) / release)
        else:
            envelope = 1.0
        sample = 0.0
        for ratio, weight in partials:
            sample += weight * math.sin(2.0 * math.pi * frequency * ratio * t)
        buffer[position] += sample * amplitude * envelope


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default="games/lunar-relay/assets/music.wav")
    args = parser.parse_args()
    total = int(DURATION * RATE)
    buffer = [0.0] * total
    pad_partials = [(1.0, 1.0), (2.0, 0.18), (3.0, 0.06)]
    bell_partials = [(1.0, 1.0), (2.76, 0.35), (5.4, 0.12)]
    for section, (drone, notes) in enumerate(CHORDS):
        start = section * CHORD_SECONDS
        add_tone(buffer, start, CHORD_SECONDS + 0.4, drone, 0.16, 1.2, 1.0, [(1.0, 1.0), (2.0, 0.25)])
        for voice, frequency in enumerate(notes):
            add_tone(buffer, start + voice * 0.35, CHORD_SECONDS - 0.2, frequency, 0.075, 2.4, 2.0, pad_partials)
        for step in range(8):
            frequency = notes[(step * 3 + section) % len(notes)] * 2.0
            add_tone(buffer, start + step * 1.0 + 0.5, 1.6, frequency, 0.045, 0.01, 1.4, bell_partials)
    samples = array("h")
    for value in buffer:
        samples.append(int(max(-1.0, min(1.0, value)) * 32767))
    with wave.open(args.out, "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(samples.tobytes())
    print(f"wrote {args.out} ({DURATION:.0f} s, {RATE} Hz)")


if __name__ == "__main__":
    main()
