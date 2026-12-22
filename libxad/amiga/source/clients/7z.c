/*  7z file archiver client

    XAD library system for archive handling
    Copyright (C) 2026 Apollo Team

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public
    License along with this library; if not, write to the Free Software
    Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

/* The header reader and most decoders are those of the LZMA SDK (public
   domain, ../lzma-sdk). The SDK unpacks a whole solid block into memory; this
   client reads through a chain of decoders instead, so it needs memory for
   the dictionary only. */

#define XADMASTERFILE   /* only the decoder of bzip2.c is wanted */
#include "bzip2.c"
#undef XADMASTERFILE
#undef XADNEXTCLIENT
#define XADNEXTCLIENT 0
#undef XADFIRSTCLIENT
#undef XADCLIENTVERSTR
#define XADFIRSTCLIENT(name)    const struct xadClient FirstClient =
#define XADCLIENTVERSTR(text)   const xadSTRING version[] = "$VER: " text;

#include <proto/exec.h>
#undef ERROR_DISK_FULL /* the SDK has its own, not used here */
#include "../lzma-sdk/7z.h"
#include "../lzma-sdk/7zCrc.h"
#include "../lzma-sdk/Aes.h"
#include "../lzma-sdk/Bcj2.h"
#include "../lzma-sdk/Bra.h"
#include "../lzma-sdk/CpuArch.h"
#include "../lzma-sdk/Delta.h"
#include "../lzma-sdk/Lzma2Dec.h"
#include "../lzma-sdk/LzmaDec.h"
#include "../lzma-sdk/Ppmd7.h"
#include "../lzma-sdk/Sha256.h"

#define SEVENZ_VERSION          1
#define SEVENZ_REVISION         0
XADCLIENTVERSTR("7z 1.0 (22.12.2026)")

#define BUFSIZE         0x10000 /* a multiple of 16 */
#define LOOKSIZE        0x4000
#define MAXPASS         256

enum {
  M_COPY = 0, M_DELTA = 3, M_ARM64 = 0xA, M_RISCV = 0xB, M_LZMA2 = 0x21,
  M_LZMA = 0x30101, M_PPMD = 0x30401, M_DEFLATE = 0x40108,
  M_DEFLATE64 = 0x40109, M_BZIP2 = 0x40202, M_BCJ = 0x3030103,
  M_BCJ2 = 0x303011B, M_PPC = 0x3030205, M_IA64 = 0x3030401,
  M_ARM = 0x3030501, M_ARMT = 0x3030701, M_SPARC = 0x3030805,
  M_AES = 0x6F10701, M_SOURCE = 0xFFFFFFFF
};

struct Inflate {
  UInt32 bits;
  int    num;           /* valid bits */
  int    type;          /* -1: a block header comes next */
  int    last;
  int    end;           /* last block done */
  UInt32 left;          /* bytes left of a stored block or a match */
  UInt32 dist;
  UInt32 pos;           /* in window */
  UInt32 total;         /* bytes made, stops at window size */
  UInt16 cnt[2][16], sym[2][320];
  UInt16 fast[2][512];  /* length<<12 | symbol, 0: too long */
  Byte   win[0x10000];
};

struct SzNode {
  struct Seven *z;
  UInt32       method;
  UInt64       left;    /* still to come out of this node */
  struct SzNode *in[4];
  Byte        *buf;     /* input, or for a filter and AES the data itself */
  size_t       pos, lim, size;
  size_t       done;    /* filters: converted up to here */
  Byte         eof;     /* the input has ended */
  UInt64       filepos; /* M_SOURCE */
  UInt32       pc, x86;
  Byte         delta[DELTA_STATE_SIZE];
  unsigned     dist;
  union {
    CLzmaDec    lzma;
    CLzma2Dec   lzma2;
    struct { CPpmd7 p; IByteIn in; SRes res; Byte init, extra; } ppmd;
    struct { bz_stream s; struct mh *base; Byte on; } bz;
    struct Inflate inf;
    struct { CBcj2Dec d; Byte *b[4]; Byte eof[4]; } bcj2;
    UInt32      aes[AES_NUM_IVMRK_WORDS];
  } u;
};

struct Seven {
  ISeekInStream          seek;  /* these four: the way the SDK reads */
  CLookToRead2           look;
  ISzAlloc               alloc;
  UInt64                 pos;
  struct xadArchiveInfo *ai;
  struct xadMasterBase  *xad;
  CSzArEx                db;
  xadERROR               err;   /* of the last read from the archive */
  Byte                   crypted;
  /* the open solid block */
  struct SzNode           *root;
  UInt32                 folder;
  UInt64                 at;
  /* the last key */
  Byte                   havekey, cycles, saltsize, passsize;
  Byte                   salt[16], pass[MAXPASS], key[32];
};

#define xadMasterBaseOf(z)      struct xadMasterBase *xadMasterBase = (z)->xad

/* ------------------------------------------------------------- memory */

static void *szalloc(ISzAllocPtr p, size_t size)
{
  struct Seven *z = Z7_CONTAINER_FROM_VTBL(p, struct Seven, alloc);
  xadMasterBaseOf(z);

  if(!size || size > 0x7FFFFFF0)
    return 0;
  return xadAllocVec(XADM size, XADMEMF_ANY);
}

static void szfree(ISzAllocPtr p, void *mem)
{
  struct Seven *z = Z7_CONTAINER_FROM_VTBL(p, struct Seven, alloc);
  xadMasterBaseOf(z);

  if(mem)
    xadFreeObjectA(XADM mem, 0);
}

/* ------------------------------------------------------------ reading */

