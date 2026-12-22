/* zipaes.h: the encryption of WinZip (AE-1 and AE-2) for the Zip client:
   AES-CTR, HMAC-SHA1 and PBKDF2. SHA-1 is written from FIPS 180-4; AES is that
   of the LZMA SDK (public domain). */

struct Sha1 {
  xadUINT32 h[5];
  xadUINT32 count;      /* bytes; the length field takes 2^29 at most twice */
  xadUINT32 high;       /* bytes >> 32 */
  xadUINT8  buf[64];
};

struct Hmac {
  xadUINT32   inner[5], outer[5]; /* the state after the key block */
  struct Sha1 s;
};

struct ZipAES {
  xadUINT32   left;     /* encrypted bytes still to come */
  xadUINT32   maclen;   /* bytes of the code seen */
  xadUINT32   used;     /* used bytes of the key stream block, 0: none */
  xadUINT32   aes[AES_NUM_IVMRK_WORDS];
  xadUINT8    stream[16];
  xadUINT8    mac[10];
  struct Hmac hmac;
};

#define ROL(x,n) (((x) << (n)) | ((x) >> (32-(n))))
#define SHA1_ROUND(a,b,c,d,e,f,k) \
  e += ROL(a,5); e += (f); e += *w++; e += (k); b = ROL(b,30);
#define SHA1_FIVE(F,k) \
  SHA1_ROUND(a,b,c,d,e,F(b,c,d),k) SHA1_ROUND(e,a,b,c,d,F(a,b,c),k) \
  SHA1_ROUND(d,e,a,b,c,F(e,a,b),k) SHA1_ROUND(c,d,e,a,b,F(d,e,a),k) \
  SHA1_ROUND(b,c,d,e,a,F(c,d,e),k)
#define SHA1_CH(b,c,d)  (((c ^ d) & b) ^ d)
#define SHA1_PAR(b,c,d) (b ^ c ^ d)
#define SHA1_MAJ(b,c,d) (((b | c) & d) | (b & c))

