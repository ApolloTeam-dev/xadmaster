# xadmaster.library for the Apollo V4 (68080), built with ApolloCrossDev
# GCC-6.50-Dev. Usage: make [CROSS=<toolchain prefix>]
#
# -funsigned-char: the SAS/C build used UCHAR, and the sources rely on it.

CROSS   ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev/bin/m68k-amigaos-
CC       = $(CROSS)gcc
AR       = $(CROSS)ar
STRIP    = $(CROSS)strip

XAD      = ../libxad
OUT      = build

INC      = -I$(XAD)/portable/include -I$(XAD)/portable/clients \
           -I$(XAD)/portable/amiga -I$(XAD)/portable \
           -I$(XAD)/amiga/source/clients -I$(XAD)/amiga/include/C
CPU      = -m68080
# The sources are from before strict aliasing: they read the same memory
# through different types, and count on wrapping integers.
SAFE     = -fno-strict-aliasing -fwrapv -fno-aggressive-loop-optimizations
OPT     ?= -O2 -fomit-frame-pointer
WARN     = -Wall -Wno-pointer-sign
CFLAGS   = -noixemul $(CPU) $(OPT) $(SAFE) -funsigned-char $(WARN) $(INC) \
           -DAMIGA -D__NOLIBBASE__ -DXAD_GPLCLIENTS -DXAD_APOLLO $(XPK) $(EXTRA)
# Without the XPK developer headers XPK-packed disk archives are refused.
# With them: make XPK=-I<path to the xpk includes>
XPK     ?= -DXAD_NO_XPK
LDFLAGS  = -noixemul $(CPU) -nostartfiles

# libinit.o must come first: its first code is what a Shell would run.
OBJS     = $(OUT)/libinit.o $(OUT)/all.o $(OUT)/clients.o $(OUT)/runtime.o

# The clients that are separate files in LIBS:xad. HA, MS-TNEF, TR-DOS, ar and
# bzip are GPL: they stay out of the library.
CLIENTS  = AMPK CAB COP DImp DMS DiskDoubler HA IFF-CDAF LhF MDC MS-TNEF MSA \
           MXM-SimpleArc MakeSFX PackDev PackDir PackDisk RPM StuffIt TR-DOS \
           UnrealUMX Wrapster ZAP Zoom ar bzip id xMash
TOOLS    = xadUnFile xadUnDisk xadUnTar xadList xadLibInfo

all: library clients tools
library: $(OUT)/xadmaster.library
clients: $(CLIENTS:%=$(OUT)/xad/%)
tools: $(TOOLS:%=$(OUT)/C/%)

vpath %.c $(XAD)/portable/amiga $(XAD)/portable .

$(OUT)/%.o: %.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/xadmaster.library: $(OBJS)
	$(CC) $(LDFLAGS) -Wl,-Map,$(OUT)/xadmaster.map $(OBJS) -o $@.sym
	$(STRIP) $@.sym -o $@

# runtime.o as an archive: a client only gets it when it calls it.
$(OUT)/runtime.a: $(OUT)/runtime.o
	rm -f $@
	$(AR) rc $@ $<

$(OUT)/obj/%.o: $(XAD)/amiga/source/clients/%.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/obj/%.o: $(XAD)/amiga/source/tools/%.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# extheader.o comes first: the library looks for it in the first segment.
$(OUT)/xad/%: $(OUT)/obj/%.o $(OUT)/obj/extheader.o $(OUT)/runtime.a
	$(CC) $(LDFLAGS) $(OUT)/obj/extheader.o $< $(OUT)/runtime.a -o $(OUT)/sym/$*
	$(STRIP) $(OUT)/sym/$* -o $@

# start() is _start for the assembler; xadList names it _start() itself.
$(OUT)/obj/start-%.o: start.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -DENTRY=$(if $(filter xadList,$*),__start,_start) -c $< -o $@

$(OUT)/C/%: $(OUT)/obj/start-%.o $(OUT)/obj/%.o $(OUT)/runtime.a
	$(CC) $(LDFLAGS) $^ -o $(OUT)/sym/$*
	$(STRIP) $(OUT)/sym/$* -o $@

$(OUT):
	mkdir -p $@/obj $@/xad $@/C $@/sym

clean:
	rm -rf $(OUT)

-include $(OBJS:.o=.d) $(wildcard $(OUT)/obj/*.d)

.PHONY: all library clients tools clean
.SECONDARY:
