# Everything builds in Docker. `make` produces out/sdcard.img, ZyperOS on the
# base Pixel 2 system, ready to write to a card at sector 0. `make base`
# produces out/sdcard-base.img, the base system alone.
IMAGE := plastron-builder
VOLUME := plastron-work
# The x86 packing step runs on the same Debian the builder starts from
BASE_IMAGE := debian@sha256:3783cc01769c7b2b1b83a5c5ad96c815348e28ed7da68e2e3687004faa906251
# plastron lives in ZyperOS's repository, in plastron/: ZyperOS is the folder
# above, mounted read-only (the zyperos package leaves plastron/ out of its
# copy); Diatom is its diatom/ folder.
ZYPEROS_SRC ?= $(abspath $(CURDIR)/..)
# The checkout git calls the main one: in a worktree, the files git ignores
# (the cores, the ScreenScraper pair) are only there
ZYPEROS_MAIN := $(shell git -C $(ZYPEROS_SRC) worktree list --porcelain 2>/dev/null | sed -n '1s/^worktree //p')
# The libretro cores ZyperOS ships, which its mk/fetch-vendor.sh downloads,
# hash-pinned, into the main checkout's vendor/ (ignored by git, so a worktree
# has none of its own)
ZYPEROS_VENDOR ?= $(or $(ZYPEROS_MAIN),$(ZYPEROS_SRC))/vendor
# ZyperOS's ScreenScraper developer pair, compiled into the launcher as on the
# Brick (read by the zyperos package). Ignored by git and kept out of the
# source copy the build makes, so it is mounted on its own; without it the
# pair comes out empty and the build carries on.
ZYPEROS_SS_ENV ?= $(or $(ZYPEROS_MAIN),$(ZYPEROS_SRC))/.screenscraper.env
SOURCES := -v $(ZYPEROS_SRC):/zyperos:ro -v $(ZYPEROS_VENDOR):/zyperos-vendor:ro \
	$(if $(wildcard $(ZYPEROS_SS_ENV)),-v $(ZYPEROS_SS_ENV):/zyperos-ss.env:ro)
# The developer's SSH key for a development image (board/*/post-build.sh):
# local/authorized_keys, which git ignores, so a worktree has none of its own.
# The main checkout's then, so a development build from a worktree is not one
# nobody can sign in to, on the cable or over Wi-Fi. A release takes the key
# out whichever it is, and QEMU's image never keeps one.
DEV_KEYS := $(if $(wildcard $(CURDIR)/local/authorized_keys),,$(wildcard $(ZYPEROS_MAIN)/plastron/local/authorized_keys))
SOURCES += $(if $(DEV_KEYS),-v $(DEV_KEYS):/plastron-keys/authorized_keys:ro)
# Which plastron builds, and who: build.sh writes the first beside its output,
# for the SDK make sdk packs from it, and a build waiting on the same output
# shows the second (scripts/lock.sh)
PLASTRON_COMMIT := $(shell git describe --always --dirty --abbrev=12 2>/dev/null || echo unknown)
STAMP := -e PLASTRON_COMMIT=$(PLASTRON_COMMIT) -e "PLASTRON_WHO=$(USER) with plastron $(PLASTRON_COMMIT)"
# DEV=1, the development setting: the output's builds go through ccache and
# build again every input that changed, which Buildroot alone does not watch
# (scripts/build.sh says what it built and what it took as it was). Off
# unless asked for; an output keeps it once set, and leaves it with DEV=0
# CLEAN=1. Never for a release. CLEAN=1 empties the kept output first: after
# a change to the toolchain or the architecture (a development build stops
# and says so), or when what an image carries must not depend on what was
# built before it.
STAMP += -e PLASTRON_CLEAN=$(CLEAN) -e PLASTRON_DEV=$(filter 0 1,$(DEV))
# A build's container ends when its docker run is stopped (ZyperOS's
# tools/release.sh stops a lane's so). Without --init the container's first
# process is its PID 1, which ignores the SIGTERM that docker run passes
# on, and the build goes on with nothing waiting for it
DOCKER_RUN := docker run --rm -t --init $(STAMP) -v $(CURDIR):/src:ro $(SOURCES) -v $(VOLUME):/work $(IMAGE)

.PHONY: gauge-check rtl8188eu-link-check charge-limit-check gauge-word-check charger-input-check battery-temp-check charge-full-check battery-level-check start-soc-check push all builder volume cores image base lib32 qemu sdk sdk-toolchain brick brick-fetch brick-inputs brick-kernel smartpro smartpro-kernel brick-bootloader smartpro-bootloader smartpros smartpros-fetch smartpros-inputs smartpros-kernel smartpros-bootloader brick-probe r36s r36s-kernel rg35xxsp rg35xxsp-kernel rg35xxsp-bootloader kernel-config kernel-config-check g350 g350-kernel bootloader shell linux-rebuild copy-out clean-output release release-pixel2 release-brick release-r36s release-g350 release-smartpros release-rg35xxsp release-qemu third-party third-party-r36s third-party-g350 third-party-smartpros third-party-rg35xxsp

all: image

builder:
	docker build -q -t $(IMAGE) docker

# The small cores ZyperOS builds rather than fetches (its
# mk/build-small-cores.sh): one that its systems.cfg names and ZYPEROS_VENDOR
# lacks is built there before a card is made, since mk/payload.sh refuses a
# card without it; with none missing this only looks, Docker never started.
# Before them a new card's free games (mk/starter.sh): an image lays them out
# at its very end (board/zyperos/post-image-slots.sh)
cores:
	VENDOR_DIR="$(ZYPEROS_VENDOR)" sh $(ZYPEROS_SRC)/mk/starter.sh --have
	ZYPEROS_VENDOR=$(ZYPEROS_VENDOR) sh $(ZYPEROS_SRC)/mk/build-small-cores.sh --missing

# The volume is created owned by root; the build runs as uid 1000
volume:
	docker volume create $(VOLUME) >/dev/null
	docker run --rm -v $(VOLUME):/work --user root $(IMAGE) chown 1000:1000 /work

image: builder volume cores
	$(DOCKER_RUN) sh /src/scripts/build.sh
	$(MAKE) copy-out

base: builder volume
	docker run --rm -t $(STAMP) -e FLAVOR=base -v $(CURDIR):/src:ro $(SOURCES) -v $(VOLUME):/work $(IMAGE) sh /src/scripts/build.sh
	$(MAKE) copy-out OUTPUT=output-base CARD=sdcard-base.img

# The 32-bit ARM libraries alone (configs/lib32_defconfig), in output-lib32,
# no image: the RK3326 images' builds make their own, beside their output
# (package/lib32, scripts/build.sh)
lib32: builder volume
	docker run --rm -t $(STAMP) -e FLAVOR=lib32 -v $(CURDIR):/src:ro $(SOURCES) -v $(VOLUME):/work $(IMAGE) sh /src/scripts/build.sh

# ZyperOS on QEMU's arm64 virt machine, standing in for the Pixel 2
# (configs/qemu_defconfig, docs/qemu.md), in output-qemu: out/qemu/sdcard.img,
# the kernel, out/qemu/Image, and U-Boot, out/qemu/u-boot.bin
# (scripts/build-qemu-uboot.sh), which QEMU starts and which boots the card's
# system slots as the Pixel 2's does. ZyperOS's tools/qemu-run.sh boots them,
# one VM per caller on its own copy of the card.
qemu: builder volume cores
	docker run --rm -t $(STAMP) -e FLAVOR=qemu -v $(CURDIR):/src:ro $(SOURCES) -v $(VOLUME):/work $(IMAGE) sh /src/scripts/build.sh
	$(DOCKER_RUN) sh /src/scripts/build-qemu-uboot.sh
	mkdir -p out/qemu
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro -v $(CURDIR)/out/qemu:/out --user root $(IMAGE) \
		sh -c '. /src/scripts/lock.sh && plastron_lock /work/output-qemu -s && plastron_lock /work/qemu-uboot -s && \
		cp --sparse=never /work/output-qemu/images/sdcard.img /work/output-qemu/images/Image /work/qemu-uboot/u-boot.bin /out/ && \
		chown $(shell id -u):$(shell id -g) /out/sdcard.img /out/Image /out/u-boot.bin'
	@ls -l out/qemu

# The TrimUI Brick's system (configs/brick_defconfig), in output-brick.
# Imagination's GPU libraries for it are closed and never committed: they
# come from BRICK_GPU, the userspace half of DDK 1.19@6345021 as TrimUI ships
# it (lib64/ and include/), mounted at /brick-gpu.
BRICK_GPU ?= $(HOME)/brick-runtime/gpu-ddk-1.19
# And XRadio's firmware for its XR829 Wi-Fi and Bluetooth chip, closed the same
# way: from BRICK_XR829, mounted at /brick-xr829 (package/xr829-firmware)
BRICK_XR829 ?= $(HOME)/brick-runtime/xr829
# The builder's own copy of them, fetched from their publisher and checked
# (scripts/fetch-brick-inputs.sh): once, before the first make brick
brick-fetch:
	BRICK_GPU=$(BRICK_GPU) BRICK_XR829=$(BRICK_XR829) sh scripts/fetch-brick-inputs.sh

