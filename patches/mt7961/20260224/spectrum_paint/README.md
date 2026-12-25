# spectrum_paint: draw pictures into a waterfall with an MT7921AU stick

Firmware patch for MT7961 build 20260224 plus small host tools. The stick transmits
a picture that shows up in the waterfall of an SDR receiver. There are two modes; the width
given to `paint.py` selects one:

| | Narrow | Wide |
|---|---|---|
| Width | 0.1 to 3.5 MHz | 5 to 80 MHz |
| Made of | I/Q samples | single tones, one after another |
| Columns | about 125 at 2 MHz, 16 kHz each | up to 95, 0.2 to 0.8 MHz each |
| Rows | 128 | 128 |
| Line in the centre | can be cancelled | stays |

**This transmits a raw signal.** It does not listen before sending. Use a frequency you
are allowed to use. The tools never raise the transmit gain.

**A wide picture occupies much more than its width,** because of copies outside the picture
(see "Known limits"): about 60 MHz for a 20 MHz picture, 120 MHz for 40 MHz, 160 MHz for 80 MHz.
`play.py` prints the range and refuses to send if it does not fit into the 2.4 GHz or the
5 GHz band. It does not know the rules of your country.

## Build

```
source ./setup_env.sh                                  # in the repository root
cd patches/mt7961/20260224/spectrum_paint && make
make -C tools/txlock DRV=/path/to/Mtk79ICAP/driver     # must match the loaded driver
```

As for the other patches, the parts of the original firmware must have been extracted
(`make` in `firmwares/mt7961/20260224`).

## Use

As root, with the [Mtk79ICAP](https://github.com/MtkWifiRev/Mtk79ICAP) driver loaded:

```
insmod tools/txlock/txlock.ko
tools/load.sh                                    # load the image, then scan once
tools/paint.py tools/example.png out.npz 2.0     # bright = drawn, width in MHz
tools/play.py out.npz --freq 5785 --pictures 3
tools/paint.py tools/example.png wide.npz 80     # the same, 80 MHz wide
tools/play.py wide.npz --freq 5785 --pictures 3
rmmod txlock; tools/load.sh stock                # back to the installed firmware
```

**With the I/Q capture firmware:** `iq_dma_v67` or later (`../mt79icap`) contains the same player, and
the driver that belongs to it has the lock built in. Then neither this image nor `txlock` is needed:
run `tools/load.sh installed`, then `paint.py` and `play.py` as above. Run `load.sh installed` again
before receiving. Tested with a 2 MHz picture at 5785 MHz; wide pictures not yet with that firmware.

- `--repeats` sets the row time: 200 (narrow) or 8 (wide) = about 1.6 s per picture. At most
  10 pictures and 11.5 s per run.
- Receiver: tune to the same frequency, new lines at the top. Span about 6 MHz for a 2 MHz
  picture.
- The stick cannot be used for Wi-Fi until `load.sh stock`.
- `load.sh` never changes files in `/lib/firmware`.
- `paint.py` needs numpy and Pillow, `play.py` numpy.

## How it works

- `src/tx_paint.c`: the general DMA (`0x80010000`, set up by a ROM driver) copies words
  from SYSRAM to a register of the PHY's test pattern unit. The PHY accepts one write per
  237.5 or 250 ns, depending on the last chip reset. The CPU restarts the DMA for each repeat
  of a row at a fixed cycle count, using two channels in turn.
- **Narrow:** a word is one I/Q sample for `TXPTN_CTL_2` (`0x8308fc08`, 12 bit each), so 4.2 or
  4.0 M samples/s. A picture row is a cyclic waveform of 256 samples, one tone per bright column.
- **Wide:** a word sets the frequency of the chip's tone generator through `TXPTN_CTL_0`
  (`0x8308fc00`). A row visits its bright columns in random order, 12.8 us each. The generator
  has a phase counter with 96 positions per turn:

  | Bits of `CTL_0` | Meaning |
  |---|---|
  | 31, 30 | 1 = on. Must stay set while playing |
  | 23 | 1 = generator three times faster (not used here) |
  | 22-20 | level, each step halves it; 7 = silence (-42 dB) |
  | 17-16 | generator rate: 20 MHz x 2^n |
  | 14-8 | step, modulo 96. Frequency = step x rate / 96 |

- The limiter of the DMA releases words in pairs: the first is held for 0.23 us only, the second
  for the rest. That is why every tone is stored twice.
- `src/mem_agent.c`: mailbox in DLM; operation 4 starts the player.
- `../mt79icap` builds the same `src/tx_paint.c` with `TX_PAINT_WITH_ICAP`: it then refuses to play
  (error 5) while a capture is writing into the sample buffer.
- `src/sysram_layout.c`: reserves the 128 KiB sample buffer at `0xe0210000`.
- While it plays, interrupts are off and the chip answers nothing. `txlock` keeps the
  driver away meanwhile; a register read that times out makes it reset the stick.

## Known limits

- **Copies, narrow:** at +/-4 MHz (the sample rate), because the chip holds each sample. No
  filter setting was found that removes them. A narrower picture makes them weaker.
- **Copies, wide:** each tone has copies one generator rate away (20 MHz for pictures up to
  20 MHz, 40 up to 40, 80 up to 80). They lie outside the picture and are strongest next to it:
  measured -5 dB at 20 MHz width and -4 dB at 80 MHz. More than 80 MHz from the centre the
  chip filters them (-24 dB or weaker). Not measured for 40 MHz.
- **Line in the centre:** carrier leakage. In narrow pictures `--dc=I,Q` can cancel it, but the right values
  must be measured with a receiver and change with every reset or retuning. They were
  about 80-320 in size at 5785 MHz and 830-1190 at 2412 MHz.
- **Slow clock state (narrow only):** `play.py` reports it. The picture is fine, but further copies at
  half the sample rate are stronger. `load.sh` again may give the fast state.
- 5 GHz needs the Wi-Fi scan that `load.sh` does; without it the output is 16-28 dB weaker.
- **Never use bandwidth value 7 (`at_set 71 7`):** it crashed the stick until it was
  unplugged.

Tested on an MT7921AU USB stick, lowest gain, received with a HackRF: narrow at 2412 and
5785 MHz; wide at 5785 MHz with 20, 40 and 80 MHz (contrast 25 to 29 dB).
