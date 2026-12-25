#!/bin/bash
# load.sh         load the image built in this patch folder into the stick, then scan once
# load.sh stock   load the installed firmware again, then scan once (also: load.sh installed;
#                 needed before and after transmitting with the I/Q firmware iq_dma_v67)
# The files in /lib/firmware are never changed. Run as root.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd); NAME=WIFI_RAM_CODE_MT7961_1.bin
FW=/run/spectrum_paint; P=/sys/module/firmware_class/parameters/path
USBIF=(/sys/bus/usb/drivers/mt7921u/*:*)
[ ${#USBIF[@]} = 1 ] && [ -d "${USBIF[0]}/ieee80211" ] || { echo "need exactly one mt7921u stick"; exit 1; }
D=/sys/kernel/debug/ieee80211/$(ls "${USBIF[0]}/ieee80211")/mt76; IF=$(ls "${USBIF[0]}/net")
OLD=$(tr -d '\0\n' < $P)
trap 'if [ -n "$OLD" ]; then echo -n "$OLD" > $P; else printf "\0" > $P; fi' EXIT

if [ "$1" = stock ] || [ "$1" = installed ]; then
	[ "$OLD" = $FW ] && OLD=; printf '\0' > $P
else
	[ -f "$HERE/$NAME" ] || { echo "run make first"; exit 1; }
	mkdir -p $FW/mediatek; cp "$HERE/$NAME" $FW/mediatek/
	echo -n $FW > $P
fi
echo "mode 0" > $D/spectrum/ctrl; sleep .5
# A monitor interface (I/Q receiver) cannot scan.
ip link set $IF down; iw dev $IF set type managed || true
echo 1 > $D/chip_reset; sleep 5
dmesg | grep "WM Firmware Version" | tail -1
# Without a scan between reset and test mode the 5 GHz output is 16-28 dB weaker.
ip link set $IF up; sleep .7
echo "scan: $(iw dev $IF scan 2>/dev/null | grep -c ^BSS) networks"
ip link set $IF down
