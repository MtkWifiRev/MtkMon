# make DRV=<path to the driver folder of Mtk79ICAP>: must be the source of the loaded driver
obj-m := txlock.o
DRV ?= /data/mediatek/Mtk79ICAP/driver
KDIR ?= /lib/modules/$(shell uname -r)/build
ccflags-y += -I$(DRV) -DCONFIG_MT76_LEDS -include linux/version.h

# setup_env.sh sets ARCH and CC for the firmware; the kernel build must not see them
KMAKE := env -u ARCH -u CC $(MAKE) -C $(KDIR) M=$(CURDIR)

all:
	$(KMAKE) DRV=$(DRV) modules
clean:
	$(KMAKE) clean