static SRes readat(struct Seven *z, UInt64 pos, void *buf, size_t *size)
{
  struct xadArchiveInfo *ai = z->ai;
  xadMasterBaseOf(z);

  if(pos >= ai->xai_InSize)
    *size = 0;
  else if(*size > ai->xai_InSize - (UInt32) pos)
    *size = ai->xai_InSize - (UInt32) pos;
  if(!*size)
    return SZ_OK;
  if(ai->xai_InPos != (UInt32) pos)
    z->err = xadHookAccess(XADM XADAC_INPUTSEEK, (UInt32) pos - ai->xai_InPos,
    0, ai);
  if(!z->err)
    z->err = xadHookAccess(XADM XADAC_READ, *size, buf, ai);
  return z->err ? SZ_ERROR_READ : SZ_OK;
}

static SRes seekread(ISeekInStreamPtr p, void *buf, size_t *size)
{
  struct Seven *z = Z7_CONTAINER_FROM_VTBL(p, struct Seven, seek);
  SRes res = readat(z, z->pos, buf, size);

  if(res == SZ_OK)
    z->pos += *size;
  return res;
}

static SRes seekseek(ISeekInStreamPtr p, Int64 *pos, ESzSeek origin)
{
  struct Seven *z = Z7_CONTAINER_FROM_VTBL(p, struct Seven, seek);

  if(origin == SZ_SEEK_CUR)
    *pos += z->pos;
  else if(origin == SZ_SEEK_END)
    *pos += z->ai->xai_InSize;
  if(*pos < 0)
    return SZ_ERROR_READ;
  z->pos = *pos;
  return SZ_OK;
}

/* ------------------------------------------------------- the decoders */

static SRes noderead(struct SzNode *n, Byte *out, size_t *size);

/* get new input; n->eof when there is none */
static SRes fill(struct SzNode *n)
{
  size_t size = n->size;
  SRes res = noderead(n->in[0], n->buf, &size);

  n->pos = 0;
  n->lim = size;
  if(!size)
    n->eof = 1;
  return res;
}

static Byte ppmdbyte(IByteInPtr p)
{
  struct SzNode *n = Z7_CONTAINER_FROM_VTBL(p, struct SzNode, u.ppmd.in);

  if(n->pos == n->lim)
  {
    if(!n->eof && n->u.ppmd.res == SZ_OK)
      n->u.ppmd.res = fill(n);
    if(n->eof || n->u.ppmd.res != SZ_OK)
    {
      n->u.ppmd.extra = 1;
      return 0;
    }
  }
  return n->buf[n->pos++];
}

/* Inflate and Deflate64 */

static SRes getbits(struct SzNode *n, int num, UInt32 *val)
{
  struct Inflate *f = &n->u.inf;

  while(f->num < num)
  {
    if(n->pos == n->lim)
    {
      SRes res = n->eof ? SZ_ERROR_DATA : fill(n);
      if(res != SZ_OK)
        return res;
      if(n->eof)
        return SZ_ERROR_DATA;
    }
    f->bits |= (UInt32) n->buf[n->pos++] << f->num;
    f->num += 8;
  }
  *val = f->bits & ((1UL << num) - 1);
  f->bits >>= num;
  f->num -= num;
  return SZ_OK;
}

/* 0: the code lengths ask for more codes than there are */
static int maketable(struct Inflate *f, int t, const Byte *len, int num)
{
  UInt16 offs[16];
  int i, l, code = 0, k = 0, room = 1;

  for(i = 0; i < 16; ++i)
    f->cnt[t][i] = 0;
  for(i = 0; i < num; ++i)
    ++f->cnt[t][len[i]];
  f->cnt[t][0] = 0;
  for(i = 1; i < 16; ++i)
  {
    room = (room << 1) - f->cnt[t][i];
    if(room < 0)
      return 0;
  }
  offs[1] = 0;
  for(i = 1; i < 15; ++i)
    offs[i+1] = offs[i] + f->cnt[t][i];
  for(i = 0; i < num; ++i)
    if(len[i])
      f->sym[t][offs[len[i]]++] = i;
  for(i = 0; i < 512; ++i)
    f->fast[t][i] = 0;
  for(l = 1; l <= 9; ++l, code <<= 1)
  {
    for(i = f->cnt[t][l]; i; --i, ++code, ++k)
    {
      int r = 0, j;
      for(j = 0; j < l; ++j)
        if(code & (1 << j))
          r |= 1 << (l - 1 - j);
      for(; r < 512; r += 1 << l)
        f->fast[t][r] = l << 12 | f->sym[t][k];
    }
  }
  return 1;
}

static SRes getsym(struct SzNode *n, int t, UInt32 *val)
{
  struct Inflate *f = &n->u.inf;
  int i, code = 0, first = 0, index = 0;
  UInt32 b;
  SRes res;

  while(f->num < 9 && n->pos < n->lim)
  {
    f->bits |= (UInt32) n->buf[n->pos++] << f->num;
    f->num += 8;
  }
  b = f->fast[t][f->bits & 511];
  if(b && (int) (b >> 12) <= f->num)
  {
    f->bits >>= b >> 12;
    f->num -= b >> 12;
    *val = b & 0xFFF;
    return SZ_OK;
  }
  for(i = 1; i < 16; ++i)
  {
    if((res = getbits(n, 1, &b)) != SZ_OK)
      return res;
    code |= b;
    if(code - f->cnt[t][i] < first)
    {
      *val = f->sym[t][index + code - first];
      return SZ_OK;
    }
    index += f->cnt[t][i];
    first = (first + f->cnt[t][i]) << 1;
    code <<= 1;
  }
  return SZ_ERROR_DATA;
}

static const UInt16 lenbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17,
  19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const Byte lenbits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
  2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

