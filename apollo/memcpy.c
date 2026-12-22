/* memcpy() for clients: the one of libnix needs SysBase from the C startup
   code. The 68080 reads and writes longwords at any address.

   This file is part of the XAD library system and may be redistributed
   under the terms of the GNU Lesser General Public License, version 2.1 or
   later. See libxad/lgpl.txt.
*/

#include <stddef.h>

/* or gcc turns the loop into a call of memcpy() */
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dest, const void *src, size_t n)
{
  unsigned long *d = dest;
  const unsigned long *s = src;
  unsigned char *db;
  const unsigned char *sb;
  size_t i;

  for(i = n >> 4; i; --i)
  {
    *d++ = *s++;
    *d++ = *s++;
    *d++ = *s++;
    *d++ = *s++;
  }
  for(i = (n >> 2) & 3; i; --i)
    *d++ = *s++;
  db = (unsigned char *) d;
  sb = (const unsigned char *) s;
  for(i = n & 3; i; --i)
    *db++ = *sb++;
  return dest;
}