# The closed parts the Brick's build needs, there before it starts
brick-inputs:
	@[ -d "$(BRICK_GPU)/lib64" ] || { echo "no GPU libraries in $(BRICK_GPU): the Brick needs" \
		"Imagination's PowerVR DDK 1.19@6345021 userspace libraries for the GE8300," \
		"which plastron doesn't include (buildroot/package/pvr-ge8300/Config.in" \
		"says which files and where they go; make brick-fetch fetches them)" >&2; exit 1; }
	@[ -f "$(BRICK_XR829)/fw_xr829.bin" ] || { echo "no XR829 firmware in $(BRICK_XR829): the" \
		"Brick's Wi-Fi needs XRadio's firmware files, which plastron doesn't include" \
		"(buildroot/package/xr829-firmware/Config.in says which and where from; make brick-fetch" \
		"fetches them)" >&2; exit 1; }
BRICK_RUN := docker run --rm -t --init $(STAMP) -v $(CURDIR):/src:ro $(SOURCES) \
	-v $(BRICK_GPU):/brick-gpu:ro -v $(BRICK_XR829):/brick-xr829:ro -v $(VOLUME):/work $(IMAGE)
# Its kernel and modules come from make brick-kernel, in this volume.
brick: builder volume brick-inputs cores
	@docker run --rm -v $(VOLUME):/work $(IMAGE) test -f /work/brick-kernel/images/pvrsrvkm.ko || \
		{ echo "no Brick kernel modules yet: make brick-kernel first" >&2; exit 1; }
	$(BRICK_RUN) env FLAVOR=brick sh /src/scripts/build.sh $(BRICK_TARGET)
	$(if $(BRICK_TARGET),,$(MAKE) copy-out OUTPUT=output-brick CARD=brick-sdcard.img)

# The TrimUI Smart Pro's system (configs/smartpro_defconfig: the Brick's with
# its own device), in output-smartpro, with the Brick's closed files. Its
# kernel and modules come from make smartpro-kernel, in this volume.
smartpro: builder volume brick-inputs cores
	@docker run --rm -v $(VOLUME):/work $(IMAGE) test -f /work/smartpro-kernel/images/pvrsrvkm.ko || \
		{ echo "no Smart Pro kernel modules yet: make smartpro-kernel first" >&2; exit 1; }
	$(BRICK_RUN) env FLAVOR=smartpro sh /src/scripts/build.sh $(SMARTPRO_TARGET)
	$(if $(SMARTPRO_TARGET),,$(MAKE) copy-out OUTPUT=output-smartpro CARD=smartpro-sdcard.img)

# The TrimUI Smart Pro S's system (configs/smartpros_defconfig), in
# output-smartpros. ARM's Mali-G57 library is closed and never committed: it
# comes from SMARTPROS_GPU (lib64/ and include/), mounted at /smartpros-gpu;
# the AIC8800D80's firmware, linux-firmware's, from SMARTPROS_AIC, at
# /smartpros-aic. make smartpros-fetch fetches and checks both
# (scripts/fetch-smartpros-inputs.sh). Its kernel and modules come from make
# smartpros-kernel, in this volume.
SMARTPROS_GPU ?= $(HOME)/smartpros-runtime/mali-g57
SMARTPROS_AIC ?= $(HOME)/smartpros-runtime/aic8800d80
smartpros-fetch:
	SMARTPROS_GPU=$(SMARTPROS_GPU) SMARTPROS_AIC=$(SMARTPROS_AIC) sh scripts/fetch-smartpros-inputs.sh

smartpros-inputs:
	@[ -f "$(SMARTPROS_GPU)/lib64/libmali.so.0.32.0" ] || { echo "no Mali library in $(SMARTPROS_GPU):" \
		"the Smart Pro S needs ARM's Mali-G57 driver, which plastron doesn't include" \
		"(buildroot/package/mali-g57/Config.in; make smartpros-fetch fetches it)" >&2; exit 1; }
	@[ -f "$(SMARTPROS_AIC)/fmacfw_8800d80_u02.bin" ] || { echo "no AIC8800 firmware in $(SMARTPROS_AIC):" \
		"make smartpros-fetch fetches it (buildroot/package/aic8800-firmware/Config.in)" >&2; exit 1; }
SMARTPROS_RUN := docker run --rm -t --init $(STAMP) -v $(CURDIR):/src:ro $(SOURCES) \
	-v $(SMARTPROS_GPU):/smartpros-gpu:ro -v $(SMARTPROS_AIC):/smartpros-aic:ro -v $(VOLUME):/work $(IMAGE)
smartpros: builder volume smartpros-inputs cores
	@docker run --rm -v $(VOLUME):/work $(IMAGE) test -f /work/smartpros-kernel/images/aic8800_bsp.ko || \
		{ echo "no Smart Pro S kernel modules yet: make smartpros-kernel first" >&2; exit 1; }
	$(SMARTPROS_RUN) env FLAVOR=smartpros sh /src/scripts/build.sh $(SMARTPROS_TARGET)
	$(if $(SMARTPROS_TARGET),,$(MAKE) copy-out OUTPUT=output-smartpros CARD=smartpros-sdcard.img)

# ZyperOS on the R36S, a test card (ZyperOS's docs/devices/r36s.md): the
# Pixel 2's system with the R36S's kernel, device trees, card and launcher
# (FLAVOR=r36s, configs/r36s_defconfig), in output-r36s, out/r36s-sdcard.img.
# Its bootloader is the Pixel 2's (board/px2/bootloader), as the Pixel 2's
# image has it. On four CPUs (R36S_CPUS, docker's --cpuset-cpus), so a build
# leaves the computer room for the rest.
R36S_CPUS ?= 0-3
r36s: builder volume cores
	docker run --rm -t --cpuset-cpus=$(R36S_CPUS) $(STAMP) -v $(CURDIR):/src:ro $(SOURCES) \
		-v $(VOLUME):/work $(IMAGE) env FLAVOR=r36s sh /src/scripts/build.sh $(R36S_TARGET)
	$(if $(R36S_TARGET),,$(MAKE) copy-out OUTPUT=output-r36s CARD=r36s-sdcard.img)

# ZyperOS on the BatleXP G350 (ZyperOS's docs/devices/g350.md): the Pixel 2's
# RK3326 system with the G350's kernel, device trees, panel overlays, card and
# launcher (FLAVOR=g350, configs/g350_defconfig), into out/g350-sdcard.img.
G350_CPUS ?= 0-3
g350: builder volume cores
	docker run --rm -t --cpuset-cpus=$(G350_CPUS) $(STAMP) -v $(CURDIR):/src:ro $(SOURCES) \
		-v $(VOLUME):/work $(IMAGE) env FLAVOR=g350 sh /src/scripts/build.sh $(G350_TARGET)
	$(if $(G350_TARGET),,$(MAKE) copy-out OUTPUT=output-g350 CARD=g350-sdcard.img)

# The BatleXP G350's kernel and device trees alone, into out/g350-kernel.
g350-kernel: builder volume
	docker run --rm -t --cpus=$(or $(JOBS),4) -e JOBS=$(or $(JOBS),4) $(STAMP) -v $(CURDIR):/src:ro \
		-v $(VOLUME):/work $(IMAGE) sh /src/scripts/build-g350-kernel.sh
	rm -rf out/g350-kernel && mkdir -p out/g350-kernel
	docker run --rm -v $(VOLUME):/work:ro $(IMAGE) tar -C /work/g350-kernel/images -cf - . | tar -C out/g350-kernel -xf -

# The R36S's kernel and device tree (docs/devices/r36s.md), a start: the
# Pixel 2's kernel and config with board/r36s's fragment, ROCKNIX's R36S
# device tree, built by scripts/build-r36s-kernel.sh into the volume's
# r36s-kernel/images and copied to out/r36s-kernel. No image boots it yet.
# Four jobs at most: JOBS=N for more.
r36s-kernel: builder volume
	docker run --rm -t --cpus=$(or $(JOBS),4) -e JOBS=$(or $(JOBS),4) $(STAMP) -v $(CURDIR):/src:ro \
		-v $(VOLUME):/work $(IMAGE) sh /src/scripts/build-r36s-kernel.sh
	rm -rf out/r36s-kernel && mkdir -p out/r36s-kernel
	docker run --rm -v $(VOLUME):/work:ro $(IMAGE) tar -C /work/r36s-kernel/images -cf - . | tar -C out/r36s-kernel -xf -

# board/px2/linux.config, which the Pixel 2's and the R36S's kernels are
# built from, made again from linux.config.rocknix and linux-px2.config by
# scripts/kernel-config.sh: after a change to either, or to a kernel patch's
# Kconfig. kernel-config-check makes it in the container alone and fails,
# with the difference, unless it is the committed one. Both unpack the
# kernel into the container's memory (a tmpfs), not into the volume.
KERNEL_CONFIG_RUN := docker run --rm --tmpfs /tmp:exec,size=4g -v $(VOLUME):/work:ro
kernel-config: builder volume
	$(KERNEL_CONFIG_RUN) -v $(CURDIR):/src $(IMAGE) sh /src/scripts/kernel-config.sh
