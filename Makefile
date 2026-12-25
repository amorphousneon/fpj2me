# fpj2me unified — combines NevilEsrock/fpj2me + amorphousneon/fpj2me
# Zero modifications to upstream fpdoom!

NAME = fpj2me

WITH_DRAWTEST ?= 0
WITH_JZPROBE ?= 0
WITH_BENCH ?= 0
WITH_DUMP_POLY ?= 0

APP_SRCS = fp_platform fp_font fp_menu fontdata
VM_SRCS = jz_asm jz fpj_jmp main mem loader interp thread natives res fpmath lcdui jpeg m3g menu_meta menu_shots menu_cfg
ifeq ($(WITH_JZPROBE),1)
VM_SRCS += jzprobe
endif
APP_OBJS1 = $(APP_SRCS:%=$(OBJDIR)/app/%.o)
APP_OBJS2 = $(VM_SRCS:%=$(OBJDIR)/app/%.o)

PACK_RELOC = build/pack_reloc
TWO_STAGE ?= 1
LIBC_SDIO ?= 3
OBJDIR ?= obj_sd
ifeq ($(origin CC),default)
CC = clang --target=armv5te-none-eabi
endif
OBJCOPY ?= llvm-objcopy
EXTRA_CFLAGS ?= -isystem toolchain
LD_EXTRA ?= -fuse-ld=lld toolchain/libbuiltins.a -Wl,-pie

include ../buildinc.make

PACK_RELOC = build/pack_reloc

# Keep compat/microfat.h (LFN create/delete + fat_move_entry) ahead of ../fpdoom
CFLAGS += -Icompat -DNO_SYS_OVERLAY
APP_CFLAGS += -std=gnu11 -O2 -DFP_PHONE -I$(SYSDIR) -I. -Icompat -Ivendor -DWITH_DRAWTEST=$(WITH_DRAWTEST) -DWITH_JZPROBE=$(WITH_JZPROBE) -DWITH_BENCH=$(WITH_BENCH) -DWITH_DUMP_POLY=$(WITH_DUMP_POLY)

# Hot VM and rendering loops run significantly faster in ARM mode on ARM926EJ-S
HOT = interp mem lcdui jpeg thread natives m3g
$(HOT:%=$(OBJDIR)/app/%.o): APP_CFLAGS += -marm -O3

# Override upstream microfat.o with LFN-capable compat/microfat.c (fpdoom/ untouched)
$(OBJDIR)/sys/microfat.o: compat/microfat.c | objdir
	$(call compile_cc,$(SYS_CFLAGS))

# Build pack_reloc locally into build/ so ../fpdoom/ remains completely clean
$(PACK_RELOC): ../pack_reloc/pack_reloc.c
	mkdir -p build
	$(HOSTCC) -O2 $< -o $@

$(OBJDIR)/$(NAME)_part1.elf: $(PACK_RELOC)
$(OBJDIR)/$(NAME)_part2.elf: $(PACK_RELOC)
%.rel: %.elf $(PACK_RELOC)
	$(PACK_RELOC) $< $@

# Java runtime library & UsbCast MIDlet
JAVAC8 ?= /usr/lib/jvm/java-8-openjdk/bin/javac
JAR8 ?= /usr/lib/jvm/java-8-openjdk/bin/jar

.PHONY: rt usbcast host
rt:
	rm -rf build/rt && mkdir -p build/rt
	$(JAVAC8) -source 8 -target 8 -nowarn -Xlint:-options -bootclasspath build/rt -d build/rt $$(find rt -name '*.java')
	$(JAR8) cfM fpjvm_rt.jar -C build/rt .

usbcast: rt
	rm -rf build/usbcast && mkdir -p build/usbcast
	$(JAVAC8) -source 8 -target 8 -nowarn -Xlint:-options -bootclasspath fpjvm_rt.jar -d build/usbcast usb/UsbCast.java
	printf "MIDlet-1: UsbCast, , UsbCast\r\nMIDlet-Name: UsbCast\r\nMIDlet-Version: 1.0\r\nMIDlet-Description: fpj2me USB screen cast\r\n" > build/usbcast.mf
	$(JAR8) cfm usbcast.jar build/usbcast.mf -C build/usbcast .

# Host PC test binary (for running tests/T*.java, LCD/key unit tests, and UsbCast mock)
HOST_SRCS = mem.c loader.c interp.c thread.c natives.c res.c fpmath.c lcdui.c jpeg.c m3g.c fontdata.c host_main.c
host:
	mkdir -p build
	gcc -O2 -std=gnu11 -DFPMATH_PC -I. $(HOST_SRCS) -lm -lpthread -o build/fpjvm
