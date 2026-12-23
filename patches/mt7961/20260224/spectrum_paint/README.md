# spectrum_paint: draw pictures into a waterfall with an MT7921AU stick

Firmware patch for MT7961 build 20260224 plus small host tools. The stick transmits
a picture that shows up in the waterfall of an SDR receiver: up to 128 rows, 2 MHz wide,
about 125 columns.

**This transmits a raw signal.** It does not listen before sending. Use a frequency you
are allowed to use. The tools never raise the transmit gain.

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
rmmod txlock; tools/load.sh stock                # back to the installed firmware
```

- `--repeats` sets the row time: 200 = 1.6 s per picture. At most 10 pictures and
  11.5 s per run.
- Receiver: tune to the same frequency, span about 6 MHz, new lines at the top.
- The stick cannot be used for Wi-Fi until `load.sh stock`.
- `load.sh` never changes files in `/lib/firmware`.
- `paint.py` needs numpy and Pillow, `play.py` numpy.

## How it works

- `src/tx_paint.c`: the general DMA (`0x80010000`, set up by a ROM driver) copies samples
  from SYSRAM to the test register `TXPTN_CTL_2` (`0x8308fc08`, 12-bit I and Q). The PHY
  accepts one write per 237.5 or 250 ns, so 4.2 or 4.0 M samples/s, depending on the last
  chip reset.
- A picture row is a cyclic waveform of 256 samples, one tone per bright column. The CPU
  restarts the DMA for each repeat at a fixed cycle count, using two channels in turn.
- `src/mem_agent.c`: mailbox in DLM; operation 4 starts the player.
- `src/sysram_layout.c`: reserves the 128 KiB sample buffer at `0xe0210000`.
- While it plays, interrupts are off and the chip answers nothing. `txlock` keeps the
  driver away meanwhile; a register read that times out makes it reset the stick.

## Known limits

- **Copies at +/-4 MHz** (the sample rate): the chip holds each sample. No filter setting
  was found that removes them. A narrower picture makes them weaker.
- **Line in the centre:** carrier leakage. `--dc=I,Q` can cancel it, but the right values
  must be measured with a receiver and change with every reset or retuning. They were
  about 80-320 in size at 5785 MHz and 830-1190 at 2412 MHz.
- **Slow clock state:** `play.py` reports it. The picture is fine, but further copies at
  half the sample rate are stronger. `load.sh` again may give the fast state.
- 5 GHz needs the Wi-Fi scan that `load.sh` does; without it the output is 16-28 dB weaker.
- **Never use bandwidth value 7 (`at_set 71 7`):** it crashed the stick until it was
  unplugged.

Tested on an MT7921AU USB stick at 2412 and 5785 MHz, lowest gain, received with a HackRF.