kernel-config-check: builder volume
	$(KERNEL_CONFIG_RUN) -v $(CURDIR):/src:ro $(IMAGE) sh /src/scripts/kernel-config.sh --check

# The TrimUI Brick's kernel and the modules it loads: Allwinner's Linux 4.9
# with board/brick/linux/patches, built by scripts/build-brick-kernel.sh in
# docker/brick-kernel (the GCC 10 that kernel needs) into the volume's
# brick-kernel/images, where make brick takes the modules from
BRICK_KERNEL_IMAGE := plastron-brick-kernel
brick-kernel: volume
	docker build -q -t $(BRICK_KERNEL_IMAGE) docker/brick-kernel
	docker run --rm --init -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_KERNEL_IMAGE) \
		sh /src/scripts/build-brick-kernel.sh

# The TrimUI Smart Pro's, the same way: the Brick's patches, then
# board/smartpro/linux/patches (smartpro_defconfig, its panels) and its
# device tree, into the volume's smartpro-kernel/images
smartpro-kernel: volume
	docker build -q -t $(BRICK_KERNEL_IMAGE) docker/brick-kernel
	docker run --rm --init -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_KERNEL_IMAGE) \
		sh /src/scripts/build-brick-kernel.sh smartpro

# The TrimUI Brick's boot loader: TF-A's BL31 and U-Boot, built by
# scripts/build-brick-bootloader.sh in docker/brick-boot (the GCC 14 it was
# tested with) into buildroot/board/brick/bootloader/u-boot-sunxi-with-spl.bin,
# which goes 128 KiB into the card. Rarely needed: the result is committed.
BRICK_BOOT_IMAGE := plastron-brick-boot
brick-bootloader: volume
	docker build -q -t $(BRICK_BOOT_IMAGE) docker/brick-boot
	docker run --rm -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_BOOT_IMAGE) \
		sh /src/scripts/build-brick-bootloader.sh
	mkdir -p buildroot/board/brick/bootloader
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/buildroot/board/brick/bootloader:/out \
		--user root $(BRICK_BOOT_IMAGE) sh -c 'cp /work/brick-boot/u-boot-sunxi-with-spl.bin /out/ && \
		chown $(shell id -u):$(shell id -g) /out/u-boot-sunxi-with-spl.bin'
	@ls -l buildroot/board/brick/bootloader/u-boot-sunxi-with-spl.bin

# The TrimUI Smart Pro's, the same way: the Brick's U-Boot patches, then
# board/smartpro/u-boot/patches (its LPDDR4), into
# buildroot/board/smartpro/bootloader/u-boot-sunxi-with-spl.bin. Committed too.
smartpro-bootloader: volume
	docker build -q -t $(BRICK_BOOT_IMAGE) docker/brick-boot
	docker run --rm -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_BOOT_IMAGE) \
		sh /src/scripts/build-brick-bootloader.sh smartpro
	mkdir -p buildroot/board/smartpro/bootloader
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/buildroot/board/smartpro/bootloader:/out \
		--user root $(BRICK_BOOT_IMAGE) sh -c 'cp /work/smartpro-boot/u-boot-sunxi-with-spl.bin /out/ && \
		chown $(shell id -u):$(shell id -g) /out/u-boot-sunxi-with-spl.bin'
	@ls -l buildroot/board/smartpro/bootloader/u-boot-sunxi-with-spl.bin

# The RG35XX SP (Allwinner H700): ZyperOS on the Pixel 2's system with
# the SP's kernel, device tree, card and launcher (FLAVOR=rg35xxsp, configs/
# rg35xxsp_defconfig), in output-rg35xxsp, out/rg35xxsp-sdcard.img. Its boot
# loader comes from make rg35xxsp-bootloader; the kernel is built with the
# card, as every defconfig's, and make rg35xxsp-kernel checks it alone. On
# four CPUs (RG35XXSP_CPUS, docker's --cpuset-cpus), as the R36S is.
RG35XXSP_CPUS ?= 0-3
rg35xxsp: builder volume cores
	@[ -f buildroot/board/rg35xxsp/bootloader/u-boot-sunxi-with-spl.bin ] || \
		{ echo "no RG35XX SP boot loader yet: make rg35xxsp-bootloader first" >&2; exit 1; }
	docker run --rm -t --cpuset-cpus=$(RG35XXSP_CPUS) $(STAMP) -v $(CURDIR):/src:ro $(SOURCES) \
		-v $(VOLUME):/work $(IMAGE) env FLAVOR=rg35xxsp sh /src/scripts/build.sh $(RG35XXSP_TARGET)
	$(if $(RG35XXSP_TARGET),,$(MAKE) copy-out OUTPUT=output-rg35xxsp CARD=rg35xxsp-sdcard.img)

# The SP's kernel alone (scripts/build-rg35xxsp-kernel.sh): kernel.org 7.2.0
# with board/rg35xxsp/patches/linux and the port's config, fragment, dts and
# firmware, built into the volume's rg35xxsp-kernel and copied to
# out/rg35xxsp-kernel. A quick check: make rg35xxsp builds the whole card,
# with the same kernel in it. Four jobs at most: JOBS=N for more.
rg35xxsp-kernel: builder volume
	docker run --rm -t --cpus=$(or $(JOBS),4) -e JOBS=$(or $(JOBS),4) $(STAMP) -v $(CURDIR):/src:ro \
		-v $(VOLUME):/work $(IMAGE) sh /src/scripts/build-rg35xxsp-kernel.sh
	rm -rf out/rg35xxsp-kernel && mkdir -p out/rg35xxsp-kernel
	docker run --rm -v $(VOLUME):/work:ro $(IMAGE) \
		sh -c 'cd /work/rg35xxsp-kernel && tar -cf - Image *.dtb linux.config' | \
		tar -C out/rg35xxsp-kernel -xf -

# The SP's boot loader: TF-A's BL31 and U-Boot, built by scripts/
# build-rg35xxsp-bootloader.sh in docker/brick-boot (the GCC 14 it was tested
# with) into buildroot/board/rg35xxsp/bootloader/u-boot-sunxi-with-spl.bin,
# which goes 8 KiB into the card. Rarely needed: the result is committed.
rg35xxsp-bootloader: volume
	docker build -q -t $(BRICK_BOOT_IMAGE) docker/brick-boot
	docker run --rm -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_BOOT_IMAGE) \
		sh /src/scripts/build-rg35xxsp-bootloader.sh
	mkdir -p buildroot/board/rg35xxsp/bootloader
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/buildroot/board/rg35xxsp/bootloader:/out \
		--user root $(BRICK_BOOT_IMAGE) sh -c 'cp /work/rg35xxsp-boot/u-boot-sunxi-with-spl.bin /out/ && \
		chown $(shell id -u):$(shell id -g) /out/u-boot-sunxi-with-spl.bin'
	@ls -l buildroot/board/rg35xxsp/bootloader/u-boot-sunxi-with-spl.bin

# The TrimUI Smart Pro S's kernel: Allwinner's Linux 5.15 BSP for the A523
# with board/smartpros/linux (scripts/build-smartpros-kernel.sh), in the
# Brick's kernel container for its GCC 10, into the volume's
# smartpros-kernel/images: Image, smartpros.dtb and the modules
smartpros-kernel: volume
	docker build -q -t $(BRICK_KERNEL_IMAGE) docker/brick-kernel
	docker run --rm --init -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_KERNEL_IMAGE) \
		sh /src/scripts/build-smartpros-kernel.sh

# Its boot loader: TF-A's BL31 for the A523 and U-Boot, built by
# scripts/build-smartpros-bootloader.sh in docker/brick-boot into
# buildroot/board/smartpros/bootloader/u-boot-sunxi-with-spl.bin, which goes
# 128 KiB into the card. Rarely needed: the result is committed.
smartpros-bootloader: volume
	docker build -q -t $(BRICK_BOOT_IMAGE) docker/brick-boot
	docker run --rm -v $(CURDIR):/src:ro -v $(VOLUME):/work $(BRICK_BOOT_IMAGE) \
		sh /src/scripts/build-smartpros-bootloader.sh
	mkdir -p buildroot/board/smartpros/bootloader
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/buildroot/board/smartpros/bootloader:/out \
		--user root $(BRICK_BOOT_IMAGE) sh -c 'cp /work/smartpros-boot/u-boot-sunxi-with-spl.bin /out/ && \
		chown $(shell id -u):$(shell id -g) /out/u-boot-sunxi-with-spl.bin'
	@ls -l buildroot/board/smartpros/bootloader/u-boot-sunxi-with-spl.bin
# The Brick panel probe (board/brick/probe): a card that shows and saves which
# panel a Brick has, to hand to other Brick owners. Kernel and boot loader only,
# none of Imagination's libraries, so it can be shared. In out/. After make
# brick-kernel, and make or make brick for its compiler and image tools.
brick-probe: builder volume
	docker run --rm -v $(CURDIR):/src:ro -v $(VOLUME):/work $(IMAGE) sh /src/scripts/build-brick-probe.sh
	mkdir -p out
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/out:/out --user root $(IMAGE) \
		sh -c 'cp /work/brick-probe/brick-panel-probe.img /out/ && chown $(shell id -u):$(shell id -g) /out/brick-panel-probe.img'
	@ls -l out/brick-panel-probe.img

