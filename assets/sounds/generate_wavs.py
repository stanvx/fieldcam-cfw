"""Rebuild FieldCam's four mono cues with Python's standard library."""

import math
import random
import struct
import wave
from pathlib import Path

RATE = 16000


def render(name, duration_ms, peak, strikes):
    rng = random.Random(name)
    mix = [0.0] * (duration_ms * RATE // 1000)
    for start_ms, hz, gain, decay_ms, noise in strikes:
        low = body = rumble = 0.0
        start = round(start_ms * RATE / 1000)
        for i in range(start, len(mix)):
            ms = (i - start) * 1000 / RATE
            # A rounded attack, two low-pass stages and a DC blocker soften each impact.
            low += 0.56 * (rng.uniform(-1, 1) - low)
            body += 0.56 * (low - body)
            rumble += 0.1 * (body - rumble)
            env = (1 - math.exp(-ms / min(1.8, decay_ms / 6))) * math.exp(-ms / decay_ms)
            phase = math.tau * hz * ms / 1000
            tone = math.sin(phase) + 0.11 * math.sin(3 * phase) * math.exp(-ms / 7)
            mix[i] += gain * env * (tone + noise * (body - rumble))

    fade = min(len(mix) // 4, RATE // 100)
    for i in range(fade):
        mix[-1 - i] *= math.sin(math.pi * i / (2 * fade)) ** 2
    scale = peak * 32767 / max(map(abs, mix))
    samples = [round(x * scale) for x in mix]
    assert samples[0] == samples[-1] == 0 and 0 < max(map(abs, samples)) < 32767
    with wave.open(str(Path(__file__).with_name(name + ".wav")), "wb") as wav:
        wav.setparams((1, 2, RATE, len(samples), "NONE", "not compressed"))
        wav.writeframes(struct.pack(f"<{len(samples)}h", *samples))


if __name__ == "__main__":
    # Each strike gives onset (ms), frequency (Hz), gain, decay (ms) and noise mix.
    render("shutter_soft", 70, 0.62, [
        (0, 820, 0.55, 4, 3.2), (3, 390, 0.65, 8, 1.1),
        (26, 1180, 0.32, 3, 4.5), (28, 505, 0.55, 7, 1.6),
        (36, 305, 0.24, 9, 0.6),
    ])
    render("tick_wood", 25, 0.42, [
        (0, 690, 1, 5, 0.38), (0, 1510, 0.33, 2.4, 0.7),
    ])
    render("discovery_marimba", 320, 0.49, [
        (0, 523.25, 1, 72, 0), (0, 2093, 0.19, 11, 0.5),
        (112, 783.99, 0.86, 58, 0), (112, 3136, 0.11, 9, 0.5),
    ])
    teeth = [0, 31, 56, 77, 95, 112, 128, 145, 164, 187, 215]
    render("film_wind", 260, 0.48, [
        (t, 610 + i * 17, 0.33 + 0.06 * (i % 3), 4.4, 3.5)
        for i, t in enumerate(teeth)
    ] + [(0, 290, 0.36, 12, 0.6), (220, 335, 0.53, 10, 1.3)])