static void sha1_block(xadUINT32 *h, const xadUINT8 *data)
{
  xadUINT32 W[80], *w = W, a, b, c, d, e, i;

  for(i = 0; i < 16; ++i, data += 4)
    *w++ = EndGetM32(data);
  for(i = 0; i < 64; ++i, ++w)
  {
    a = w[-3];
    a ^= w[-8];
    a ^= w[-14];
    a ^= w[-16];
    *w = ROL(a, 1);
  }
  w = W;
  a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
  for(i = 0; i < 4; ++i)
  {
    SHA1_FIVE(SHA1_CH, 0x5A827999)
  }
  for(i = 0; i < 4; ++i)
  {
    SHA1_FIVE(SHA1_PAR, 0x6ED9EBA1)
  }
  for(i = 0; i < 4; ++i)
  {
    SHA1_FIVE(SHA1_MAJ, 0x8F1BBCDC)
  }
  for(i = 0; i < 4; ++i)
  {
    SHA1_FIVE(SHA1_PAR, 0xCA62C1D6)
  }
  h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static void sha1_init(struct Sha1 *s)
{
  s->h[0] = 0x67452301; s->h[1] = 0xEFCDAB89; s->h[2] = 0x98BADCFE;
  s->h[3] = 0x10325476; s->h[4] = 0xC3D2E1F0;
  s->count = s->high = 0;
}

static void sha1_add(struct Sha1 *s, const xadUINT8 *data, xadUINT32 len)
{
  xadUINT32 pos = s->count & 63, n;

  if((s->count += len) < len)
    ++s->high;
  while(len)
  {
    if(!pos && len >= 64)
    {
      sha1_block(s->h, data);
      n = 64;
    }
    else
    {
      if((n = 64 - pos) > len)
        n = len;
      memcpy(s->buf + pos, data, n);
      if((pos += n) == 64)
      {
        sha1_block(s->h, s->buf);
        pos = 0;
      }
    }
    data += n;
    len -= n;
  }
}

static void sha1_end(struct Sha1 *s, xadUINT8 *out)
{
  xadUINT32 bits[2], pos = s->count & 63, i;

  bits[0] = (s->high << 3) | (s->count >> 29);
  bits[1] = s->count << 3;
  s->buf[pos++] = 0x80;
  if(pos > 56)
  {
    memset(s->buf + pos, 0, 64 - pos);
    sha1_block(s->h, s->buf);
    pos = 0;
  }
  memset(s->buf + pos, 0, 56 - pos);
  for(i = 0; i < 8; ++i)
    s->buf[56+i] = bits[i >> 2] >> (24 - 8*(i & 3));
  sha1_block(s->h, s->buf);
  for(i = 0; i < 20; ++i)
    out[i] = s->h[i >> 2] >> (24 - 8*(i & 3));
}

/* sets the state to that after the first block, which holds the key */
static void hmac_start(struct Hmac *m, int outer)
{
  memcpy(m->s.h, outer ? m->outer : m->inner, 20);
  m->s.count = 64;
  m->s.high = 0;
}

static void hmac_key(struct Hmac *m, const xadUINT8 *key, xadUINT32 len)
{
  xadUINT8 k[64], i;

  memset(k, 0, 64);
  if(len > 64)
  {
    sha1_init(&m->s);
    sha1_add(&m->s, key, len);
    sha1_end(&m->s, k);
  }
  else
    memcpy(k, key, len);
  for(i = 0; i < 64; ++i)
    k[i] ^= 0x36;
  sha1_init(&m->s);
  sha1_block(m->s.h, k);
  memcpy(m->inner, m->s.h, 20);
  for(i = 0; i < 64; ++i)
    k[i] ^= 0x36 ^ 0x5C;
  sha1_init(&m->s);
  sha1_block(m->s.h, k);
  memcpy(m->outer, m->s.h, 20);
  hmac_start(m, 0);
}

static void hmac_end(struct Hmac *m, xadUINT8 *out)
{
  xadUINT8 d[20];

  sha1_end(&m->s, d);
  hmac_start(m, 1);
  sha1_add(&m->s, d, 20);
  sha1_end(&m->s, out);
}

/* PBKDF2 with 1000 rounds, as WinZip uses it. m is only working space. */
static void pbkdf2(struct Hmac *m, const xadUINT8 *pwd, xadUINT32 pwdlen,
const xadUINT8 *salt, xadUINT32 saltlen, xadUINT8 *out, xadUINT32 len)
{
  xadUINT8 u[20], t[20], num[4];
  xadUINT32 block, i, j;

  hmac_key(m, pwd, pwdlen);
  for(block = 1; len; ++block)
  {
    num[0] = num[1] = num[2] = 0;
    num[3] = block;
    hmac_start(m, 0);
    sha1_add(&m->s, salt, saltlen);
    sha1_add(&m->s, num, 4);
    hmac_end(m, u);
    memcpy(t, u, 20);
    for(i = 1; i < 1000; ++i)
    {
      hmac_start(m, 0);
      sha1_add(&m->s, u, 20);
      hmac_end(m, u);
      for(j = 0; j < 20; ++j)
        t[j] ^= u[j];
    }
    j = len < 20 ? len : 20;
    memcpy(out, t, j);
    out += j;
    len -= j;
  }
}

/* Decrypts len bytes from the archive in place. Returns how many of them are
   data; what follows the data is the authentication code. */
static xadUINT32 zipaes_block(struct ZipAES *a, xadUINT8 *p, xadUINT32 len)
{
  xadUINT32 data = len < a->left ? len : a->left, n;

  for(n = data; n < len && a->maclen < 10; ++n)
    a->mac[a->maclen++] = p[n];
  a->left -= data;
  sha1_add(&a->hmac.s, p, data);

  n = data;
  while(n && a->used)
  {
    *p++ ^= a->stream[a->used];
    a->used = (a->used + 1) & 15;
    --n;
  }
  AesCtr_Code((UInt32 *) a->aes, p, n >> 4);
  p += n & ~15;
  if((n &= 15))
  {
    memset(a->stream, 0, 16);
    AesCtr_Code((UInt32 *) a->aes, a->stream, 1);
    for(; a->used < n; ++a->used)
      *p++ ^= a->stream[a->used];
  }
  return data;
}