# The Pixel 2's bootloader: U-Boot built from source, with Rockchip's BL31,
# DDR init and miniloader from rkbin (pinned, checked by sha256), put
# together into buildroot/board/px2/bootloader/u-boot-px2.bin. Rarely needed:
# the result is committed, and `make` only uses it.
bootloader: builder volume
	$(DOCKER_RUN) sh /src/scripts/build-bootloader.sh
	docker run --rm --platform linux/amd64 -v $(CURDIR):/src -v $(VOLUME):/work \
		$(BASE_IMAGE) sh /src/scripts/pack-bootloader.sh

# The R36S's quick loader (buildroot/board/r36s/u-boot/quick): the same U-Boot
# with zyquick in it, into buildroot/board/r36s/bootloader/quick.bin. Committed
# too, and checked against the sums beside it
quickloader: bootloader
	$(DOCKER_RUN) sh /src/scripts/build-quickloader.sh
	docker run --rm --platform linux/amd64 -v $(CURDIR):/src -v $(VOLUME):/work \
		$(BASE_IMAGE) sh /src/scripts/pack-quickloader.sh

# Rebuild just the kernel after changing its config, patches or device tree
linux-rebuild: builder volume
	$(DOCKER_RUN) sh /src/scripts/build.sh linux-dirclean all
	$(MAKE) copy-out

# What a release carries, in out/release (scripts/release.sh): each device's
# image without the developer's SSH key, compressed, and the licenses and
# sources of everything in it, each built clean, then SHA256SUMS over all
# four, the one file ZyperOS Installer checks downloads against. The Brick's
# kernel and modules are built again from their patches first. The version is
# ZyperOS's, from its Makefile.
#
# The two devices build side by side: Buildroot builds one package at a time,
# much of it on one core, so one build leaves most of the machine idle. Each
# one's output goes to out/release-<device>.log, its end shown if it fails.
VERSION ?= $(shell sed -n 's/^VERSION ?= //p' $(ZYPEROS_SRC)/Makefile)
release: builder volume brick-inputs brick-kernel
	@[ -n "$(VERSION)" ] || { echo "no VERSION in $(ZYPEROS_SRC)/Makefile" >&2; exit 1; }
	docker run --rm -v $(VOLUME):/work --user root $(IMAGE) rm -rf /work/release/v$(VERSION)
	mkdir -p out
	$(MAKE) -j2 release-pixel2 release-brick VERSION=$(VERSION)
	docker run --rm -v $(VOLUME):/work $(IMAGE) sh -c 'cd /work/release/v$(VERSION) && sha256sum *.img.xz *.tar > SHA256SUMS && cat SHA256SUMS'
	rm -rf out/release
	mkdir -p out/release
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/out:/out --user root $(IMAGE) \
		sh -c 'cp /work/release/v$(VERSION)/* /out/release/ && chown -R $(shell id -u):$(shell id -g) /out/release'
	@ls -l out/release

# Each image's package list (buildroot/board/<board>/third-party-packages.md),
# made again from the last release build's manifest. Committed, and put on
# the card in the Licenses folder; make release stops when its build no
# longer matches the list
third-party:
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) sh -c 'l=/work/release-output-pixel2/legal-info; \
		python3 /src/scripts/third-party.py $$l/manifest.csv pixel2 $$(ls $$l/lib32/manifest.csv 2>/dev/null)' \
		> buildroot/board/px2/third-party-packages.md
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) python3 /src/scripts/third-party.py \
		/work/release-output-brick/legal-info/manifest.csv brick > buildroot/board/brick/third-party-packages.md

# The Smart Pro's, from its release build (make release-smartpro), on its own
third-party-smartpro:
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) python3 /src/scripts/third-party.py \
		/work/release-output-smartpro/legal-info/manifest.csv smartpro > buildroot/board/smartpro/third-party-packages.md

# The R36S's, from its release build (make release-r36s), on its own
third-party-r36s:
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) sh -c 'l=/work/release-output-r36s/legal-info; \
		python3 /src/scripts/third-party.py $$l/manifest.csv r36s $$(ls $$l/lib32/manifest.csv 2>/dev/null)' \
		> buildroot/board/r36s/third-party-packages.md

# The BatleXP G350's, from its release build (make release-g350), on its own
third-party-g350:
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) sh -c 'l=/work/release-output-g350/legal-info; \
		python3 /src/scripts/third-party.py $$l/manifest.csv g350 $$(ls $$l/lib32/manifest.csv 2>/dev/null)' \
		> buildroot/board/g350/third-party-packages.md

# The Anbernic RG35XX SP's, from its release build (make release-rg35xxsp),
# on its own
third-party-rg35xxsp:
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) python3 /src/scripts/third-party.py \
		/work/release-output-rg35xxsp/legal-info/manifest.csv rg35xxsp > buildroot/board/rg35xxsp/third-party-packages.md

# The TrimUI Smart Pro S's, from its release build (make release-smartpros),
# on its own
third-party-smartpros:
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro $(IMAGE) python3 /src/scripts/third-party.py \
		/work/release-output-smartpros/legal-info/manifest.csv smartpros > buildroot/board/smartpros/third-party-packages.md

release-pixel2: cores
	@mkdir -p out
	$(DOCKER_RUN) sh /src/scripts/release.sh $(VERSION) pixel2 > out/release-pixel2.log 2>&1 || \
		{ tail -30 out/release-pixel2.log; exit 1; }

# The R36S's, on the Pixel 2's system (board/r36s): its kernel is built in
# Buildroot, as the Pixel 2's
release-r36s: cores
	@mkdir -p out
	$(DOCKER_RUN) sh /src/scripts/release.sh $(VERSION) r36s > out/release-r36s.log 2>&1 || \
		{ tail -30 out/release-r36s.log; exit 1; }

# The BatleXP G350's, on the Pixel 2's RK3326 system (board/g350)
release-g350: cores
	@mkdir -p out
	$(DOCKER_RUN) sh /src/scripts/release.sh $(VERSION) g350 > out/release-g350.log 2>&1 || \
		{ tail -30 out/release-g350.log; exit 1; }

# The Brick's closed files there first, as release has them (its kernel from
# make brick-kernel: board/brick/post-image.sh stops without it)
release-brick: brick-inputs cores
	@mkdir -p out
	$(BRICK_RUN) sh /src/scripts/release.sh $(VERSION) brick > out/release-brick.log 2>&1 || \
		{ tail -30 out/release-brick.log; exit 1; }

# The TrimUI Smart Pro's, for its releases from 1.1.1 and its test kits
# (ZyperOS's tools/release.sh): make smartpro-kernel first, as release-brick
# needs brick-kernel
release-smartpro: brick-inputs cores
	@mkdir -p out
	$(BRICK_RUN) sh /src/scripts/release.sh $(VERSION) smartpro > out/release-smartpro.log 2>&1 || \
		{ tail -30 out/release-smartpro.log; exit 1; }

# The TrimUI Smart Pro S's, for its releases from 1.1.2 (ZyperOS's
# tools/release.sh): make smartpros-kernel first, as release-brick needs
# brick-kernel; ARM's library to link against and the AIC8800's firmware as
# make smartpros has them (smartpros-inputs)
release-smartpros: smartpros-inputs cores
	@mkdir -p out
	@docker run --rm -v $(VOLUME):/work $(IMAGE) test -f /work/smartpros-kernel/images/aic8800_bsp.ko || \
		{ echo "no Smart Pro S kernel modules yet: make smartpros-kernel first" >&2; exit 1; }
	$(SMARTPROS_RUN) sh /src/scripts/release.sh $(VERSION) smartpros > out/release-smartpros.log 2>&1 || \
		{ tail -30 out/release-smartpros.log; exit 1; }

# The Anbernic RG35XX SP's, for its releases from 1.1.2 (ZyperOS's
# tools/release.sh): its kernel is built in Buildroot with the card, and its
# boot loader is committed (make rg35xxsp-bootloader), so nothing comes first
release-rg35xxsp: cores
	@mkdir -p out
	$(DOCKER_RUN) sh /src/scripts/release.sh $(VERSION) rg35xxsp > out/release-rg35xxsp.log 2>&1 || \
		{ tail -30 out/release-rg35xxsp.log; exit 1; }

# QEMU's image for a release, ZyperOS-v<VERSION>-qemu.tar.xz, and the
# sources of what only it has, ZyperOS-v<VERSION>-qemu-sources.tar
# (scripts/release-qemu.sh): built from empty as the devices' release images
# are, with no SSH key in it, into the volume's release/ beside theirs and
# out/release-qemu. ZyperOS's tools/release.sh builds it with the devices;
# its tools/qemu-image.sh builds it alone, to try.
release-qemu: builder volume
	@[ -n "$(VERSION)" ] || { echo "no VERSION in $(ZYPEROS_SRC)/Makefile" >&2; exit 1; }
	@mkdir -p out
	$(DOCKER_RUN) sh /src/scripts/release-qemu.sh $(VERSION) > out/release-qemu.log 2>&1 || \
		{ tail -30 out/release-qemu.log; exit 1; }
	rm -rf out/release-qemu
	mkdir -p out/release-qemu
	docker run --rm -v $(VOLUME):/work -v $(CURDIR)/out:/out --user root $(IMAGE) \
		sh -c 'cp /work/release/v$(VERSION)/ZyperOS-v$(VERSION)-qemu.tar.xz /work/release/v$(VERSION)/ZyperOS-v$(VERSION)-qemu-sources.tar /out/release-qemu/ && chown -R $(shell id -u):$(shell id -g) /out/release-qemu'
	@ls -l out/release-qemu

