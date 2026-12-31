# Cross-compile the minimal Raspberry Pi 3B+ arm64 kernel.
# Usage:
#   make -C kernel KDIR=/path/to/linux-rpi-6.1
#   make -C kernel clean KDIR=/path/to/linux-rpi-6.1

KDIR          ?=
ARCH          ?= arm64
CROSS_COMPILE ?= aarch64-linux-gnu-
JOBS          ?= $(shell nproc)

KBUILD := $(MAKE) -C "$(KDIR)" ARCH="$(ARCH)" CROSS_COMPILE="$(CROSS_COMPILE)"

.PHONY: all build clean

define require_kdir
	@if [ -z "$(KDIR)" ] || [ ! -f "$(KDIR)/Makefile" ]; then \
		echo "Error: set KDIR to a valid rpi-6.1.y kernel tree (e.g. make kernel KDIR=~/linux-rpi-6.1)" >&2; \
		exit 1; \
	fi
endef

all: build

build:
	$(require_kdir)
	cp .config "$(KDIR)/.config"
	$(KBUILD) olddefconfig
	$(KBUILD) -j$(JOBS) Image modules

clean:
	$(require_kdir)
	$(KBUILD) clean
