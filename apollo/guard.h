/* Memory check for test builds of xadmaster.library: make OUT=build-guard
   EXTRA=-DXAD_GUARD. Never ship such a build.

   Every block the library or a client gets lies between two zones with a
   pattern. When the block is freed, both zones are compared; a changed one
   gives a line in RAM:xadguard.log. LibClose adds a line with the number of
   blocks that are still in use: a number that keeps growing is a leak.
   Writes further than a zone away, on the stack or into memory the program
   got elsewhere are not seen.

   This file is part of the XAD library system and may be redistributed
   under the terms of the GNU Lesser General Public License, version 2.1 or
   later. See libxad/lgpl.txt.
*/
#ifndef XAD_GUARD_H
#define XAD_GUARD_H

#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <string.h>

#define GUARD_FRONT 256
#define GUARD_BACK  4096
#define GUARD_LONG  0xA5C3965AUL
#define GUARD_BYTE(i) ((UBYTE)(GUARD_LONG >> (24 - 8 * ((i) & 3))))

static LONG guard_live; /* blocks in use; changed under Forbid() */

static void guard_log(struct xadMasterBaseP *xadMasterBase, const char *text)
{
  struct DosLibrary *DOSBase = xadMasterBase->xmb_DOSBase;
  BPTR fh;

  if((fh = Open("RAM:xadguard.log", MODE_READWRITE)))
  {
    Seek(fh, 0, OFFSET_END);
    Write(fh, (APTR) text, strlen(text));
    Close(fh);
  }
}

static void guard_fill(UBYTE *p, ULONG n)
{
  ULONG *l = (ULONG *) p; /* may be odd: the 68080 allows that */

  for(n /= 4; n; --n)
    *l++ = GUARD_LONG;
}

/* gives the number of changed bytes, first and last get their places */
static ULONG guard_check(const UBYTE *p, ULONG n, LONG *first, LONG *last)
{
  const ULONG *l = (const ULONG *) p;
  ULONG i, bad = 0;

  for(i = n / 4; i && *l == GUARD_LONG; --i)
    ++l;
  if(!i)
    return 0;

  for(i = 0; i < n; ++i)
  {
    if(p[i] != GUARD_BYTE(i))
    {
      if(!bad++)
        *first = i;
      *last = i;
    }
  }
  return bad;
}

static APTR guard_alloc(struct xadMasterBaseP *xadMasterBase, ULONG size, ULONG flags)
{
  struct ExecBase *SysBase = xadMasterBase->xmb_SysBase;
  UBYTE *p;

  if(size > 0x7FFFFFFFUL - GUARD_FRONT - GUARD_BACK)
    return 0;
  if(!(p = AllocMem(size + GUARD_FRONT + GUARD_BACK, flags)))
    return 0;
  guard_fill(p, GUARD_FRONT);
  guard_fill(p + GUARD_FRONT + size, GUARD_BACK);
  Forbid();
  ++guard_live;
  Permit();
  return p + GUARD_FRONT;
}

/* size comes from the block's own header, so look at the front zone first */
static void guard_free(struct xadMasterBaseP *xadMasterBase, APTR mem, ULONG size, ULONG type)
{
  struct ExecBase *SysBase = xadMasterBase->xmb_SysBase;
  UBYTE *p = (UBYTE *) mem - GUARD_FRONT;
  LONG first = 0, last = 0;
  ULONG bad;
  char text[160];

  if((bad = guard_check(p, GUARD_FRONT, &first, &last)))
  {
    sprintf(text, "OVERWRITE before a block: size %ld type %ld, %ld bytes, %ld to %ld before it\n",
      size, type, bad, GUARD_FRONT - first, GUARD_FRONT - last);
    guard_log(xadMasterBase, text);
    return; /* the header may be wrong too: keep the memory */
  }
  if((bad = guard_check((UBYTE *) mem + size, GUARD_BACK, &first, &last)))
  {
    sprintf(text, "OVERWRITE after a block: size %ld type %ld, %ld bytes, %ld to %ld after it\n",
      size, type, bad, first, last);
    guard_log(xadMasterBase, text);
  }
  Forbid();
  --guard_live;
  Permit();
  FreeMem(p, size + GUARD_FRONT + GUARD_BACK);
}

void guard_close(struct xadMasterBaseP *xadMasterBase)
{
  char text[60];

  sprintf(text, "close: %ld blocks in use\n", guard_live);
  guard_log(xadMasterBase, text);
}

#endif