OUTPUT ?= output
CARD ?= sdcard.img
copy-out:
	mkdir -p out
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro -v $(CURDIR)/out:/out --user root $(IMAGE) \
		sh -c '. /src/scripts/lock.sh && plastron_lock /work/$(OUTPUT) -s && cp --sparse=never /work/$(OUTPUT)/images/sdcard.img /out/$(CARD) && chown $(shell id -u):$(shell id -g) /out/$(CARD)'
	@ls -l out/$(CARD)

# Put the last build's system on a GKD Pixel 2 on the USB cable, written by
# the device itself into the system slot it is not running, with that slot's
# kernel and device tree, on trial (scripts/px2-push.sh); BOOT=1 also
# boot.scr, LOADER=1 the bootloader (board/px2/bootloader/u-boot-px2.bin),
# both shared by the slots. Needs a development build's SSH key on the card
# already, and a card with two slots.
push:
	mkdir -p out/push
	docker run --rm -v $(VOLUME):/work -v $(CURDIR):/src:ro -v $(CURDIR)/out/push:/out --user root $(IMAGE) \
		sh -c '. /src/scripts/lock.sh && plastron_lock /work/output -s && \
		  cd /work/output/images && cp rootfs.squashfs Image rk3326s-gkd-pixel2.dtb boot.scr /out/ && \
		  sed -n "s/^version //p" /work/output/target/etc/zyperos/system > /out/system && \
		  chown $(shell id -u):$(shell id -g) /out/*'
	PX2_SYSTEM=$$(cat out/push/system) \
	$(if $(BOOT),PX2_BOOTSCR=out/push/boot.scr) \
	$(if $(LOADER),PX2_LOADER=buildroot/board/px2/bootloader/u-boot-px2.bin) \
		sh scripts/px2-push.sh out/push/rootfs.squashfs out/push/Image out/push/rk3326s-gkd-pixel2.dtb

# A cross SDK for building ZyperOS without this volume (scripts/sdk.sh): the
# toolchain and libraries of the last SDK_OUTPUT build, copied into a Docker
# volume of their own named by their contents, plastron-sdk-<SDK_NAME>-<id>,
# for ZyperOS's make px2-payload to mount read-only. This volume is only
# read, under its output's shared lock. Again after a build changes the
# system's libraries; one that changed nothing finds its SDK already there.
SDK_OUTPUT ?= output
SDK_NAME ?= px2
sdk: builder
	sh scripts/sdk.sh $(VOLUME) $(IMAGE) $(SDK_OUTPUT) $(SDK_NAME)

# The handhelds' C toolchain as one file of a release, for building an app
# without building ZyperOS (scripts/sdk-toolchain.sh): the compiler,
# binutils, the sysroot's glibc, SDL2 and SDL2_ttf, mksquashfs and
# unsquashfs, cut from the release build of SDK_TOOLCHAIN_OUTPUT and left
# relocatable as Buildroot's own `make sdk` leaves its tarball (run its
# relocate-sdk.sh where it is unpacked), with every package's license texts.
# Into out/sdk-toolchain: zyperos-sdk-toolchain-<VERSION>-linux-<cpu>.tar.xz
# and its .sha256, <cpu> being this computer's under Docker. The volume is
# only read, under the output's shared lock; it stops when the output is
# not VERSION's build. The catalog of apps builds every app with it.
SDK_TOOLCHAIN_OUTPUT ?= release-output-pixel2
sdk-toolchain: builder
	@[ -n "$(VERSION)" ] || { echo "no VERSION in $(ZYPEROS_SRC)/Makefile" >&2; exit 1; }
	mkdir -p out/sdk-toolchain
	docker run --rm --user root -v $(VOLUME):/work:ro -v $(CURDIR):/src:ro -v $(CURDIR)/out/sdk-toolchain:/out $(IMAGE) \
		sh -c 'sh /src/scripts/sdk-toolchain.sh /work/$(SDK_TOOLCHAIN_OUTPUT) $(VERSION) /out && chown -R $(shell id -u):$(shell id -g) /out'
	@ls -l out/sdk-toolchain

shell: builder volume
	docker run --rm -it -v $(CURDIR):/src:ro $(SOURCES) -v $(VOLUME):/work $(IMAGE) bash

clean-output:
	docker run --rm -v $(VOLUME):/work $(IMAGE) rm -rf /work/output

# The side lights' rules (package/gauge/src/lights.c), checked on this
# computer with its own compiler: no Docker, no device. Into a folder of its
# own, so two checks at once do not share a binary.
gauge-check:
	@d=$$(mktemp -d) && cc -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O1 -o $$d/gauge-check \
		buildroot/package/gauge/src/check.c buildroot/package/gauge/src/lights.c && \
		$$d/gauge-check; s=$$?; rm -f $$d/gauge-check; rmdir $$d; exit $$s

# The Pixel 2's charge limit (board/px2/charge-limit-check.c): the rule and
# the band taken out of its kernel patch as they stand, rk817_charge_limit
# and RK817_CHARGE_LIMIT_GAP, and run on this computer against a battery
# made of the Pixel 2's numbers, with ZyperOS's own CHARGE_LIMIT_GAP (the
# start the launcher writes) beside the driver's. No Docker, no kernel, no
# device. Into out/, which each checkout has its own of.
CHARGE_LIMIT_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-charge-limit.patch
CHARGE_LIMIT_OUT := out/charge-limit-check
# The TrimUI Brick's (board/brick/charge-limit-check.c), the same way, from
# its AXP2202 patch, with ZyperOS's CHARGE_LIMIT_GAP in src/device/brick.c
BRICK_CHARGE_LIMIT_PATCH := buildroot/board/brick/linux/patches/0047-AXP2202-a-charge-limit.patch
charge-limit-check:
	@mkdir -p $(CHARGE_LIMIT_OUT) && \
		{ sed -n 's/^+\(#define RK817_CHARGE_LIMIT_GAP\)/\1/p' $(CHARGE_LIMIT_PATCH) && \
		  sed -n 's/^#define CHARGE_LIMIT_GAP[[:space:]]/#define ZYPEROS_CHARGE_LIMIT_GAP /p' \
			$(ZYPEROS_SRC)/src/device/pixel2.c && \
		  sed -n '/^+static void rk817_charge_limit(/,/^+}/s/^+//p' $(CHARGE_LIMIT_PATCH); \
		} > $(CHARGE_LIMIT_OUT)/rule.c && \
		cc -std=c11 -Wall -Wextra -Werror -O1 -I$(CHARGE_LIMIT_OUT) -o $(CHARGE_LIMIT_OUT)/check \
			buildroot/board/px2/charge-limit-check.c && \
		$(CHARGE_LIMIT_OUT)/check && \
		{ sed -n 's/^+\(#define AXP2202_CHARGE_LIMIT_GAP\)/\1/p;s/^+\(#define AXP2202_IIN_HOLD\)/\1/p' $(BRICK_CHARGE_LIMIT_PATCH) && \
		  sed -n 's/^#define CHARGE_LIMIT_GAP[[:space:]]/#define ZYPEROS_CHARGE_LIMIT_GAP /p' \
			$(ZYPEROS_SRC)/src/device/brick.c && \
		  for f in axp2202_limit_hold axp2202_limit_let_go axp2202_limit_check; do \
			sed -n "/^+static [a-z]* $$f(/,/^+}/s/^+//p" $(BRICK_CHARGE_LIMIT_PATCH); \
		  done; \
		} > $(CHARGE_LIMIT_OUT)/brick-rule.c && \
		cc -std=c11 -Wall -Wextra -Werror -O1 -I$(CHARGE_LIMIT_OUT) -o $(CHARGE_LIMIT_OUT)/brick-check \
			buildroot/board/brick/charge-limit-check.c && \
		$(CHARGE_LIMIT_OUT)/brick-check

