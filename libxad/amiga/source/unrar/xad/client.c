/* RAR client: the part xadmaster.library sees.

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

/* First in the file, and this file first in the link: the library looks for
   the xadForeman structure at the start of the first segment. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <exec/semaphores.h>
#include <exec/execbase.h>
#include <libraries/xadmaster.h>
#include <proto/exec.h>
#include "xadrar.h"

extern const char version[];
extern const struct xadClient FirstClient;

const struct xadForeman ForeMan =
{ XADFOREMAN_SECURITY, XADFOREMAN_ID, XADFOREMAN_VERSION, 0,
(xadSTRPTR) version, (struct xadClient *) &FirstClient };

const char version[] = "$VER: RAR 2.0 (22.12.2026)";

#define STACK   0x10000 /* callers may have 4 KB only */

struct ExecBase *SysBase;
void __init_eh(void);
void __initcpp(void);
void __exitcpp(void);
void *__deregister_frame_info(const void *begin);
extern const void *const eh_begins[] __asm("__EH_FRAME_BEGINS__"); /* linker */

/* The C++ code has global data: one task at a time, and the global objects
   live as long as there is an archive open. */
static struct SignalSemaphore lock;
static char locked;
static long users;

/* swapcall(sss, call, SysBase): RarWork(call) on the stack of sss */
void swapcall(struct StackSwapStruct *sss, struct RarCall *c,
struct ExecBase *sys);
__asm__(
"       .text\n"
"       .even\n"
"_swapcall:\n"
"       movem.l a2/a3/a6,-(sp)\n"
"       movea.l 16(sp),a2\n"
"       movea.l 20(sp),a3\n"
"       movea.l 24(sp),a6\n"
"       movea.l a2,a0\n"
"       jsr     -732(a6)\n"     /* StackSwap() */
"       move.l  a3,-(sp)\n"
"       jsr     _RarWork\n"
"       addq.l  #4,sp\n"
"       movea.l a2,a0\n"
"       jsr     -732(a6)\n"
"       movem.l (sp)+,a2/a3/a6\n"
"       rts\n");

/* GCC 6.5 for the Amiga starts the tables for exceptions of an object file at
   any even address, but the size it writes in their CIE is only right at a
   multiple of 4: the pointer in there has padding before it. At the other
   addresses the unwinder reads nonsense, and calls abort(). This writes the
   right size, also for the objects of the compiler's own libraries. */
static void fix_eh(void)
{
  const void *const *p;

  for(p = eh_begins + 1; *p; ++p)
  {
    UBYTE *u = (UBYTE *) *p;
    ULONG len;

    for(; (len = *(ULONG *) u); u += 4 + len)
    {
      UBYTE *a = u + 9, *q, *e;
      int i, n;

      if(*(ULONG *) (u + 4) || a[0] != 'z' || a[1] != 'P')
        continue;                       /* no CIE, or one without a pointer */
      for(n = 2; a[n]; ++n)
        ;
      q = a + n + 1;
      for(i = 0; i < 3; ++i)            /* three numbers of any length */
        while(*q++ & 0x80)
          ;
      if(q[1] != 0x50)                  /* DW_EH_PE_aligned */
        continue;
      e = (UBYTE *) (((ULONG) (q + 2) + 3) & ~3) + 4 + n - 2;
      *q = e - (q + 1);
    }
  }
}

/* So that __init_eh() can add them again, and what the first exception
   allocated for them is freed. */
static void exit_eh(void)
{
  const void *const *p;

  for(p = eh_begins + 1; *p; ++p)
    __deregister_frame_info(*p);
}

static long call(int op, struct xadArchiveInfo *ai, struct xadMasterBase *xad)
{
  struct RarCall c;
  struct StackSwapStruct sss;
  char *stack;

  SysBase = *(struct ExecBase **) 4;
  c.op = op;
  c.ai = ai;
  c.xad = xad;
  c.result = XADERR_NOMEMORY;

  Forbid();
  if(!locked)
  {
    InitSemaphore(&lock);
    locked = 1;
  }
  Permit();

  /* Without this memory an archive cannot be freed: then its memory goes
     with that of the last user, in RarFreeAll(). */
  stack = AllocVec(STACK, MEMF_ANY);
  ObtainSemaphore(&lock);
  if(op == RAR_GETINFO && stack && !users++)
  {
    fix_eh();
    __init_eh();
    __initcpp();
  }
  if(stack)
  {
    sss.stk_Lower = stack;
    sss.stk_Upper = (ULONG) stack + STACK;
    sss.stk_Pointer = (APTR) (stack + STACK);
    swapcall(&sss, &c, SysBase);
  }
  if((op == RAR_FREE || (op == RAR_GETINFO && stack && !ai->xai_PrivateClient))
  && !--users)
  {
    __exitcpp();
    exit_eh();
    RarFreeAll();
  }
  ReleaseSemaphore(&lock);
  if(stack)
    FreeVec(stack);
  return c.result;
}

static xadBOOL RecogData(xadSize size __asm("d0"),
const xadUINT8 *d __asm("a0"), struct xadMasterBase *xad __asm("a6"))
{
  if(d[0] != 'R')
    return 0;
  if(d[1] == 'E' && d[2] == 0x7E && d[3] == 0x5E) /* RAR 1.4 */
    return 1;
  return size >= 7 && d[1] == 'a' && d[2] == 'r' && d[3] == '!'
  && d[4] == 0x1A && d[5] == 7 && d[6] < 5;
}

static xadERROR GetInfo(struct xadArchiveInfo *ai __asm("a0"),
struct xadMasterBase *xad __asm("a6"))
{
  return call(RAR_GETINFO, ai, xad);
}

static xadERROR UnArchive(struct xadArchiveInfo *ai __asm("a0"),
struct xadMasterBase *xad __asm("a6"))
{
  return call(RAR_UNARCHIVE, ai, xad);
}

static void Free(struct xadArchiveInfo *ai __asm("a0"),
struct xadMasterBase *xad __asm("a6"))
{
  if(ai->xai_PrivateClient)
    call(RAR_FREE, ai, xad);
  ai->xai_PrivateClient = 0;
}

const struct xadClient FirstClient = {
  0, XADCLIENT_VERSION, 12, 2, 0, 7,
  XADCF_FILEARCHIVER|XADCF_FREEFILEINFO|XADCF_FREEXADSTRINGS, 0,
  (xadSTRPTR) "RAR", (xadBOOL (*)()) RecogData, (xadERROR (*)()) GetInfo,
  (xadERROR (*)()) UnArchive, (void (*)()) Free
};
