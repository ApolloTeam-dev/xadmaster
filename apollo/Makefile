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
OBJS     = $(OUT)/libinit.o $(OUT)/all.o $(OUT)/clients.o $(OUT)/runtime.o \
           $(OUT)/lzma/LzmaDec.o $(OUT)/lzma/Aes.o $(OUT)/memcpy.o

# The clients that are separate files in LIBS:xad. HA, MS-TNEF, TR-DOS, ar and
# bzip are GPL: they stay out of the library.
CLIENTS  = AMPK CAB COP DImp DMS DiskDoubler HA IFF-CDAF ISO9660 LhF MDC MS-TNEF MSA \
           MXM-SimpleArc MakeSFX PackDev PackDir PackDisk RPM StuffIt TR-DOS \
           UnrealUMX Wrapster ZAP Zoom ar bzip id xMash
# 7z: the client and the parts of the LZMA SDK (public domain) it uses.
SDK      = $(XAD)/amiga/source/lzma-sdk
SDKOBJS  = $(patsubst $(SDK)/%.c,$(OUT)/lzma/%.o,$(wildcard $(SDK)/*.c))
# RAR: UnRAR (its own licence, unrar/license.txt) and its own client and runtime.
# None of the other sources go into it: they are LGPL or GPL.
RAR      = $(XAD)/amiga/source/unrar
RARPARTS = archive arcread rawread rdwrfn unpack crypt rijndael sha1 sha256 \
           blake2s hash crc encname timefn unicode strfn pathfn rarvm getbits \
           secpassword headers ui smallfn largepage strlist
RAROBJS  = $(addprefix $(OUT)/rar/,client.o runtime.o rarclient.o $(RARPARTS:%=%.o)) $(OUT)/sha256.o
RARFLAGS = -noixemul $(CPU) $(OPT) $(SAFE) -I$(RAR)/xad -I$(XAD)/amiga/include/C
# xadUnFileM: xadUnFile for archives in several parts.
TOOLS    = xadUnFile xadUnFileM xadUnDisk xadUnTar xadList xadLibInfo

all: library clients tools
library: $(OUT)/xadmaster.library
clients: $(CLIENTS:%=$(OUT)/xad/%) $(OUT)/xad/7z $(OUT)/xad/RAR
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
	$(CC) $(LDFLAGS) $(OUT)/obj/extheader.o $(filter-out %extheader.o,$(filter %.o,$^)) $(OUT)/runtime.a -o $(OUT)/sym/$*
	$(STRIP) $(OUT)/sym/$* -o $@

$(OUT)/xad/ISO9660: $(OUT)/memcpy.o

$(OUT)/sha256.o: sha256.s Makefile | $(OUT)
	$(CC) -m68080 -c $< -o $@

$(OUT)/lzma/%.o: $(SDK)/%.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -DZ7_ST -MMD -MP -c $< -o $@

$(OUT)/obj/7z.o: CFLAGS += -DZ7_ST
$(OUT)/xad/7z: $(OUT)/obj/7z.o $(SDKOBJS) $(OUT)/sha256.o $(OUT)/obj/extheader.o $(OUT)/memcpy.o $(OUT)/runtime.a
	$(CC) $(LDFLAGS) $(OUT)/obj/extheader.o $< $(SDKOBJS) $(OUT)/sha256.o $(OUT)/memcpy.o $(OUT)/runtime.a -o $(OUT)/sym/7z
	$(STRIP) $(OUT)/sym/7z -o $@

$(OUT)/rar/%.o: $(RAR)/xad/%.c Makefile | $(OUT)
	$(CC) $(RARFLAGS) $(WARN) -MMD -MP -c $< -o $@
# or gcc thinks it knows what these malloc() and free() change
$(OUT)/rar/runtime.o: RARFLAGS += -fno-builtin
$(OUT)/rar/%.o: $(RAR)/xad/%.cpp Makefile | $(OUT)
	$(CROSS)g++ $(RARFLAGS) -std=c++11 -D_UNIX -DSILENT -DBIG_ENDIAN -DXAD_CLIENT -MMD -MP -c $< -o $@
$(OUT)/rar/%.o: $(RAR)/%.cpp Makefile | $(OUT)
	$(CROSS)g++ $(RARFLAGS) -std=c++11 -D_UNIX -DSILENT -DBIG_ENDIAN -DXAD_CLIENT -MMD -MP -c $< -o $@
# client.o comes first: the library looks for it in the first segment.
$(OUT)/xad/RAR: $(RAROBJS)
	$(CROSS)g++ $(LDFLAGS) $^ -o $(OUT)/sym/RAR
	$(STRIP) $(OUT)/sym/RAR -o $@

$(OUT)/obj/xadUnFileM.o: $(XAD)/amiga/source/tools/xadUnFile.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -DMULTIFILE -MMD -MP -c $< -o $@

# start() is _start for the assembler; xadList names it _start() itself.
$(OUT)/obj/start-%.o: start.c Makefile | $(OUT)
	$(CC) $(CFLAGS) -DENTRY=$(if $(filter xadList,$*),__start,_start) -c $< -o $@

$(OUT)/C/%: $(OUT)/obj/start-%.o $(OUT)/obj/%.o $(OUT)/runtime.a
	$(CC) $(LDFLAGS) $^ -o $(OUT)/sym/$*
	$(STRIP) $(OUT)/sym/$* -o $@

$(OUT):
	mkdir -p $@/obj $@/lzma $@/rar $@/xad $@/C $@/sym

clean:
	rm -rf $(OUT)

-include $(OBJS:.o=.d) $(wildcard $(OUT)/obj/*.d $(OUT)/lzma/*.d $(OUT)/rar/*.d)

.PHONY: all library clients tools clean
.SECONDARY:
