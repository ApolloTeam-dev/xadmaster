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

/* Only what the Zip client asks for ("QL_TASK:0406%08lx"): plain text and
   %08lx, always eight hex digits. */
int sprintf(char *dest, const char *fmt, ...)
{
  static const char spec[] = "%08lx";
  __builtin_va_list ap;
  char *d = dest;

  __builtin_va_start(ap, fmt);
  while(*fmt)
  {
    if(!strnicmp(fmt, spec, sizeof(spec)-1))
    {
      ULONG v = __builtin_va_arg(ap, ULONG);
      int shift;

      for(shift = 28; shift >= 0; shift -= 4)
        *d++ = "0123456789abcdef"[(v >> shift) & 15];
      fmt += sizeof(spec)-1;
    }
    else
      *d++ = *fmt++;
  }
  __builtin_va_end(ap);
  *d = 0;
  return d - dest;
}
