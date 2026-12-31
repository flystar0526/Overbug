# Cross-compile the Overbug 2x3 GPIO keypad kernel module.
# Usage:
#   make -C driver KDIR=/path/to/linux-rpi-6.1
#   make -C driver clean

KDIR          ?=
ARCH          ?= arm64
CROSS_COMPILE ?= aarch64-linux-gnu-

.PHONY: all modules clean

define require_kdir
	@if [ -z "$(KDIR)" ] || [ ! -f "$(KDIR)/Makefile" ]; then \
		echo "Error: set KDIR to a valid rpi-6.1.y kernel tree (e.g. make driver KDIR=~/linux-rpi-6.1)" >&2; \
		exit 1; \
	fi
endef

all: modules

modules:
	$(require_kdir)
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)" ARCH="$(ARCH)" CROSS_COMPILE="$(CROSS_COMPILE)" modules

clean:
	rm -f *.o *.ko *.mod *.mod.c .*.cmd Module.symvers modules.order
	rm -rf .tmp_versions