# The battery's temperature on the TrimUI Brick, Brick Pro and Smart Pro
# (board/brick/battery-temp-check.c): the driver's rule out of its kernel patch
# as it stands, against every pmu_ line of the two device trees (the Brick
# Pro's includes the Brick's). First that the driver goes by the rule, and that
# its older writes of the register, two on every start, are gone. No Docker, no
# kernel, no device. Into out/.
BATTERY_TEMP_PATCH := $(wildcard buildroot/board/brick/linux/patches/0086-*.patch)
BATTERY_TEMP_OUT := out/battery-temp-check
# The rule out of the patch and the trees' lines, into the folder $(1): what the
# Smart Pro asks of the cable goes by them too (charger-input-check)
define battery_temp_rule
mkdir -p $(1) && \
		{ sed -n 's/^+\(#define AXP2202_TS_\)/\1/p' $(BATTERY_TEMP_PATCH) && \
		  sed -n '/^+struct axp2202_ts[a-z_]* {/,/^+};/s/^+//p' $(BATTERY_TEMP_PATCH) && \
		  sed -n '/^+static const .*axp2202_ts_/,/^+};/s/^+//p' $(BATTERY_TEMP_PATCH) && \
		  for f in start temp read; do \
			sed -n "/^+static int axp2202_ts_$$f(/,/^+}/s/^+//p" $(BATTERY_TEMP_PATCH); \
		  done; \
		} > $(1)/ts-rule.c && \
		for d in brick smartpro; do \
			echo "static const struct prop $${d}_lines[] = {" && \
			sed -n 's/^[[:space:]]*\(pmu_[a-z0-9_]*\) = <\(0x[0-9a-f]*\)>;.*/	{ "\1", \2 },/p' \
				buildroot/board/$$d/dts/sun50iw10p1-trimui-$$d.dts && \
			echo "};" && \
			echo "static const struct device_node $${d}_node = { $${d}_lines, sizeof $${d}_lines / sizeof $${d}_lines[0] };" || exit 1; \
		done > $(1)/ts-trees.c
endef
battery-temp-check:
	@[ -n "$(BATTERY_TEMP_PATCH)" ] || { echo "no kernel patch for the battery's temperature"; exit 1; }
	@grep -q '^-.*regmap_bulk_write(regmap, AXP2202_TS_CFG, data, 1);' $(BATTERY_TEMP_PATCH) && \
		grep -q '^-.*regmap_update_bits(regmap, AXP2202_TS_CFG, 0x0a, 0x00);' $(BATTERY_TEMP_PATCH) && \
		grep -q '^-.*regmap_update_bits(regmap, AXP2202_TS_CFG, 0x0a, 0x0a);' $(BATTERY_TEMP_PATCH) && \
		grep -q '^+.*axp2202_ts_start(di->regmap, di->dev->of_node, &di->ts)' $(BATTERY_TEMP_PATCH) && \
		grep -q '^+.*axp2202_ts_read(di->regmap, &di->ts, &val->intval)' $(BATTERY_TEMP_PATCH) || \
		{ echo "the driver does not go by the battery's temperature rule"; exit 1; }
	@$(call battery_temp_rule,$(BATTERY_TEMP_OUT)) && \
		sed -n '/^+.*axp2202_ts_start(di->regmap/,/^ }/s/^[+ ]//p' $(BATTERY_TEMP_PATCH) > $(BATTERY_TEMP_OUT)/ts-init.c && \
		cc -std=gnu11 -Wall -Wextra -Werror -O1 -I$(BATTERY_TEMP_OUT) -o $(BATTERY_TEMP_OUT)/check \
			buildroot/board/brick/battery-temp-check.c && \
		$(BATTERY_TEMP_OUT)/check

# The AXP2202 gauge's counter word in the log (board/brick/gauge-word-check.c):
# axp2202_fg_word and axp2202_fg_say taken out of its kernel patch as they
# stand, with AXP2202_FG_MCOUL_H, and run on this computer against a power
# chip of registers: TrimUI's one write, the FG registers under the driver's
# lock, the line. No Docker, no kernel, no device. Into out/, as above.
GAUGE_WORD_PATCH := buildroot/board/brick/linux/patches/0074-AXP2202-the-gauge-s-counter-word-in-the-log.patch
GAUGE_WORD_OUT := out/gauge-word-check
gauge-word-check:
	@mkdir -p $(GAUGE_WORD_OUT) && \
		{ sed -n 's/^+\(#define AXP2202_FG_MCOUL_H\)/\1/p' $(GAUGE_WORD_PATCH) && \
		  for f in axp2202_fg_word axp2202_fg_say; do \
			sed -n "/^+static [a-z]* $$f(/,/^+}/s/^+//p" $(GAUGE_WORD_PATCH); \
		  done; \
		} > $(GAUGE_WORD_OUT)/rule.c && \
		cc -std=c11 -Wall -Wextra -Werror -O1 -I$(GAUGE_WORD_OUT) -o $(GAUGE_WORD_OUT)/check \
			buildroot/board/brick/gauge-word-check.c && \
		$(GAUGE_WORD_OUT)/check

# What the TrimUI Smart Pro asks of the cable (board/smartpro/charger-input-check.c):
# the driver's seven functions and their numbers out of its kernel patch as they
# stand, with the battery's temperature and the charge limit out of theirs, and
# the currents for a computer and a charger out of its device tree, in mA. No
# Docker, no kernel, no device. Into out/.
CHARGER_INPUT_PATCH := $(wildcard buildroot/board/smartpro/linux/patches/0018-*.patch)
CHARGER_INPUT_DTS := buildroot/board/smartpro/dts/sun50iw10p1-trimui-smartpro.dts
CHARGER_INPUT_OUT := out/charger-input-check
charger-input-check:
	@[ -n "$(CHARGER_INPUT_PATCH)" ] || { echo "no kernel patch for the Smart Pro's input limit"; exit 1; }
	@$(call battery_temp_rule,$(CHARGER_INPUT_OUT)) && \
		{ sed -n 's/^[[:space:]]*pmu_usb_typec_used = <\(0x[0-9a-f]*\)>;/#define TREE_TYPEC_USED \1/p;s/^[[:space:]]*pmu_usbpc_cur = <\(0x[0-9a-f]*\)>;/#define TREE_USBPC \1/p;s/^[[:space:]]*pmu_usbad_cur = <\(0x[0-9a-f]*\)>;/#define TREE_USBAD \1/p' $(CHARGER_INPUT_DTS) && \
		  sed -n 's/^+\(#define AXP2202_LOOK_\)/\1/p' $(CHARGER_INPUT_PATCH) && \
		  sed -n 's/^+\(#define AXP2202_IIN_HOLD\)/\1/p' $(BRICK_CHARGE_LIMIT_PATCH) && \
		  for f in write ask plugged battery charger look_work start; do \
			sed -n "/^+static [a-z]* axp2202_input_$$f(/,/^+}/s/^+//p" $(CHARGER_INPUT_PATCH); \
		  done; \
		  for f in hold let_go check; do \
			sed -n "/^+static [a-z]* axp2202_limit_$$f(/,/^+}/s/^+//p" $(BRICK_CHARGE_LIMIT_PATCH); \
		  done; \
		} > $(CHARGER_INPUT_OUT)/input-rule.c && \
		cc -std=gnu11 -Wall -Wextra -Werror -O1 -I$(CHARGER_INPUT_OUT) -o $(CHARGER_INPUT_OUT)/check \
			buildroot/board/smartpro/charger-input-check.c && \
		$(CHARGER_INPUT_OUT)/check

# The TrimUI Smart Pro S's power chip at a start
# (board/smartpros/measure-start-check.c): the BSP driver's set-up of it as it
# stands (measure-start-driver.c) and the parts of three files that share the
# chip with it (measure-start-shared.c), each laid out at its own path, the
# kernel patches put on them as the kernel build does, with no line guessed, and
# what comes out run on this computer on a chip of registers, with the numbers of
# the board's own device tree. No Docker, no kernel, no device. Into out/.
MEASURE_START_BOARD := buildroot/board/smartpros
MEASURE_START_NUMBERS := 0013 0014 0015 0016
MEASURE_START_PATCHES := $(sort $(wildcard $(patsubst %,$(MEASURE_START_BOARD)/linux/patches/%-AXP2202-*.patch,$(MEASURE_START_NUMBERS))))
MEASURE_START_DTS := $(MEASURE_START_BOARD)/dts/sun55iw3p1-trimui-smartpros.dts
MEASURE_START_OUT := out/measure-start-check
.PHONY: measure-start-check
measure-start-check:
	@[ "$(words $(MEASURE_START_PATCHES))" = "$(words $(MEASURE_START_NUMBERS))" ] || { \
		echo "not one kernel patch for each of $(MEASURE_START_NUMBERS), the Smart Pro S's power chip at a start" >&2; exit 1; }
	@mkdir -p $(addprefix $(MEASURE_START_OUT)/bsp/drivers/power/,include mfd supply) && \
		awk '/x-powers,axp2202-bat-power-supply/ { p = 1 } p && /^\t\t};/ { exit } p' $(MEASURE_START_DTS) | \
			sed -n 's/^[[:space:]]*\([a-z][a-z0-9_]*\) = <\([0-9]*\)>;$$/{ "\1", \2 },/p' > $(MEASURE_START_OUT)/tree.h && \
		cp $(MEASURE_START_BOARD)/measure-start-driver.c $(MEASURE_START_OUT)/bsp/drivers/power/supply/axp2202_battery.c && \
		awk -v out=$(MEASURE_START_OUT)/ '/^\/\* FILE / { f = out $$3; next } f { print > f }' $(MEASURE_START_BOARD)/measure-start-shared.c && \
		for p in $(MEASURE_START_PATCHES); do patch -s -p1 -F0 -d $(MEASURE_START_OUT) < "$$p" || exit 1; done && \
		cc -std=gnu11 -Wall -Wextra -Werror -O1 -I$(MEASURE_START_OUT) -o $(MEASURE_START_OUT)/check \
			$(MEASURE_START_BOARD)/measure-start-check.c && \
		$(MEASURE_START_OUT)/check

