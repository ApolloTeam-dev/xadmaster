/* nodedec.h: Inflate, Deflate64 and bzip2 out of a struct SzNode, for the 7z
   and the Zip client.

   The client includes bzip2.c and the LZMA SDK's 7zTypes.h, defines
   NODEDEC_STRUCT and includes this file for struct Inflate; then it defines
   struct SzNode with buf, pos, lim, eof, big (Deflate64), u.inf and u.bz, and a
   function fill() that gets the next input; then it includes this file again. */

#ifdef NODEDEC_STRUCT
#undef NODEDEC_STRUCT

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

#else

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
  int big = n->big;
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

#endif
