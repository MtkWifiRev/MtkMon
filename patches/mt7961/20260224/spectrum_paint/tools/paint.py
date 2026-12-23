#!/usr/bin/env python3
"""paint.py <picture> <out.npz> [width in MHz, default 2.0]

Turns a picture into samples for play.py. Bright pixels are drawn. One picture row is one cyclic
waveform of 256 samples, one column is one tone. Needs numpy and Pillow."""
import sys
import numpy as np
from PIL import Image

ROWS, NS = 128, 256                 # fills the 32768-word buffer
# The PHY takes one sample per 237.5 or 250 ns, depending on the last chip reset.
# CPU cycles (128 MHz) per sample and per repeat of a row. play.py picks the right version.
STATES = {"fast": (30.4, 7792), "slow": (32.0, 8208)}
PEAK = 1900                         # of 2047


def phases(E, rng, rounds=150):
    """Tone phases with a low peak: clip and filter."""
    p = np.exp(2j * np.pi * rng.random(E.shape[1]))
    P = np.linalg.pinv(E)
    best = (np.inf, p)
    for _ in range(rounds):
        x = E @ p
        a = np.abs(x)
        if a.max() < best[0]:
            best = (a.max(), p)
        c = 1.25 * np.sqrt((a ** 2).mean())
        p = P @ np.where(a > c, c * x / np.maximum(a, 1e-9), x)
        p /= np.abs(p) + 1e-12
    return best[1]


def make(img, width, state):
    ts, per = STATES[state]
    f0 = 128e6 / per                                    # tone spacing, Hz
    cols = int(round(width * 1e6 / f0)) | 1
    k = np.arange(cols) - cols // 2
    pic = np.asarray(Image.open(img).convert("L").resize((cols, ROWS), Image.LANCZOS)) > 127
    eq = 1 / np.sinc(k * ts / per)                      # droop of held samples
    rng = np.random.default_rng(1)
    out = np.zeros((ROWS, NS), complex)
    for r in range(ROWS):
        on = np.flatnonzero(pic[r])
        if len(on):
            E = np.exp(2j * np.pi * np.outer(np.arange(NS) * ts / per, k[on])) * eq[on]
            out[r] = E @ phases(E, rng)
    if not out.any():
        sys.exit("nothing to draw: the picture has no bright pixels")
    out *= PEAK / np.abs(out).max()                     # one gain for all rows
    i, q = np.round(out.real).astype(int), np.round(out.imag).astype(int)
    print(f"{state}: {cols} columns x {ROWS} rows, {f0 / 1e3:.1f} kHz per column, {128 / ts:.2f} M samples/s")
    # bottom row first: upright in a waterfall that adds new lines at the top
    return (((q & 0xfff) << 16) | (i & 0xfff)).astype("<u4")[::-1]


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    w = float(sys.argv[3]) if len(sys.argv) == 4 else 2.0
    if not .1 <= w <= 3.5:
        sys.exit("width must be 0.1 to 3.5 MHz")
    np.savez(sys.argv[2], **{s: make(sys.argv[1], w, s) for s in STATES})
