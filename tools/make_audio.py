"""Generate the synthetic songs the decoder tests use, at Spotify's three
Vorbis qualities. Nothing here is recorded music."""
import argparse
import subprocess
from pathlib import Path

import numpy as np

RATE = 44100
# libvorbis quality steps behind Spotify's 96, 160 and 320 kbit/s files.
QUALITY = {96: 2, 160: 5, 320: 9}


def song(seconds, seed=7):
    rng = np.random.default_rng(seed)
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    left, right = np.zeros(n), np.zeros(n)
    beat = 60 / 124
    chords = [(110, 164.8, 220, 277.2), (98, 146.8, 196, 246.9), (87.3, 130.8, 174.6, 220), (82.4, 123.5, 164.8, 207.7)]
    for bar in range(int(seconds / (4 * beat)) + 1):
        a, b = int(bar * 4 * beat * RATE), min(n, int((bar + 1) * 4 * beat * RATE))
        if a >= n:
            break
        s = t[a:b] - t[a]
        for k, f in enumerate(chords[bar % 4]):
            for h in range(1, 14):
                amp = .055 / h ** 1.1
                left[a:b] += amp * np.sin(2 * np.pi * f * h * 1.0013 * s + k)
                right[a:b] += amp * np.sin(2 * np.pi * f * h * .9987 * s + 2 * k)
    for step in range(int(seconds / (beat / 4))):
        a = int(step * beat / 4 * RATE)
        m = min(n - a, int(.18 * RATE))
        if m <= 0:
            break
        s = np.arange(m) / RATE
        hat = rng.normal(0, .16, m) * np.exp(-s * (60 if step % 4 else 24))
        pan = .5 + .3 * np.sin(step)
        left[a:a + m] += hat * pan
        right[a:a + m] += hat * (1 - pan)
        if step % 4 == 0:
            kick = .55 * np.sin(2 * np.pi * (45 * s + 9 * (1 - np.exp(-s * 40)))) * np.exp(-s * 16)
            left[a:a + m] += kick
            right[a:a + m] += kick
        if step % 8 == 4:
            snare = rng.normal(0, .3, m) * np.exp(-s * 22)
            left[a:a + m] += snare
            right[a:a + m] += snare * .8
        if step % 3 == 0:
            f = 440 * 2 ** (rng.choice([0, 3, 5, 7, 10, 12]) / 12)
            pluck = .16 * np.sign(np.sin(2 * np.pi * f * s)) * np.exp(-s * 18)
            left[a:a + m] += pluck * (1 - pan)
            right[a:a + m] += pluck * pan
    # A noise floor over the whole band, as a dense master has.
    left += rng.normal(0, .02, n)
    right += rng.normal(0, .02, n)
    mix = np.stack([left, right], 1)
    mix = np.tanh(mix / np.abs(mix).max() * 1.9) * .86
    return (mix * 32767).astype('<i2')


def main():
    p = argparse.ArgumentParser()
    p.add_argument('out', type=Path)
    p.add_argument('--seconds', type=float, default=8)
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    pcm = song(a.seconds).tobytes()
    for rate, quality in QUALITY.items():
        path = a.out / f'bench-{rate}.ogg'
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(RATE), '-ac', '2', '-i', '-',
                        '-c:a', 'libvorbis', '-q:a', str(quality), '-fflags', '+bitexact', '-flags:a', '+bitexact', path], input=pcm, check=True)
        print(f'{path.name}: {path.stat().st_size * 8 / a.seconds / 1000:.0f} kbit/s')


if __name__ == '__main__':
    main()
