#ifndef XADMASTER_FASTBITS_H
#define XADMASTER_FASTBITS_H

/*  fastbits.h
    reads 32 bits at once for the bit readers of the clients

    XAD library system for archive handling

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.
    See libxad/lgpl.txt.
*/

/* xadGet32M, xadGet16M: most significant byte first, xadGet32I: least
   significant byte first, all from any address. */
#if defined(__mc68080__) || defined(XAD_APOLLO)

#define xadGet32M(p) (*(const xadUINT32 *) (p))
#define xadGet16M(p) ((xadUINT32) *(const xadUINT16 *) (p))

/* movex.l (An),Dn: the assembler of GCC 6.5 does not know it. Encoding from
   the 68080 manual; this form needs no bits of core 12898. */
INLINE xadUINT32 xadGet32I(const xadUINT8 *p)
{
  xadUINT32 r;

  __asm__(".set xadmovex,0\n"
  "\t.irp a,0,1,2,3,4,5,6\n"
  "\t.ifc (a\\a),%1\n"
  "\t.irp d,0,1,2,3,4,5,6,7\n"
  "\t.ifc d\\d,%0\n"
  "\t.word 0x0e90+\\a,\\d*4096+16\n"
  "\t.set xadmovex,1\n"
  "\t.endif\n"
  "\t.endr\n"
  "\t.endif\n"
  "\t.endr\n"
  "\t.if xadmovex==0\n"
  "\t.error \"movex: %1,%0\"\n"
  "\t.endif" : "=d" (r) : "Q" (*(const xadUINT32 *) p) : "cc");
  return r;
}

#else

#define xadGet32M(p) (((xadUINT32) (p)[0] << 24) | ((xadUINT32) (p)[1] << 16) \
                      | ((xadUINT32) (p)[2] << 8) | (p)[3])
#define xadGet16M(p) (((xadUINT32) (p)[0] << 8) | (p)[1])
#define xadGet32I(p) (((xadUINT32) (p)[3] << 24) | ((xadUINT32) (p)[2] << 16) \
                      | ((xadUINT32) (p)[1] << 8) | (p)[0])

#endif

/* An inner loop in a function of its own gets all registers. */
#ifdef __GNUC__
#define XADINNERLOOP static __attribute__((noinline))
#else
#define XADINNERLOOP static
#endif

#endif /* XADMASTER_FASTBITS_H */
