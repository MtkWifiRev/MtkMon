#!/usr/bin/env python3
"""play.py <picture.npz> [--freq MHz] [--repeats N] [--pictures N] [--dc I,Q]

Paints a picture made by paint.py with a stick that runs the I/Q firmware iq_dma_v67 or later, or this
firmware (load.sh) while txlock.ko is loaded. Run as root. Needs the Mtk79ICAP driver (debugfs "spectrum"). A row takes repeats x 61 us
(I/Q samples, up to 3.5 MHz wide) or repeats x 1.64 ms (tones, 5 to 80 MHz wide).
The stick transmits on the given frequency: use one you are allowed to use."""
import argparse
import errno
import glob
import os
import sys
import time

import numpy as np

MB_TRIG, MB_ADDR, MB_VAL = 0x02017300, 0x02017304, 0x02017308       # src/mem_agent.c
CB, MAGIC, BUF = 0x02017344, 0x54585036, 0xe0210000                 # src/tx_paint.c
CTL0, CTL1, CTL2 = 0x8308fc00, 0x8308fc04, 0x8308fc08               # TX pattern unit
LOCK = "/sys/kernel/debug/txlock/hold"
TX = None                       # open debugfs spectrum/tx: the driver starts the player and keeps away itself
ERRORS = {1: "bad parameters", 2: "tone not on", 3: "DMA busy", 5: "an I/Q capture is still writing into the buffer"}
STATES = {"fast": 7792, "slow": 8208}                               # CPU cycles per repeat, see paint.py
ROWS, NS = 128, 256
# Tones: slowest DMA limiter setting, 1024 x 0.8 CPU cycles per word on average, plus a small margin
TONE_LIM, TONE_PER = 1023, (int(NS * 1024 * .8) // 125 + 4) * 125
BANDS = ((2400, 2483.5), (5150, 5895))                              # for the check of wide pictures


def find_stick():
    p = glob.glob("/sys/bus/usb/drivers/mt7921u/*:*/ieee80211/phy*")
    if len(p) != 1:
        sys.exit(f"need exactly one mt7921u stick, found {len(p)}")
    return f"/sys/kernel/debug/ieee80211/{os.path.basename(p[0])}/mt76/"


def put(path, text):
    f = os.open(path, os.O_WRONLY)
    try:
        os.write(f, text.encode() + b"\n")
    finally:
        os.close(f)


def rd(a):
    put(D + "regidx", hex(a))
    with open(D + "regval") as f:
        return int(f.read(), 16)


def wr(a, v):
    put(D + "regidx", hex(a))
    put(D + "regval", hex(v))


def at(cmd, delay=.12):
    put(D + "spectrum/ctrl", cmd)
    time.sleep(delay)


def mwrite(a, v):
    """Write as the chip's CPU: the host cannot write the PHY registers itself."""
    if rd(MB_TRIG):
        raise RuntimeError("mailbox busy: run load.sh again")
    wr(MB_ADDR, a)
    wr(MB_VAL, v)
    wr(MB_TRIG, 2)
    at("at_query 34 0", 0)          # any command makes the firmware look at the mailbox
    t = time.monotonic()
    while rd(MB_TRIG):
        if time.monotonic() - t > 2:
            raise RuntimeError("no answer from the firmware: run load.sh again")


def word(i, q):
    return (q & 0xfff) << 16 | (i & 0xfff)


def paint(rows, repeats, per, pictures=1, lim=0, tones=0):
    if rd(MB_TRIG):
        raise RuntimeError("mailbox busy: run load.sh again")
    for k, v in enumerate((0, rows, NS, repeats, per, lim, pictures, 0, 0, tones)):
        wr(CB + 4 * k, v)
    wr(CB, MAGIC)
    if TX is not None:
        os.write(TX, b"play\n")      # returns when the picture is done
        return result()
    wr(MB_TRIG, 4)
    at("at_set 70 0", 0)            # starts it; unlike at_query this does not wait for an answer
    # While it plays the chip answers nothing, and a timed-out register read makes the driver
    # reset the stick. The open file keeps the driver away.
    f = os.open(LOCK, os.O_RDONLY)
    try:
        time.sleep(rows * repeats * per * pictures / 128e6 + .1)
    finally:
        os.close(f)
    if rd(MB_TRIG) or rd(CB + 28) != 2:
        raise RuntimeError("player not finished: run load.sh again")
    return result()


def result():
    return {n: rd(CB + 4 * k) for n, k in (("error", 11), ("repeats", 12), ("late", 13), ("max_late", 14))}


def claim():
    """Reserve the stick for transmitting. Drivers without spectrum/tx need txlock.ko instead."""
    global TX
    path = D + "spectrum/tx"
    if not os.path.exists(path):
        if not os.path.exists(LOCK):
            sys.exit("txlock.ko is not loaded")
        return
    phy = D.split("/")[-3]
    for n in glob.glob(f"/sys/class/ieee80211/{phy}/device/net/*"):
        with open(n + "/flags") as f:
            if int(f.read(), 16) & 1:
                sys.exit(f"{os.path.basename(n)} is up: run load.sh installed first (it resets the chip, scans and takes it down)")
    try:
        TX = os.open(path, os.O_WRONLY)
    except OSError as e:
        if e.errno == errno.EBUSY:
            sys.exit("the stick is in use: close the I/Q receiver (or the other play.py)")
        if e.errno != errno.EOPNOTSUPP:
            raise
        if not os.path.exists(LOCK):        # spectrum_paint's own image still works with txlock
            sys.exit("this firmware cannot transmit: needs iq_dma_v67 or later, or load.sh and txlock.ko")


def test_mode(mhz):
    at("mode 1", 0)
    t = time.monotonic()
    while (rd(0x0201712c), rd(0x02032d28)) != (4, 1):
        if time.monotonic() - t > 5:
            raise RuntimeError("test mode not reached")
        time.sleep(.1)
    # Test-mode setup found by experiment: 18 = frequency in kHz, 71 = bandwidth (0 = 20 MHz;
    # NEVER 7, it crashes the stick until it is unplugged), 1 = function. The rest is needed as is.
    for c in ("1 0", "2 0", "104 0", f"18 {mhz * 1000}", "71 0", "115 2", "98 0", "100 0", "97 131200",
              "70 0", "106 65536"):
        at("at_set " + c)
    at("at_set 1 2", .5)


def carrier_on(dc):
    """The stock DC tone switches the transmitter on; its value is replaced at once."""
    at("at_set 2 1", .1)
    at("at_set 1 15", 0)
    t = time.monotonic()
    while rd(CTL0) != 0xc0830000:
        if time.monotonic() - t > 1:
            raise RuntimeError("transmitter did not start")
    mwrite(CTL1, 0x00400100)        # bit 22: send CTL2
    mwrite(CTL2, word(*dc))
    time.sleep(.05)
    if rd(CTL2) != word(*dc):       # the stock setup may have come later
        mwrite(CTL2, word(*dc))


def tone_on(quiet):
    """The stock +20 MHz tone switches the transmitter on; it is turned down at once."""
    at("at_set 100 3")
    at("at_set 2 1", .1)
    at("at_set 1 15", 0)
    t = time.monotonic()
    while rd(CTL0) != 0xc0830400:
        if time.monotonic() - t > 1:
            raise RuntimeError("transmitter did not start")
    mwrite(CTL0, quiet)
    time.sleep(.05)
    if rd(CTL0) != quiet:           # the stock setup may have come later
        mwrite(CTL0, quiet)


def carrier_off():
    at("at_set 1 0", .1)
    mwrite(CTL1, 0x100)
    at("at_set 2 0", .1)
    at("at_set 100 0")


def occupied(z, mhz):
    """Range in MHz with the copies: every tone has copies one generator rate away. They were
    received up to about 80 MHz from the centre; beyond that the chip filters them (-24 dB or weaker)."""
    e = min(80, float(z["rate"]) + float(z["width"]) / 2)
    return mhz - e, mhz + e


def write_buffer(w):
    for k, x in enumerate(w):
        wr(BUF + 4 * k, x)
    if any(rd(BUF + 4 * k) != x for k, x in enumerate(w)):
        raise RuntimeError("upload failed")


def upload(words, dc):
    s = lambda x: ((x.astype(int) & 0xfff) ^ 0x800) - 0x800
    w = words.ravel()
    i, q = s(w), s(w >> 16)
    f = min(1, (2045 - max(map(abs, dc))) / np.hypot(i, q).max())   # leave room for the offset
    i, q = np.round(i * f).astype(int) + dc[0], np.round(q * f).astype(int) + dc[1]
    write_buffer(((q & 0xfff) << 16 | (i & 0xfff)).tolist())


def play_samples(z, a, dc):
    for k in range(NS):
        wr(BUF + 4 * k, word(*dc))
    carrier_on(dc)
    r = paint(1, 2000, STATES["fast"])                              # does the fast timing work?
    carrier_off()
    if r["error"]:
        raise RuntimeError(f"player error {r['error']}: {ERRORS.get(r['error'], 'DMA stuck, run load.sh again')}")
    state = "slow" if r["late"] else "fast"
    print(f"clock state: {state}" + (" (stronger side copies; load.sh again may give the fast state)"
                                     if r["late"] else ""))
    upload(z[state], dc)
    print(f"painting at {a.freq} MHz", flush=True)
    carrier_on(dc)
    return paint(ROWS, a.repeats, STATES[state], a.pictures)


def play_tones(z, a):
    w = z["tones"]
    write_buffer(w.ravel().tolist())
    print(f"painting at {a.freq} MHz, {float(z['width']):.0f} MHz wide", flush=True)
    tone_on(0xc0700000 | int(w[0, 0]) & 0x30000)
    return paint(ROWS, a.repeats, TONE_PER, a.pictures, TONE_LIM, 1)


def main():
    global D
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("picture")
    p.add_argument("--freq", type=int, metavar="MHz", help="centre; default 2412, must be given for wide pictures")
    p.add_argument("--repeats", type=int, help="per row; default 200 (samples) or 8 (tones), "
                   "about 1.6 s per picture")
    p.add_argument("--pictures", type=int, default=1, help="1 to 10")
    p.add_argument("--dc", default="0,0", metavar="I,Q", help="constant offset against the centre line, "
                   "e.g. --dc=-820,243 (samples only)")
    a = p.parse_args()
    dc = tuple(int(x) for x in a.dc.split(","))
    z = np.load(a.picture)
    tones = "tones" in z
    a.repeats = a.repeats if a.repeats is not None else 8 if tones else 200
    sec = ROWS * a.repeats * (TONE_PER if tones else STATES["slow"]) * a.pictures / 128e6
    if len(dc) != 2 or max(map(abs, dc)) > 1700 or not 1 <= a.pictures <= 10 or a.repeats < 1 or sec > 11.5:
        p.error("limits: 10 pictures, 11.5 s in total, offset up to 1700")
    if any(s not in z or z[s].shape != (ROWS, NS) for s in (["tones"] if tones else STATES)):
        p.error("not made by paint.py")
    if tones:
        if a.freq is None:
            p.error("wide pictures need --freq")
        if any(dc):
            p.error("--dc works for pictures up to 3.5 MHz only")
        if (z["tones"] >> 30 != 3).any():
            p.error("bad tone words")
        lo, hi = occupied(z, a.freq)
        print(f"occupies about {lo:.0f} to {hi:.0f} MHz including the copies outside the picture")
        if not any(b[0] <= lo and hi <= b[1] for b in BANDS):
            p.error(f"this does not fit into one band {BANDS}: change --freq or use a narrower picture")
    a.freq = a.freq or 2412
    D = find_stick()
    claim()
    try:
        test_mode(a.freq)
        r = play_tones(z, a) if tones else play_samples(z, a, dc)
        print("done" if not (r["error"] or r["late"]) else f"problem: {r}")
    finally:
        for f in (carrier_off, lambda: at("mode 0")):               # never leave the transmitter on
            try:
                f()
            except Exception as e:
                print("cleanup:", e, file=sys.stderr)
    if rd(CTL0) or rd(CTL2):
        sys.exit("WARNING: transmitter still on, run load.sh stock")


if __name__ == "__main__":
    main()