# The RG35XX SP's battery status at the end of a charge
# (board/rg35xxsp/charge-full-check.c): the driver's choice of a status as
# Linux 7.2 has it (charge-full-driver.c), its kernel patch put on it as the
# image build does, with no line guessed, and the function that comes out run
# on this computer on what the AXP717's status register can hold and what it
# held on a unit. First that the patch is in the series. No Docker, no
# kernel, no device. Into out/.
CHARGE_FULL_BOARD := buildroot/board/rg35xxsp
CHARGE_FULL_DIR := $(CHARGE_FULL_BOARD)/patches/linux
CHARGE_FULL_NAME := 0166-power-supply-axp20x_battery-a-finished-charge-reads-full-on-the-axp717.patch
CHARGE_FULL_PATCH := $(CHARGE_FULL_DIR)/$(CHARGE_FULL_NAME)
CHARGE_FULL_OUT := out/charge-full-check
charge-full-check:
	@grep -qx '$(CHARGE_FULL_NAME)' $(CHARGE_FULL_DIR)/series || \
		{ echo "charge-full-check: $(CHARGE_FULL_NAME) is not in the series" >&2; exit 1; }
	@mkdir -p $(CHARGE_FULL_OUT) && \
		cp $(CHARGE_FULL_BOARD)/charge-full-driver.c $(CHARGE_FULL_OUT)/driver.c && \
		patch -s -F0 $(CHARGE_FULL_OUT)/driver.c < $(CHARGE_FULL_PATCH) && \
		cc -std=c11 -Wall -Wextra -Werror -O1 -I$(CHARGE_FULL_OUT) -o $(CHARGE_FULL_OUT)/check \
			$(CHARGE_FULL_BOARD)/charge-full-check.c && \
		$(CHARGE_FULL_OUT)/check

# The TrimUI Smart Pro S's battery percentage and status
# (board/smartpros/battery-level-check.c): the BSP driver's functions as they
# stand (battery-level-driver.c), its kernel patch put on them as the kernel
# build does, with no line guessed, and what comes out run on this computer
# with the percentage the device tree names for a full charge, on what a
# unit's battery log held. No Docker, no kernel, no device. Into out/.
BATTERY_LEVEL_BOARD := buildroot/board/smartpros
BATTERY_LEVEL_PATCH := $(wildcard $(BATTERY_LEVEL_BOARD)/linux/patches/0012-AXP2202-*.patch)
BATTERY_LEVEL_DTS := $(BATTERY_LEVEL_BOARD)/dts/sun55iw3p1-trimui-smartpros.dts
BATTERY_LEVEL_OUT := out/battery-level-check
battery-level-check:
	@[ -n "$(BATTERY_LEVEL_PATCH)" ] || { echo "no kernel patch for the Smart Pro S's battery percentage" >&2; exit 1; }
	@mkdir -p $(BATTERY_LEVEL_OUT) && \
		full=$$(sed -n 's/^[[:space:]]*pmu_bat_full_soc = <\([0-9]*\)>;$$/\1/p' $(BATTERY_LEVEL_DTS)) && \
		cp $(BATTERY_LEVEL_BOARD)/battery-level-driver.c $(BATTERY_LEVEL_OUT)/driver.c && \
		patch -s -F0 $(BATTERY_LEVEL_OUT)/driver.c < $(BATTERY_LEVEL_PATCH) && \
		cc -std=gnu11 -Wall -Wextra -Werror -O1 -DTREE_FULL_SOC=$${full:--1} \
			-I$(BATTERY_LEVEL_OUT) -o $(BATTERY_LEVEL_OUT)/check \
			$(BATTERY_LEVEL_BOARD)/battery-level-check.c && \
		$(BATTERY_LEVEL_OUT)/check

