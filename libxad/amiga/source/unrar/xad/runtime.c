/* RAR client: what the C++ code and the compiler's libraries need from C,
   without the startup code of a program.

   Part of the RAR client for xadmaster.library, Apollo Team 2026. This file
   is freeware like UnRAR itself and is under the same licence (license.txt):

   UnRAR source code may be used in any software to handle
   RAR archives without limitations free of charge, but cannot be
   used to develop RAR (WinRAR) compatible archiver and to
   re-create RAR compression algorithm, which is proprietary.
   Distribution of modified UnRAR source code in separate form
   or as a part of other software is permitted, provided that
   full text of this paragraph, starting from "UnRAR source code"
   words, is included in license, or in documentation if license
   is not available, and in source code comments of resulting package. */

#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include <wchar.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include "xadrar.h"

extern struct ExecBase *SysBase;

/* ------------------------------------------------------------- memory */

struct Mem
{
  struct Mem *next, *prev;
  size_t size;
  ULONG pad;
};
static struct Mem *list;

/* or gcc turns the loop into a call of memcpy() */
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void *memcpy(void *dest, const void *src, size_t n)
{
  ULONG *d = dest;
  const ULONG *s = src;
  UBYTE *db;
  const UBYTE *sb;
  size_t i;

  /* a 68080 reads and writes longwords at any address */
  for(i = n >> 4; i; --i)
  {
    *d++ = *s++;
    *d++ = *s++;
    *d++ = *s++;
    *d++ = *s++;
  }
  for(i = (n >> 2) & 3; i; --i)
    *d++ = *s++;
  db = (UBYTE *) d;
  sb = (const UBYTE *) s;
  for(i = n & 3; i; --i)
    *db++ = *sb++;
  return dest;
}

/* That of libnix copies 2 bytes for each wchar_t, which has 4. */
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n)
{
  return memcpy(d, s, n * sizeof(wchar_t));
}

void *malloc(size_t n)
{
  struct Mem *m;

  if(n > 0x7FFFFF00 || !(m = AllocVec(n + sizeof(struct Mem), MEMF_ANY)))
    return 0;
  m->size = n;
  m->prev = 0;
  if((m->next = list))
    list->prev = m;
  list = m;
  return m + 1;
}

void free(void *p)
{
  if(p)
  {
    struct Mem *m = (struct Mem *) p - 1;

    if(m->prev)
      m->prev->next = m->next;
    else
      list = m->next;
    if(m->next)
      m->next->prev = m->prev;
    FreeVec(m);
  }
}

void *calloc(size_t a, size_t b)
{
  void *p;

  if(b && a > (size_t) -1 / b)
    return 0;
  if((p = malloc(a * b)))
    memset(p, 0, a * b);
  return p;
}

void *realloc(void *o, size_t n)
{
  void *p = malloc(n);

  if(p && o)
  {
    size_t l = ((struct Mem *) o)[-1].size;
    memcpy(p, o, l < n ? l : n);
    free(o);
  }
  return p;
}

/* What the C++ library keeps for itself, after the last archive. */
void RarFreeAll(void)
{
  while(list)
    free(list + 1);
}

/* ---------------------------------------------------------- the rest */

/* Only for errors in the program itself: a library cannot end its caller. */
void abort(void)
{
  for(;;)
    Wait(0);
}

void exit(int r)
{
  abort();
}

/* std::to_wstring() of a number is all that comes here */
int vswprintf(wchar_t *d, size_t max, const wchar_t *fmt, va_list ap)
{
  wchar_t buf[12];
  int n = 0, i = 0;
  unsigned long v = va_arg(ap, unsigned long);

  do
    buf[n++] = '0' + v % 10;
  while((v /= 10));
  if((size_t) n >= max)
    return -1;
  while(n)
    d[i++] = buf[--n];
  d[i] = 0;
  return i;
}

/* UnRAR code the client never gets to calls these. */
int swprintf(wchar_t *d, size_t max, const wchar_t *fmt, ...)
{
  if(max)
    *d = 0;
  return 0;
}
void *fopen(const char *n, const char *m)       { return 0; }
int fclose(void *f)                             { return 0; }
size_t fread(void *p, size_t s, size_t n, void *f) { return 0; }
int write(int f, const void *p, size_t n)       { return -1; }
char *getenv(const char *n)                     { return 0; }
char *getcwd(char *b, size_t n)                 { return 0; }
int getpid(void)                                { return 0x52415221; }
void *localeconv(void)
{
  static char *lc[16] = { "", "", "", "", "", "", "", "", "", "" };
  return lc;
}
long time(long *t)
{
  if(t)
    *t = 0;
  return 0;
}

/* Heads of the linker's lists of constructors, normally in the startup code.
   A list ends at the 0 that starts the next one. */
const long __CTOR_LIST__[1] __attribute__((section(".list___CTOR_LIST__"))) = {0};
const long __DTOR_LIST__[1] __attribute__((section(".list___DTOR_LIST__"))) = {0};
const long __INIT_LIST__[1] __attribute__((section(".list___INIT_LIST__"))) = {0};
const long __EXIT_LIST__[1] __attribute__((section(".list___EXIT_LIST__"))) = {0};
const long eol[1] __attribute__((section(".end_of_lists"),used)) = {0};
const long eodl[1] __attribute__((section(".end_of_dlists"),used)) = {0};
