# SPDX-License-Identifier: GPL-2.0-only
# Standalone out-of-tree build for btpower.ko (QCA6390 / RMX3371 / spartan)
# sourced from CodeLinaro bt-kernel (LA.VENDOR.13.2.1.c25).

KDIR ?= $(CURDIR)/../../out/core
CORE_SRC ?= $(CURDIR)/../..
OUT_MODS ?= $(CURDIR)/../../out/bt-kernel

LLVM ?= 1
LLVM_IAS ?= 1
ARCH ?= arm64
CROSS_COMPILE ?= aarch64-linux-gnu-
STRIP ?= llvm-strip

.PHONY: all clean

all:
	@test -d "$(KDIR)" || { echo "error: KDIR does not exist: $(KDIR)" >&2; exit 2; }
	@test -d "$(CORE_SRC)" || { echo "error: CORE_SRC does not exist: $(CORE_SRC)" >&2; exit 2; }
	@mkdir -p "$(OUT_MODS)"
	$(MAKE) -C "$(CORE_SRC)" O="$(KDIR)" M="$(CURDIR)/pwr" \
		ARCH=$(ARCH) LLVM=$(LLVM) LLVM_IAS=$(LLVM_IAS) \
		CROSS_COMPILE=$(CROSS_COMPILE) modules
	@cp -f "$(CURDIR)/pwr/btpower.ko" "$(OUT_MODS)/btpower.unstripped.ko"
	@cp -f "$(CURDIR)/pwr/btpower.ko" "$(OUT_MODS)/btpower.ko"
	@$(STRIP) --strip-debug "$(OUT_MODS)/btpower.ko"
	@echo "Built: $(OUT_MODS)/btpower.ko"

clean:
	$(MAKE) -C "$(CORE_SRC)" O="$(KDIR)" M="$(CURDIR)/pwr" \
		ARCH=$(ARCH) LLVM=$(LLVM) LLVM_IAS=$(LLVM_IAS) \
		CROSS_COMPILE=$(CROSS_COMPILE) clean
	@rm -f "$(CURDIR)/pwr/Module.symvers" "$(CURDIR)/pwr/modules.order"