# What the RTL8188EU adapters' driver tells cfg80211 of its link
# (board/zyperos/rtl8188eu-link-check.c): the driver's own functions as they
# stand with the package's 0001 (rtl8188eu-link-driver.c), the package's other
# patches put on them as the image build does, with no line guessed, and what
# comes out run on this computer against Linux 7.1.2's own
# (rtl8188eu-link-sme.c). `make rtl8188eu-link-check RTL8188EU_LINK_PATCHES=`
# is the driver without them. No Docker, no kernel, no adapter. Into out/.
RTL8188EU_LINK_BOARD := buildroot/board/zyperos
RTL8188EU_LINK_PATCHES = $(filter-out %/0001-Fix-build-for-kernel-7.1.patch,$(sort $(wildcard $(RTL8188EU_LINK_BOARD)/patches/rtl8188eu/*.patch)))
RTL8188EU_LINK_OUT := out/rtl8188eu-link-check
rtl8188eu-link-check:
	@rm -rf $(RTL8188EU_LINK_OUT) && mkdir -p $(RTL8188EU_LINK_OUT) && \
		awk -v out=$(RTL8188EU_LINK_OUT)/ '/^\/\* FILE / { f = out $$3; next } f { print > f }' \
			$(RTL8188EU_LINK_BOARD)/rtl8188eu-link-driver.c && \
		for p in $(RTL8188EU_LINK_PATCHES); do patch -s -p1 -F0 -d $(RTL8188EU_LINK_OUT) < "$$p" || exit 1; done && \
		cc -std=gnu11 -Wall -Wextra -Werror -O1 -I$(RTL8188EU_LINK_OUT) -o $(RTL8188EU_LINK_OUT)/check \
			$(RTL8188EU_LINK_BOARD)/rtl8188eu-link-check.c && \
		$(RTL8188EU_LINK_OUT)/check

# The Pixel 2's battery level at a start (board/px2/start-soc-check.c): the
# voltage at rest and where a start's level comes from, taken out of its
# kernel patch as they stand (rk817_rest_uv and rk817_start_from, with
# RK817_START_CHARGING_UA out of the wear3-charger-start patch and the level
# a start begins from, rk817_kept_soc, rk817_start_keeps_full and
# rk817_start_soc, out of the wear4-kept-level patch), the full charge a
# start measures out of the wear patch
# (rk817_learn_fcc), the empty end out of the wear2-empty patch
# (rk817_empty_due and its RK817_EMPTY_ limits) with ZyperOS's own
# BATT_EMPTY_PCT beside them, a full charge from another charger out of the
# wear5-external-charger patch (rk817_external_full_due and its
# RK817_EXT_FULL_ limits, rk817_external_full_known), the battery's status
# on one out of the wear6-external-status patch (rk817_external_status and
# RK817_EXT_OVER_UA, with the launcher's CH_MA_OVER beside it), a charge while
# off out of the wear6-off-charge patch (rk817_charged_while_off), a level the
# voltage rules out of the wear7-ruled-out patch (rk817_most_uv,
# rk817_ruled_out_due, rk817_follow_due and the RK817_RULED_OUT_ limits), a
# start on an empty battery out of the wear9-empty-follows patch
# (rk817_start_empty), the driver's own update with the marks it keeps, put
# together from all eleven (rk817_empty_cal and the rest,
# scripts/rk817-text.py), and the OCV table, the internal resistance and the
# charge's end current out of its device tree, with the R36S's and the
# clones' battery values out of theirs, every RK3326 tree's table and
# resistance (one that names no resistance has the R36S's), and which trees ask
# for the last rule (zyperos,level-ruled-out). No Docker, no kernel, no device.
# Into out/.
START_SOC_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-start-soc.patch
START_SOC_DTS := buildroot/board/px2/dts/rk3326s-gkd-pixel2.dts
START_SOC_OUT := out/start-soc-check
# and the full charge a start measures (rk817_learn_fcc, RK817_LEARN_MAX_SOC)
WEAR_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear.patch
# and the empty end (rk817_empty_due), which needs the wear patch applied
# before it: Buildroot applies a folder's patches in LC_ALL=C order of their
# names, so it must sort after it
EMPTY_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear2-empty.patch
# and a charger's start (RK817_START_CHARGING_UA as it is now), which needs
# all three before it
CHARGER_START_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear3-charger-start.patch
# and the level a start begins from (the level kept over a power-off, and
# after a full charge), which needs all four before it
KEPT_LEVEL_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear4-kept-level.patch
# and a full charge from another charger (the R36S's DC port), which needs
# all five before it
EXTERNAL_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear5-external-charger.patch
# and the battery's status on it, which needs all six before it
STATUS_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear6-external-status.patch
# and a charge while off after such a full charge (rk817_charged_while_off),
# which needs all seven before it
OFF_CHARGE_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear6-off-charge.patch
# and a level the voltage rules out (rk817_ruled_out_due), which needs all
# eight before it
RULED_OUT_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear7-ruled-out.patch
# and what the log says as the RK817's own charger ends a charge
# (rk817_log_charge_end), right before the level it sets to 100%
CHARGE_END_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear9-charge-end.patch
# and the level that follows an empty battery down, with a start on one
# (rk817_start_empty), which needs all ten before it
EMPTY_FOLLOWS_PATCH := buildroot/board/px2/patches/linux/9-px2-rk817-wear9-empty-follows.patch
# with the R36S's battery (its design maximum, resistance and the voltage its
# own OCV table calls 100%) and the clones' design maximum, out of their trees
R36S_BATTERY_DTSI := buildroot/board/r36s/dts/rk3326-gameconsole-r3xs.dtsi
R36S_CLONE_DTS := buildroot/board/r36s/dts/rk3326-gameconsole-eeclone.dts
# with the trees each board's image boots, and every tree with a battery in it
R36S_ZYPEROS_DTS := buildroot/board/r36s/dts/rk3326-gameconsole-r36s-zyperos.dts
CLONE_ZYPEROS_DTS := buildroot/board/r36s/dts/rk3326-gameconsole-r36s-clone-zyperos.dts
G350_ZYPEROS_DTS := buildroot/board/g350/dts/rk3326-batlexp-g350-zyperos.dts
RK3326_TREES := $(sort $(wildcard $(foreach b,px2 g350 r36s,$(addprefix buildroot/board/$(b)/,dts/*.dts dts/*.dtsi overlays/*.dts))))
SOC_PATCHES := $(START_SOC_PATCH) $(WEAR_PATCH) $(EMPTY_PATCH) $(CHARGER_START_PATCH) $(KEPT_LEVEL_PATCH) $(EXTERNAL_PATCH) $(STATUS_PATCH) $(OFF_CHARGE_PATCH) $(RULED_OUT_PATCH) \
	$(CHARGE_END_PATCH) $(EMPTY_FOLLOWS_PATCH)
SOC_PATCH_ORDER := $(notdir $(SOC_PATCHES))
start-soc-check:
	@[ "$$(printf '%s\n' $(SOC_PATCH_ORDER) | LC_ALL=C sort | tr '\n' ' ')" = "$(SOC_PATCH_ORDER) " ] || \
		{ echo "start-soc-check: the battery's patches must sort in this order, each after what it" \
		"needs: $(SOC_PATCH_ORDER)" >&2; exit 1; }
	@mkdir -p $(START_SOC_OUT) && \
		{ sed -n 's/^+\(#define RK817_START_CHARGING_UA\)/\1/p' $(CHARGER_START_PATCH) && \
		  sed -n '/^+enum rk817_start_from {/,/^+};/s/^+//p' $(START_SOC_PATCH) && \
		  sed -n '/^+static int rk817_rest_uv(/,/^+}/s/^+//p' $(START_SOC_PATCH) && \
		  sed -n '/^+static enum rk817_start_from rk817_start_from(/,/^+}/s/^+//p' $(START_SOC_PATCH) && \
		  sed -n 's/^+\(#define RK817_LEARN_MAX_SOC\)/\1/p' $(WEAR_PATCH) && \
		  sed -n '/^+static int rk817_learn_fcc(/,/^+}/s/^+//p' $(WEAR_PATCH) && \
		  sed -n 's/^+\(#define RK817_EMPTY_[A-Z_]*[[:space:]]\)/\1/p' $(EMPTY_PATCH) && \
		  sed -n '/^+static bool rk817_empty_due(/,/^+}/s/^+//p' $(EMPTY_PATCH) && \
		  for f in 'int rk817_kept_soc' 'bool rk817_start_keeps_full' 'int rk817_start_soc'; do \
			sed -n "/^+static $$f(/,/^+}/s/^+//p" $(KEPT_LEVEL_PATCH); \
		  done && \
		  sed -n 's/^+\(#define RK817_EXT_FULL_[A-Z_]*[[:space:]]\)/\1/p' $(EXTERNAL_PATCH) && \
		  sed -n '/^+static bool rk817_external_full_due(/,/^+}/s/^+//p' $(EXTERNAL_PATCH) && \
		  sed -n '/^+static bool rk817_external_full_known(/,/^+}/s/^+//p' $(EXTERNAL_PATCH) && \
		  sed -n 's/^+\(#define RK817_EXT_OVER_UA[[:space:]]\)/\1/p' $(STATUS_PATCH) && \
		  sed -n '/^+static int rk817_external_status(/,/^+}/s/^+//p' $(STATUS_PATCH) && \
		  sed -n 's/^#define CH_MA_OVER[[:space:]]/#define ZYPEROS_CH_MA_OVER /p' \
			$(ZYPEROS_SRC)/src/charging.h && \
		  sed -n 's/^+\(#define RK817_OFF_CHARGE_SOC[[:space:]]\)/\1/p' $(OFF_CHARGE_PATCH) && \
		  sed -n '/^+static bool rk817_charged_while_off(/,/^+}/s/^+//p' $(OFF_CHARGE_PATCH) && \
		  sed -n 's/^+\(#define RK817_RULED_OUT_[A-Z_]*[[:space:]]\)/\1/p' $(RULED_OUT_PATCH) && \
		  for f in 'int rk817_most_uv' 'bool rk817_ruled_out_due' 'bool rk817_follow_due'; do \
			sed -n "/^+static $$f(/,/^+}/s/^+//p" $(RULED_OUT_PATCH); \
		  done && \
		  sed -n '/^+static bool rk817_start_empty(/,/^+}/s/^+//p' $(EMPTY_FOLLOWS_PATCH) && \
		  sed -n 's/^#define BATT_EMPTY_PCT[[:space:]]/#define ZYPEROS_BATT_EMPTY_PCT /p' \
			$(ZYPEROS_SRC)/src/status.h; \
		} > $(START_SOC_OUT)/rule.c && \
		{ sed -n 's/.*factory-internal-resistance-micro-ohms = <\([0-9]*\)>;.*/#define PX2_R_UOHM \1/p' $(START_SOC_DTS) && \
		  sed -n 's/.*voltage-min-design-microvolt = <\([0-9]*\)>;.*/#define PX2_VMIN_UV \1/p' $(START_SOC_DTS) && \
		  sed -n 's/.*charge-term-current-microamp = <\([0-9]*\)>;.*/#define PX2_TERM_UA \1/p' $(START_SOC_DTS) && \
		  sed -n 's/.*voltage-max-design-microvolt = <\([0-9]*\)>;.*/#define PX2_VMAX_UV \1/p' $(START_SOC_DTS) && \
		  sed -n 's/.*voltage-max-design-microvolt = <\([0-9]*\)>;.*/#define R36S_VMAX_UV \1/p' $(R36S_BATTERY_DTSI) && \
		  sed -n 's/.*factory-internal-resistance-micro-ohms = <\([0-9]*\)>;.*/#define R36S_R_UOHM \1/p' $(R36S_BATTERY_DTSI) && \
		  sed -n 's/.*ocv-capacity-table-0 *= *<\([0-9]*\) 100>.*/#define R36S_OCV_FULL_UV \1/p' $(R36S_BATTERY_DTSI) && \
		  sed -n 's/.*voltage-max-design-microvolt = <\([0-9]*\)>;.*/#define CLONE_VMAX_UV \1/p' $(R36S_CLONE_DTS) && \
		  echo 'static const int PX2_OCV[][2] = {' && \
		  sed -n '/ocv-capacity-table-0/,/;/p' $(START_SOC_DTS) | grep -o '<[0-9]* [0-9]*>' | \
			sed 's/<\([0-9]*\) \([0-9]*\)>/	{ \1, \2 },/' && \
		  echo '};' && \
		  echo 'static const int R36S_OCV[][2] = {' && \
		  sed -n '/ocv-capacity-table-0/,/;/p' $(R36S_BATTERY_DTSI) | grep -o '<[0-9]* [0-9]*>' | \
			sed 's/<\([0-9]*\) \([0-9]*\)>/	{ \1, \2 },/' && \
		  echo '};' && \
		  echo '#define TREE_OCV 21' && \
		  echo 'static const struct tree { const char *name; int r_uohm, ocv[TREE_OCV][2]; } TREES[] = {' && \
		  for f in $(RK3326_TREES); do \
			grep -q 'ocv-capacity-table-0 *=' $$f || continue; \
			n=$${f##*/}; r=$$(sed -n 's/.*factory-internal-resistance-micro-ohms = <\([0-9]*\)>;.*/\1/p' $$f); \
			echo "	{ \"$${n%.*}\", $${r:-R36S_R_UOHM}, {"; \
			sed -n '/ocv-capacity-table-0/,/;/p' $$f | grep -o '<[0-9]* [0-9]*>' | \
				sed 's/<\([0-9]*\) \([0-9]*\)>/	{ \1, \2 },/'; \
			echo '	} },'; \
		  done && \
		  echo '};' && \
		  echo '#define N_TREES ((int)(sizeof(TREES) / sizeof(TREES[0])))' && \
		  for f in PX2_ASKS=$(START_SOC_DTS) R36S_ASKS=$(R36S_ZYPEROS_DTS) CLONE_ASKS=$(CLONE_ZYPEROS_DTS) G350_ASKS=$(G350_ZYPEROS_DTS); do \
			echo "#define $${f%%=*} $$(grep -c '^[[:space:]]*zyperos,level-ruled-out;' $${f#*=})"; \
		  done; \
		} > $(START_SOC_OUT)/battery.h && \
		python3 scripts/rk817-text.py $(SOC_PATCHES) > $(START_SOC_OUT)/driver.c && \
		cc -std=c11 -Wall -Wextra -Werror -O1 -I$(START_SOC_OUT) -o $(START_SOC_OUT)/check \
			buildroot/board/px2/start-soc-check.c && \
		$(START_SOC_OUT)/check
