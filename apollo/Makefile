# xadmaster.library for the Apollo V4 (68080), built with ApolloCrossDev
# GCC-6.50-Dev. Usage: make [CROSS=<toolchain prefix>]
#
# -funsigned-char: the SAS/C build used UCHAR, and the sources rely on it.

CROSS   ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev/bin/m68k-amigaos-
CC       = $(CROSS)gcc
STRIP    = $(CROSS)strip

XAD      = ../libxad
OUT      = build

INC      = -I$(XAD)/portable/include -I$(XAD)/portable/clients \
           -I$(XAD)/portable/amiga -I$(XAD)/portable \
           -I$(XAD)/amiga/source/clients -I$(XAD)/amiga/include/C
CPU      = -m68080
OPT     ?= -O2 -fomit-frame-pointer
WARN     = -Wall -Wno-pointer-sign
CFLAGS   = -noixemul $(CPU) $(OPT) -funsigned-char $(WARN) $(INC) \
           -DAMIGA -D__NOLIBBASE__ -DXAD_GPLCLIENTS -DXAD_APOLLO $(XPK) $(EXTRA)
# Without the XPK developer headers XPK-packed disk archives are refused.
# With them: make XPK=-I<path to the xpk includes>
XPK     ?= -DXAD_NO_XPK
LDFLAGS  = -noixemul $(CPU) -nostartfiles

# libinit.o must come first: its first code is what a Shell would run.
OBJS     = $(OUT)/libinit.o $(OUT)/all.o $(OUT)/clients.o $(OUT)/runtime.o

all: $(OUT)/xadmaster.library

vpath %.c $(XAD)/portable/amiga $(XAD)/portable .

$(OUT)/%.o: %.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/xadmaster.library: $(OBJS)
	$(CC) $(LDFLAGS) -Wl,-Map,$(OUT)/xadmaster.map $(OBJS) -o $@.sym
	$(STRIP) $@.sym -o $@

$(OUT):
	mkdir -p $@

clean:
	rm -rf $(OUT)

-include $(OBJS:.o=.d)

.PHONY: all clean
