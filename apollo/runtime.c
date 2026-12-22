/* Small C runtime for xadmaster.library on the Apollo V4.

   The libnix versions of these functions need the C startup code (they use
   a global UtilityBase, or stdio), which a library does not have.

   This file is part of the XAD library system and may be redistributed
   under the terms of the GNU Lesser General Public License, version 2.1 or
   later. See libxad/lgpl.txt.
*/

#include <stddef.h>
#include <exec/types.h>
#include <libraries/xadmaster.h>

/* The structures are public: clients and programs built with SAS/C rely on
   the m68k two-byte alignment. */
_Static_assert(offsetof(struct xadFileInfo, xfi_FileName) == 20, "xfi_FileName");
_Static_assert(offsetof(struct xadFileInfo, xfi_DataPos) == 80, "xfi_DataPos");

static int lower(int c)
{
  return (c >= 'A' && c <= 'Z') ? c + 'a' - 'A' : c;
}

int strnicmp(const char *a, const char *b, size_t n)
{
  for(; n; --n)
  {
    int ca = lower(*(const unsigned char *)a++);
    int cb = lower(*(const unsigned char *)b++);

    if(ca != cb)
      return ca - cb;
    if(!ca)
      break;
  }
  return 0;
}

int stricmp(const char *a, const char *b)
{
  return strnicmp(a, b, ~(size_t)0);
}

/* The conversions the clients use: %ld %lu %lx %lc %s, with -, 0, a width and,
   for %s, a precision. No stdio behind it. */
int sprintf(char *dest, const char *fmt, ...)
{
  __builtin_va_list ap;
  char *d = dest;

  __builtin_va_start(ap, fmt);
  while(*fmt)
  {
    char buf[12], pad = ' ';
    const char *s = buf;
    int width = 0, prec = -1, len = 0, neg = 0, left = 0;

    if(*fmt != '%')
    {
      *d++ = *fmt++;
      continue;
    }
    if(*++fmt == '-')
    {
      left = 1;
      ++fmt;
    }
    if(*fmt == '0')
      pad = *fmt++;
    while(*fmt >= '0' && *fmt <= '9')
      width = width * 10 + *fmt++ - '0';
    if(*fmt == '.')
      for(prec = 0, ++fmt; *fmt >= '0' && *fmt <= '9'; )
        prec = prec * 10 + *fmt++ - '0';
    if(*fmt == 'l') /* int and long are the same size here */
      ++fmt;
    if(!*fmt)
      break;
    switch(*fmt)
    {
    case 's':
      s = __builtin_va_arg(ap, const char *);
      while((prec < 0 || len < prec) && s[len])
        ++len;
      break;
    case 'd': case 'u': case 'x':
      {
        ULONG v = __builtin_va_arg(ap, ULONG);
        ULONG base = *fmt == 'x' ? 16 : 10;
        char *e = buf + sizeof(buf);

        if(*fmt == 'd' && (LONG)v < 0)
        {
          neg = 1;
          v = -v;
        }
        do
          *--e = "0123456789abcdef"[v % base];
        while((v /= base));
        s = e;
        len = buf + sizeof(buf) - e;
      }
      break;
    case 'c':
      buf[0] = __builtin_va_arg(ap, ULONG);
      len = 1;
      break;
    default: /* %% and anything unknown */
      buf[0] = *fmt;
      len = 1;
    }
    ++fmt;
    width -= len + neg;
    if(neg && pad == '0')
      *d++ = '-';
    while(!left && width-- > 0)
      *d++ = pad;
    if(neg && pad != '0')
      *d++ = '-';
    while(len--)
      *d++ = *s++;
    while(left && width-- > 0)
      *d++ = ' ';
  }
  __builtin_va_end(ap);
  *d = 0;
  return d - dest;
}
