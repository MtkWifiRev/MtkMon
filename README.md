# MtkMon

Write firmware patches for MediaTek Wi-Fi chips in C. Based on [Nexmon](https://github.com/seemoo-lab/nexmon).

**Warning:** patched firmware may damage your device. Use at your own risk.

## Patches

| Chip | Patch (in `patches/`) | What it does |
|---|---|---|
| mt7915 | `mt7915/20240429/first_patch` | Hello world: prints to the firmware log |
| mt7981 | `mt7981/20221208/first_patch` | Hello world, loaded through the ROM patch |
| mt7961 (MT7921AU) | `mt7961/20260224/mt79icap` | I/Q capture and the `spectrum_paint` transmit player, for the [Mtk79ICAP](https://github.com/MtkWifiRev/Mtk79ICAP) driver |
| mt7961 (MT7921AU) | `mt7961/20260224/spectrum_paint` | Draws pictures into a waterfall, up to 80 MHz wide, see its [README](patches/mt7961/20260224/spectrum_paint/README.md) |

The other patches (mt6769 and mt7961/20240826) are old experiments and do not build at the moment.

## Setup (once)

You need x86-64 Linux. On Debian/Ubuntu:

```sh
sudo apt install build-essential curl gawk python3 xxd xz-utils libgmp-dev libmpfr-dev libmpc-dev
```

In the root of this repository:

```sh
make -C buildtools             # downloads the toolchain, builds the GCC plugin
make -C buildtools/all_gen     # firmware splitter, needed for mt7961
make -C buildtools/PatchIncorporator PatchIncorporator     # needed for mt7981
```

## Build a patch

In the root of this repository, with mt7915 as the example:

```sh
source setup_env.sh                    # once per shell
make -C firmwares/mt7915/20240429      # once: splits the original firmware
cd patches/mt7915/20240429/first_patch
make
```

For another patch, change the chip and version in both paths. The result is in the patch folder:

| Chip | Output | Replaces in `/lib/firmware/mediatek/` |
|---|---|---|
| mt7915 | `mt7915_mod_wm.bin` | `mt7915_wm.bin` |
| mt7981 | `final_ram_fw.bin` and `final_rom_fw.bin` | `mt7981_wm.bin` and `mt7981_rom_patch.bin` |
| mt7961 | `WIFI_RAM_CODE_MT7961_1.bin` | `WIFI_RAM_CODE_MT7961_1.bin` |

To install, back up the original file on the device, copy the new one over it, and reload the driver or reboot. `spectrum_paint` has its own loader and needs no install.

## Write your own patch

Copy an existing patch folder, keep it next to the original, and edit the files in `src/`. `at(...)` sets the firmware address to patch. Addresses of firmware functions you want to call go in `patches/common/wrapper.c`.

## Credits

- CRC algorithm by [Shuffle](https://github.com/shuffle2)
- PatchIncorporator by Edoardo Mantovani