static SRes blockstart(struct SzNode *n)
{
  static const Byte order[19] =
  {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  struct Inflate *f = &n->u.inf;
  Byte len[320];
  UInt32 v, w, nl, nd, nc, i;

  RINOK(getbits(n, 1, &v))
  f->last = v;
  RINOK(getbits(n, 2, &v))
  f->left = 0;
  switch(f->type = v)
  {
  case 0:
    RINOK(getbits(n, f->num & 7, &v))
    RINOK(getbits(n, 16, &v))
    RINOK(getbits(n, 16, &w))
    if((v ^ w) != 0xFFFF)
      return SZ_ERROR_DATA;
    f->left = v;
    return SZ_OK;
  case 1:
    for(i = 0; i < 288; ++i)
      len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    maketable(f, 0, len, 288);
    for(i = 0; i < 32; ++i)
      len[i] = 5;
    maketable(f, 1, len, 32);
    return SZ_OK;
  case 2:
    RINOK(getbits(n, 5, &nl))
    RINOK(getbits(n, 5, &nd))
    RINOK(getbits(n, 4, &nc))
    nl += 257; ++nd; nc += 4;
    for(i = 0; i < 19; ++i)
      len[i] = 0;
    for(i = 0; i < nc; ++i)
    {
      RINOK(getbits(n, 3, &v))
      len[order[i]] = v;
    }
    if(!maketable(f, 0, len, 19))
      return SZ_ERROR_DATA;
    for(i = 0; i < nl + nd;)
    {
      RINOK(getsym(n, 0, &v))
      if(v < 16)
        len[i++] = v;
      else
      {
        Byte c = 0;
        if(v == 16)
        {
          if(!i)
            return SZ_ERROR_DATA;
          c = len[i-1];
          RINOK(getbits(n, 2, &w))
          w += 3;
        }
        else if(v == 17)
        {
          RINOK(getbits(n, 3, &w))
          w += 3;
        }
        else
        {
          RINOK(getbits(n, 7, &w))
          w += 11;
        }
        if(w > nl + nd - i)
          return SZ_ERROR_DATA;
        while(w--)
          len[i++] = c;
      }
    }
    if(!maketable(f, 0, len, nl) || !maketable(f, 1, len + nl, nd))
      return SZ_ERROR_DATA;
    return SZ_OK;
  }
  return SZ_ERROR_DATA;
}

static SRes inflate(struct SzNode *n, Byte *out, size_t size)
{
  struct Inflate *f = &n->u.inf;
  int big = n->method == M_DEFLATE64;
  UInt32 v, x, mask = 0xFFFF;

  while(size)
  {
    if(f->type < 0)
    {
      if(f->end)
        return SZ_ERROR_DATA;
      RINOK(blockstart(n))
    }
    if(!f->type)
    {
      if(!f->left)
      {
        f->end = f->last;
        f->type = -1;
        continue;
      }
      RINOK(getbits(n, 8, &v))
      --f->left;
    }
    else if(f->left)
    {
      v = f->win[(f->pos - f->dist) & mask];
      --f->left;
    }
    else
    {
      RINOK(getsym(n, 0, &v))
      if(v > 255)
      {
        if(v == 256)
        {
          f->end = f->last;
          f->type = -1;
          continue;
        }
        if((v -= 257) > 28)
          return SZ_ERROR_DATA;
        if(big && v == 28)
        {
          RINOK(getbits(n, 16, &x))
          f->left = x + 3;
        }
        else
        {
          RINOK(getbits(n, lenbits[v], &x))
          f->left = lenbase[v] + x;
        }
        RINOK(getsym(n, 1, &v))
        if(v >= (big ? 32 : 30))
          return SZ_ERROR_DATA;
        if(v < 4)
          f->dist = v + 1;
        else
        {
          RINOK(getbits(n, (v >> 1) - 1, &x))
          f->dist = ((2 + (v & 1)) << ((v >> 1) - 1)) + 1 + x;
        }
        if(f->dist > f->total)
          return SZ_ERROR_DATA;
        continue;
      }
    }
    f->win[f->pos++ & mask] = v;
    if(f->total < 0x10000)
      ++f->total;
    *out++ = v;
    --size;
  }
  return SZ_OK;
}

static SRes bunzip(struct SzNode *n, Byte *out, size_t size)
{
  bz_stream *s = &n->u.bz.s;

  s->next_out = out;
  s->avail_out = size;
  while(s->avail_out)
  {
    int r, had;

    if(!n->u.bz.on)
    {
      r = BZ2_bzDecompressInit(s, 0, 0);
      if(r != BZ_OK)
        return SZ_ERROR_MEM;
      n->u.bz.on = 1;
    }
    if(n->pos == n->lim && !n->eof)
      RINOK(fill(n))
    s->next_in = n->buf + n->pos;
    s->avail_in = n->lim - n->pos;
    had = s->avail_out;
    r = BZ2_bzDecompress(s);
    if(n->eof && had == s->avail_out && r == BZ_OK)
      return SZ_ERROR_DATA; /* no input and no progress */
    n->pos = n->lim - s->avail_in;
    if(r == BZ_STREAM_END)
    {
      Byte *o = (Byte *) s->next_out;
      UInt32 a = s->avail_out;

      BZ2_bzDecompressEnd(s);
      n->u.bz.on = 0;
      s->next_out = o;
      s->avail_out = a;
      if(n->eof && a)
        return SZ_ERROR_DATA;
    }
    else if(r != BZ_OK)
      return r == BZ_MEM_ERROR ? SZ_ERROR_MEM : SZ_ERROR_DATA;
  }
  return SZ_OK;
}

static SRes bcj2(struct SzNode *n, Byte *out, size_t size)
{
  CBcj2Dec *d = &n->u.bcj2.d;

  d->dest = out;
  d->destLim = out + size;
  while(d->dest != d->destLim)
  {
    UInt32 s;
    size_t got = BUFSIZE;

    RINOK(Bcj2Dec_Decode(d))
    if(d->dest == d->destLim)
      break;
    s = d->state;
    if(s >= BCJ2_NUM_STREAMS || n->u.bcj2.eof[s] || d->bufs[s] != d->lims[s])
      return SZ_ERROR_DATA;
    RINOK(noderead(n->in[s], n->u.bcj2.b[s], &got))
    if(got < BUFSIZE)
      n->u.bcj2.eof[s] = 1;
    if(!got || (BCJ2_IS_32BIT_STREAM(s) && (got & 3)))
      return SZ_ERROR_DATA;
    d->bufs[s] = n->u.bcj2.b[s];
    d->lims[s] = n->u.bcj2.b[s] + got;
  }
  return SZ_OK;
}

/* filters and AES: the data stays in n->buf, pos..done is ready */
static SRes filter(struct SzNode *n)
{
  Byte *b = n->buf, *e;
  size_t got, keep = n->lim - n->pos;

  if(n->pos)
    memmove(b, b + n->pos, keep);
  n->pos = 0;
  got = n->size - keep;
  if(!n->eof)
  {
    RINOK(noderead(n->in[0], b + keep, &got))
    if(got < n->size - keep)
      n->eof = 1;
    keep += got;
  }
  n->lim = keep;
  switch(n->method)
  {
  case M_AES:
    if(keep & 15)
      return SZ_ERROR_DATA;
    g_AesCbc_Decode(n->u.aes, b, keep >> 4);
    n->done = keep;
    return SZ_OK;
  case M_DELTA:
    Delta_Decode(n->delta, n->dist, b, keep);
    n->done = keep;
    return SZ_OK;
  case M_BCJ:   e = z7_BranchConvSt_X86_Dec(b, keep, n->pc, &n->x86); break;
  case M_PPC:   e = z7_BranchConv_PPC_Dec(b, keep, n->pc); break;
  case M_IA64:  e = z7_BranchConv_IA64_Dec(b, keep, n->pc); break;
  case M_ARM:   e = z7_BranchConv_ARM_Dec(b, keep, n->pc); break;
  case M_ARMT:  e = z7_BranchConv_ARMT_Dec(b, keep, n->pc); break;
  case M_SPARC: e = z7_BranchConv_SPARC_Dec(b, keep, n->pc); break;
  case M_ARM64: e = z7_BranchConv_ARM64_Dec(b, keep, n->pc); break;
  default:      e = z7_BranchConv_RISCV_Dec(b, keep, n->pc); break;
  }
  n->done = e - b;
  n->pc += n->done;
  if(!n->done && n->eof) /* the last bytes stay as they are */
    n->done = keep;
  return SZ_OK;
}

/* Less than *size only comes at the end of the data. */
static SRes noderead(struct SzNode *n, Byte *out, size_t *size)
{
  size_t todo = *size, num;
  SRes res = SZ_OK;

  if(n->left < todo)
    todo = (size_t) n->left;
  *size = todo;
  n->left -= todo;
  if(!todo)
    return SZ_OK;

  switch(n->method)
  {
  case M_SOURCE:
    num = todo;
    res = readat(n->z, n->filepos, out, &num);
    n->filepos += num;
    return res == SZ_OK && num != todo ? SZ_ERROR_INPUT_EOF : res;
  case M_COPY:
    num = todo;
    res = noderead(n->in[0], out, &num);
    return res == SZ_OK && num != todo ? SZ_ERROR_DATA : res;
  case M_BZIP2:
    return bunzip(n, out, todo);
  case M_DEFLATE: case M_DEFLATE64:
    return inflate(n, out, todo);
  case M_BCJ2:
    return bcj2(n, out, todo);
  case M_PPMD:
    if(!n->u.ppmd.init)
    {
      n->u.ppmd.init = 1;
      if(!Ppmd7z_RangeDec_Init(&n->u.ppmd.p.rc.dec))
        return n->u.ppmd.res != SZ_OK ? n->u.ppmd.res : SZ_ERROR_DATA;
    }
    while(todo--)
    {
      int sym = Ppmd7z_DecodeSymbol(&n->u.ppmd.p);

      if(sym < 0 || n->u.ppmd.extra)
        return n->u.ppmd.res != SZ_OK ? n->u.ppmd.res : SZ_ERROR_DATA;
      *out++ = sym;
    }
    return SZ_OK;
  case M_LZMA: case M_LZMA2:
    while(todo)
    {
      SizeT o = todo, i;
      ELzmaStatus st;

      if(n->pos == n->lim && !n->eof)
        RINOK(fill(n))
      i = n->lim - n->pos;
      if(n->method == M_LZMA)
        res = LzmaDec_DecodeToBuf(&n->u.lzma, out, &o, n->buf + n->pos, &i,
        LZMA_FINISH_ANY, &st);
      else
        res = Lzma2Dec_DecodeToBuf(&n->u.lzma2, out, &o, n->buf + n->pos, &i,
        LZMA_FINISH_ANY, &st);
      if(res != SZ_OK)
        return res;
      n->pos += i;
      out += o;
      todo -= o;
      if(!o && !i)
        return SZ_ERROR_DATA;
    }
    return SZ_OK;
  }

  while(todo)
  {
    if(n->pos == n->done)
    {
      RINOK(filter(n))
      if(!n->done)
        return SZ_ERROR_DATA;
    }
    num = n->done - n->pos;
    if(num > todo)
      num = todo;
    memcpy(out, n->buf + n->pos, num);
    n->pos += num;
    out += num;
    todo -= num;
  }
  return SZ_OK;
}

/* ------------------------------------------------- building the chain */

static void nodefree(struct SzNode *n)
{
  struct Seven *z;
  int i;

  if(!n)
    return;
  z = n->z;
  for(i = 0; i < 4; ++i)
    nodefree(n->in[i]);
  switch(n->method)
  {
  case M_LZMA:  LzmaDec_Free(&n->u.lzma, &z->alloc); break;
  case M_LZMA2: Lzma2Dec_Free(&n->u.lzma2, &z->alloc); break;
  case M_PPMD:  Ppmd7_Free(&n->u.ppmd.p, &z->alloc); break;
  case M_BCJ2:
    for(i = 0; i < 4; ++i)
      szfree(&z->alloc, n->u.bcj2.b[i]);
    break;
  case M_BZIP2:
    while(n->u.bz.base)
    {
      struct mh *next = n->u.bz.base->next;
      szfree(&z->alloc, n->u.bz.base);
      n->u.bz.base = next;
    }
    break;
  }
  szfree(&z->alloc, n->buf);
  szfree(&z->alloc, n);
}

static struct SzNode *nodenew(struct Seven *z, UInt32 method, UInt64 left,
size_t bufsize)
{
  struct SzNode *n;
  xadMasterBaseOf(z);

  if((n = (struct SzNode *) xadAllocVec(XADM sizeof(struct SzNode), XADMEMF_CLEAR)))
  {
    n->z = z;
    n->method = method;
    n->left = left;
    if((n->size = bufsize) && !(n->buf = szalloc(&z->alloc, bufsize)))
    {
      n->method = M_COPY;
      nodefree(n);
      n = 0;
    }
  }
  return n;
}

static SRes aeskey(struct Seven *z, struct SzNode *n, const Byte *p, UInt32 size)
{
  const Byte *pass = (const Byte *) z->ai->xai_Password;
  UInt32 salt, iv = 0, plen;
  Byte ivbuf[16];

  z->crypted = 1;
  if(!size)
    return SZ_ERROR_UNSUPPORTED;
  salt = p[0] >> 7;
  iv = (p[0] >> 6) & 1;
  if(p[0] & 0xC0)
  {
    if(size < 2)
      return SZ_ERROR_UNSUPPORTED;
    salt += p[1] >> 4;
    iv += p[1] & 15;
    if(size != 2 + salt + iv)
      return SZ_ERROR_UNSUPPORTED;
  }
  if((p[0] & 0x3F) > 24 && (p[0] & 0x3F) != 0x3F)
    return SZ_ERROR_UNSUPPORTED;
  if(!pass || !*pass)
  {
    z->err = XADERR_PASSWORD;
    return SZ_ERROR_READ;
  }
  plen = strlen((const char *) pass);
  if(plen > MAXPASS - 1)
    plen = MAXPASS - 1;
  memset(ivbuf, 0, 16);
  memcpy(ivbuf, p + 2 + salt, iv);

  if(!z->havekey || z->cycles != (p[0] & 0x3F) || z->saltsize != salt
  || memcmp(z->salt, p + 2, salt) || z->passsize != plen
  || memcmp(z->pass, pass, plen))
  {
    z->havekey = 1;
    z->cycles = p[0] & 0x3F;
    z->saltsize = salt;
    memcpy(z->salt, p + 2, salt);
    z->passsize = plen;
    memcpy(z->pass, pass, plen);
    if(z->cycles == 0x3F)
    {
      UInt32 i, k = salt;
      memset(z->key, 0, 32);
      memcpy(z->key, z->salt, salt);
      for(i = 0; i < plen && k < 32; ++i, k += 2)
        z->key[k] = pass[i];
    }
    else
    {
      /* a few megabytes to hash: do it in big pieces */
      UInt32 unit = salt + plen*2 + 8, per = LOOKSIZE/unit, i, num = 0, rounds;
      CSha256 sha;
      Byte *b, *c;

      if(!(b = szalloc(&z->alloc, LOOKSIZE)))
      {
        z->havekey = 0;
        return SZ_ERROR_MEM;
      }
      memset(b, 0, LOOKSIZE);
      for(i = 0, c = b; i < per; ++i, c += unit)
      {
        UInt32 j;
        memcpy(c, z->salt, salt);
        for(j = 0; j < plen; ++j)
          c[salt + j*2] = pass[j];
      }
      Sha256_Init(&sha);
      for(rounds = 1UL << z->cycles; rounds; rounds -= i)
      {
        for(i = 0, c = b + unit - 8; i < per && i < rounds; ++i, c += unit)
        {
          SetUi32(c, num)
          ++num;
        }
        Sha256_Update(&sha, b, i * unit);
      }
      Sha256_Final(&sha, z->key);
      szfree(&z->alloc, b);
    }
  }
  Aes_SetKey_Dec(n->u.aes + 4, z->key, 32);
  AesCbc_Init(n->u.aes, ivbuf);
  return SZ_OK;
}

struct Build {
  CSzFolder     f;
  const Byte   *data;
  const UInt64 *unpack, *pack;
  UInt64        start;
  UInt32        used;
};

static SRes build(struct Seven *z, struct Build *b, UInt32 ci,
struct SzNode **res)
{
  const CSzCoderInfo *c = &b->f.Coders[ci];
  const Byte *p = b->data + c->PropsOffset;
  UInt64 out = b->unpack[ci];
  UInt32 first = 0, i, j;
  struct SzNode *n;
  size_t buf = BUFSIZE;

  if(b->used & (1 << ci)) /* a circle */
    return SZ_ERROR_UNSUPPORTED;
  b->used |= 1 << ci;
  for(i = 0; i < ci; ++i)
    first += b->f.Coders[i].NumStreams;
  if(c->NumStreams != (c->MethodID == M_BCJ2 ? 4 : 1))
    return SZ_ERROR_UNSUPPORTED;

  switch(c->MethodID)
  {
  case M_COPY: case M_BCJ2: buf = 0; break;
  case M_DELTA: if(c->PropsSize != 1) return SZ_ERROR_UNSUPPORTED; break;
  case M_LZMA2: if(c->PropsSize != 1) return SZ_ERROR_UNSUPPORTED; break;
  case M_LZMA: case M_PPMD:
    if(c->PropsSize != 5) return SZ_ERROR_UNSUPPORTED;
    break;
  case M_ARM64: case M_RISCV:
    if(c->PropsSize && c->PropsSize != 4) return SZ_ERROR_UNSUPPORTED;
    break;
  case M_BCJ: case M_PPC: case M_IA64: case M_ARM: case M_ARMT: case M_SPARC:
    if(c->PropsSize) return SZ_ERROR_UNSUPPORTED;
    break;
  case M_BZIP2: case M_DEFLATE: case M_DEFLATE64: case M_AES: break;
  default: return SZ_ERROR_UNSUPPORTED;
  }
  if(!(n = *res = nodenew(z, M_COPY, out, buf)))
    return SZ_ERROR_MEM;

  /* n->method is only set once nodefree() may look at the decoder */
  switch(c->MethodID)
  {
  case M_LZMA:
    {
      Byte pr[5];
      UInt32 d = GetUi32(p+1);

      /* never more than the data can use */
      if(out < d)
        d = out < 4096 ? 4096 : (UInt32) out;
      pr[0] = p[0];
      SetUi32(pr+1, d)
      LzmaDec_Construct(&n->u.lzma);
      RINOK(LzmaDec_Allocate(&n->u.lzma, pr, 5, &z->alloc))
      LzmaDec_Init(&n->u.lzma);
    }
    break;
  case M_LZMA2:
    {
      Byte d = p[0];

      if(d > 40)
        return SZ_ERROR_UNSUPPORTED;
      while(d && (d == 40 || (UInt64) (2 | ((d-1) & 1)) << ((d-1)/2 + 11)
      >= out))
        --d;
      Lzma2Dec_Construct(&n->u.lzma2);
      RINOK(Lzma2Dec_Allocate(&n->u.lzma2, d, &z->alloc))
      Lzma2Dec_Init(&n->u.lzma2);
    }
    break;
  case M_PPMD:
    {
      UInt32 mem = GetUi32(p+1);

      if(p[0] < PPMD7_MIN_ORDER || p[0] > PPMD7_MAX_ORDER
      || mem < PPMD7_MIN_MEM_SIZE || mem > PPMD7_MAX_MEM_SIZE)
        return SZ_ERROR_UNSUPPORTED;
      Ppmd7_Construct(&n->u.ppmd.p);
      if(!Ppmd7_Alloc(&n->u.ppmd.p, mem, &z->alloc))
        return SZ_ERROR_MEM;
      Ppmd7_Init(&n->u.ppmd.p, p[0]);
      n->u.ppmd.in.Read = ppmdbyte;
      n->u.ppmd.p.rc.dec.Stream = &n->u.ppmd.in;
    }
    break;
  case M_BZIP2:
    if(!(n->u.bz.base = initmem(z->xad)))
      return SZ_ERROR_MEM;
    n->u.bz.s.bzalloc = bzalloc;
    n->u.bz.s.bzfree = bzfree;
    n->u.bz.s.opaque = n->u.bz.base;
    break;
  case M_DEFLATE: case M_DEFLATE64:
    n->u.inf.type = -1;
    break;
  case M_BCJ2:
    n->method = M_BCJ2;
    Bcj2Dec_Init(&n->u.bcj2.d);
    for(i = 0; i < 4; ++i)
    {
      if(!(n->u.bcj2.b[i] = szalloc(&z->alloc, BUFSIZE)))
        return SZ_ERROR_MEM;
      n->u.bcj2.d.bufs[i] = n->u.bcj2.d.lims[i] = n->u.bcj2.b[i];
    }
    break;
  case M_AES:
    RINOK(aeskey(z, n, p, c->PropsSize))
    break;
  case M_DELTA:
    Delta_Init(n->delta);
    n->dist = p[0] + 1;
    break;
  case M_ARM64: case M_RISCV:
    if(c->PropsSize)
      n->pc = GetUi32(p);
    if(n->pc & (c->MethodID == M_RISCV ? 1 : 3))
      return SZ_ERROR_UNSUPPORTED;
    break;
  case M_BCJ:
    n->x86 = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
    break;
  }
  n->method = c->MethodID;

  for(i = 0; i < c->NumStreams; ++i)
  {
    for(j = 0; j < b->f.NumBonds && b->f.Bonds[j].InIndex != first+i; ++j)
      ;
    if(j < b->f.NumBonds)
    {
      if(b->f.Bonds[j].OutIndex >= b->f.NumCoders)
        return SZ_ERROR_UNSUPPORTED;
      RINOK(build(z, b, b->f.Bonds[j].OutIndex, &n->in[i]))
      continue;
    }
    for(j = 0; j < b->f.NumPackStreams && b->f.PackStreams[j] != first+i; ++j)
      ;
    if(j == b->f.NumPackStreams)
      return SZ_ERROR_UNSUPPORTED;
    if(!(n->in[i] = nodenew(z, M_SOURCE, b->pack[j+1] - b->pack[j], 0)))
      return SZ_ERROR_MEM;
    n->in[i]->filepos = b->start + b->pack[j];
  }
  return SZ_OK;
}

/* on an error *res may still hold a part of the chain: free it */
static SRes openfolder(struct Seven *z, const CSzAr *p, UInt32 fo,
UInt64 start, struct SzNode **res)
{
  struct Build b;
  CSzData sd;

  *res = 0;
  b.data = sd.Data = p->CodersData + p->FoCodersOffsets[fo];
  sd.Size = p->FoCodersOffsets[fo+1] - p->FoCodersOffsets[fo];
  RINOK(SzGetNextFolderItem(&b.f, &sd))
  if(sd.Size || b.f.UnpackStream != p->FoToMainUnpackSizeIndex[fo]
  || b.f.UnpackStream >= b.f.NumCoders)
    return SZ_ERROR_FAIL;
  b.unpack = p->CoderUnpackSizes + p->FoToCoderUnpackSizes[fo];
  b.pack = p->PackPositions + p->FoStartPackStreamIndex[fo];
  b.start = start;
  b.used = 0;
  return build(z, &b, b.f.UnpackStream, res);
}

/* 7zArcIn.c uses this for a packed header */
SRes SzAr_DecodeFolder(const CSzAr *p, UInt32 fo, ILookInStreamPtr stream,
UInt64 start, Byte *out, size_t size, ISzAllocPtr alloc)
{
  struct Seven *z = Z7_CONTAINER_FROM_VTBL(alloc, struct Seven, alloc);
  struct SzNode *n;
  size_t got = size;
  SRes res;

  (void) stream;
  if((res = openfolder(z, p, fo, start, &n)) == SZ_OK
  && (res = noderead(n, out, &got)) == SZ_OK)
  {
    if(got != size)
      res = SZ_ERROR_DATA;
    else if(SzBitWithVals_Check(&p->FolderCRCs, fo)
    && CrcCalc(out, size) != p->FolderCRCs.Vals[fo])
      res = SZ_ERROR_CRC;
  }
  nodefree(n);
  return res;
}

/* --------------------------------------------------------- the client */

static xadERROR xaderr(struct Seven *z, SRes res)
{
  if(res == SZ_OK)
    return XADERR_OK;
  if(z->err)
    return z->err;
  /* with a wrong password the data is nonsense */
  if(z->crypted && (res == SZ_ERROR_DATA || res == SZ_ERROR_CRC
  || res == SZ_ERROR_ARCHIVE))
    return XADERR_PASSWORD;
  switch(res)
  {
  case SZ_ERROR_MEM:         return XADERR_NOMEMORY;
  case SZ_ERROR_CRC:         return XADERR_CHECKSUM;
  case SZ_ERROR_UNSUPPORTED: return XADERR_NOTSUPPORTED;
  case SZ_ERROR_INPUT_EOF:   return XADERR_INPUT;
  case SZ_ERROR_DATA:        return XADERR_DECRUNCH;
  }
  return XADERR_ILLEGALDATA;
}

static void inittables(struct xadMasterBase *xadMasterBase)
{
  static volatile int ready;
  struct ExecBase *SysBase = (struct ExecBase *) xadMasterBase->xmb_SysBase;

  if(!ready)
  {
    Forbid(); /* two programs may start with their first archive together */
    if(!ready)
    {
      CrcGenerateTable();
      AesGenTables();
      Sha256Prepare();
      ready = 1;
    }
    Permit();
  }
}

static xadUINT32 packsize(const CSzAr *p, UInt32 fo)
{
  UInt64 s = p->PackPositions[p->FoStartPackStreamIndex[fo+1]]
  - p->PackPositions[p->FoStartPackStreamIndex[fo]];

  return s >> 32 ? 0xFFFFFFFF : (xadUINT32) s;
}

/* a folder with an AES coder in it */
static int iscrypted(const CSzAr *p, UInt32 fo)
{
  CSzFolder f;
  CSzData sd;
  UInt32 i;

  sd.Data = p->CodersData + p->FoCodersOffsets[fo];
  sd.Size = p->FoCodersOffsets[fo+1] - p->FoCodersOffsets[fo];
  if(SzGetNextFolderItem(&f, &sd) == SZ_OK)
    for(i = 0; i < f.NumCoders; ++i)
      if(f.Coders[i].MethodID == M_AES)
        return 1;
  return 0;
}

XADRECOGDATA(SevenZ)
{
  return size >= k7zStartHeaderSize && data[0] == '7' && data[1] == 'z'
  && data[2] == 0xBC && data[3] == 0xAF && data[4] == 0x27 && data[5] == 0x1C
  && !data[6];
}

XADGETINFO(SevenZ)
{
  struct Seven *z;
  CSzArEx *db;
  UInt32 i;
  UInt32 lastfo = (UInt32) -1;
  int crypted = 0;
  xadERROR err;
  Byte *look;

  if(!(z = (struct Seven *) xadAllocVec(XADM sizeof(struct Seven),
  XADMEMF_CLEAR)))
    return XADERR_NOMEMORY;
  ai->xai_PrivateClient = z;
  z->ai = ai;
  z->xad = xadMasterBase;
  z->alloc.Alloc = szalloc;
  z->alloc.Free = szfree;
  z->seek.Read = seekread;
  z->seek.Seek = seekseek;
  db = &z->db;
  SzArEx_Init(db);
  inittables(xadMasterBase);

  if(!(look = szalloc(&z->alloc, LOOKSIZE)))
    return XADERR_NOMEMORY;
  LookToRead2_CreateVTable(&z->look, False);
  z->look.realStream = &z->seek;
  z->look.buf = look;
  z->look.bufSize = LOOKSIZE;
  LookToRead2_INIT(&z->look)
  err = xaderr(z, SzArEx_Open(db, &z->look.vt, &z->alloc, &z->alloc));
  szfree(&z->alloc, look);
  if(z->crypted)
    ai->xai_Flags |= XADAIF_CRYPTED;

  for(i = 0; !err && i < db->NumFiles; ++i)
  {
    size_t len = db->FileNameOffsets ? db->FileNameOffsets[i+1]
    - db->FileNameOffsets[i] : 0;
    const Byte *name = len ? db->FileNames + db->FileNameOffsets[i]*2 : 0;
    UInt64 size = SzArEx_GetFileSize(db, i);
    UInt32 fo = db->FileToFolder[i], attr = 0;
    struct xadFileInfo *fi;

    if(SzBitWithVals_Check(&db->Attribs, i))
      attr = db->Attribs.Vals[i];
    if(!(fi = (struct xadFileInfo *) xadAllocObjectA(XADM XADOBJ_FILEINFO, 0)))
    {
      err = XADERR_NOMEMORY;
      break;
    }
    if(len > 1)
      fi->xfi_FileName = xadConvertName(XADM CHARSET_HOST, XAD_CHARACTERSET,
      CHARSET_UNICODE_UCS2_LITTLEENDIAN, XAD_STRINGSIZE, len-1, XAD_CSTRING,
      name, TAG_DONE);
    else /* an archive of one file without a name */
    {
      fi->xfi_FileName = xadGetDefaultName(XADM XAD_ARCHIVEINFO, ai,
      XAD_EXTENSION, ".7z", TAG_DONE);
      fi->xfi_Flags |= XADFIF_NOFILENAME;
    }
    if(!fi->xfi_FileName)
    {
      xadFreeObjectA(XADM fi, 0);
      err = XADERR_NOMEMORY;
      break;
    }
    fi->xfi_Flags |= XADFIF_XADSTRFILENAME;
    fi->xfi_PrivateInfo = (xadPTR) i;
    fi->xfi_Size = size >> 32 ? 0xFFFFFFFF : (UInt32) size;

    if(SzArEx_IsDir(db, i))
      fi->xfi_Flags |= XADFIF_DIRECTORY;
    else if(fo != (UInt32) -1)
    {
      if(fo != lastfo)
      {
        fi->xfi_CrunchSize = packsize(&db->db, fo);
        crypted = iscrypted(&db->db, fo);
        lastfo = fo;
      }
      if(db->FolderToFile[fo+1] - db->FolderToFile[fo] > 1
      && db->UnpackPositions[db->FolderToFile[fo+1]]
      - db->UnpackPositions[db->FolderToFile[fo]] != size)
      {
        fi->xfi_Flags |= XADFIF_GROUPED;
        fi->xfi_GroupCrSize = packsize(&db->db, fo);
        fi->xfi_CrunchSize = 0;
        if(i + 1 == db->FolderToFile[fo+1])
          fi->xfi_Flags |= XADFIF_ENDOFGROUP;
      }
      if(crypted)
      {
        fi->xfi_Flags |= XADFIF_CRYPTED;
        ai->xai_Flags |= XADAIF_CRYPTED;
      }
    }

    if(attr & 0x8000) /* p7zip and 7-Zip outside Windows */
      xadConvertProtection(XADM XAD_PROTUNIX, attr >> 16,
      XAD_GETPROTFILEINFO, fi, TAG_DONE);
    else if(attr)
      xadConvertProtection(XADM XAD_PROTMSDOS, attr & 0xFF,
      XAD_GETPROTFILEINFO, fi, TAG_DONE);

    if(SzBitWithVals_Check(&db->MTime, i))
    {
      UInt64 t = ((UInt64) db->MTime.Vals[i].High << 32)
      | db->MTime.Vals[i].Low;
      /* from 100 ns since 1601 to seconds since 1970 */
      t /= 10000000;
      t = t > 11644473600ULL ? t - 11644473600ULL : 0;
      xadConvertDates(XADM XAD_DATEUNIX, t >> 32 ? 0xFFFFFFFF : (UInt32) t,
      XAD_MAKELOCALDATE, 1, XAD_GETDATEXADDATE, &fi->xfi_Date, TAG_DONE);
    }
    else
    {
      fi->xfi_Flags |= XADFIF_NODATE;
      xadConvertDates(XADM XAD_DATECURRENTTIME, 1, XAD_GETDATEXADDATE,
      &fi->xfi_Date, TAG_DONE);
    }
    err = xadAddFileEntryA(XADM fi, ai, 0);
  }

  if(err && ai->xai_FileInfo)
  {
    ai->xai_Flags |= XADAIF_FILECORRUPT;
    ai->xai_LastError = err;
    err = XADERR_OK;
  }
  return err;
}

XADUNARCHIVE(SevenZ)
{
  struct Seven *z = (struct Seven *) ai->xai_PrivateClient;
  CSzArEx *db = &z->db;
  UInt32 i = (UInt32) ai->xai_CurFile->xfi_PrivateInfo;
  UInt32 fo = db->FileToFolder[i], crc = CRC_INIT_VAL;
  UInt64 left = SzArEx_GetFileSize(db, i), at;
  xadERROR err = XADERR_OK;
  SRes res = SZ_OK;
  Byte *buf;

  if(fo == (UInt32) -1 || !left)
    return XADERR_OK;
  if(left >> 32)
    return XADERR_NOTSUPPORTED;
  if(!(buf = szalloc(&z->alloc, BUFSIZE)))
    return XADERR_NOMEMORY;

  z->err = XADERR_OK;
  z->crypted = (ai->xai_CurFile->xfi_Flags & XADFIF_CRYPTED) != 0;
  at = db->UnpackPositions[i] - db->UnpackPositions[db->FolderToFile[fo]];
  if(!z->root || z->folder != fo || z->at > at)
  {
    nodefree(z->root);
    z->folder = fo;
    z->at = 0;
    res = openfolder(z, &db->db, fo, db->dataPos, &z->root);
  }
  while(res == SZ_OK && !err && left)
  {
    int skip = z->at < at;
    size_t size = BUFSIZE, want;

    if(skip && at - z->at < size)
      size = (size_t) (at - z->at);
    else if(!skip && left < size)
      size = (size_t) left;
    want = size;
    res = noderead(z->root, buf, &size);
    if(res == SZ_OK && size != want)
      res = SZ_ERROR_DATA;
    if(res != SZ_OK)
      break;
    z->at += size;
    if(!skip)
    {
      left -= size;
      crc = CrcUpdate(crc, buf, size);
      err = xadHookAccess(XADM XADAC_WRITE, size, buf, ai);
    }
  }
  if(res == SZ_OK && !err && SzBitWithVals_Check(&db->CRCs, i)
  && CRC_GET_DIGEST(crc) != db->CRCs.Vals[i])
    err = z->crypted ? XADERR_PASSWORD : XADERR_CHECKSUM;
  if(res != SZ_OK)
  {
    err = xaderr(z, res);
    nodefree(z->root); /* its state is of no use any more */
    z->root = 0;
  }
  szfree(&z->alloc, buf);
  return err;
}

XADFREE(SevenZ)
{
  struct Seven *z = (struct Seven *) ai->xai_PrivateClient;

  if(z)
  {
    nodefree(z->root);
    SzArEx_Free(&z->db, &z->alloc);
    memset(z, 0, sizeof(struct Seven)); /* the key */
    xadFreeObjectA(XADM z, 0);
    ai->xai_PrivateClient = 0;
  }
}

XADFIRSTCLIENT(SevenZ) {
  XADNEXTCLIENT,
  XADCLIENT_VERSION,
  12,
  SEVENZ_VERSION,
  SEVENZ_REVISION,
  k7zStartHeaderSize,
  XADCF_FILEARCHIVER|XADCF_FREEFILEINFO|XADCF_FREEXADSTRINGS,
  0,
  "7z",
  XADRECOGDATAP(SevenZ),
  XADGETINFOP(SevenZ),
  XADUNARCHIVEP(SevenZ),
  XADFREEP(SevenZ)
};
