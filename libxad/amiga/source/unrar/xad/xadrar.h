/* What the files of the RAR client share.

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

#ifndef XADRAR_H
#define XADRAR_H

struct xadArchiveInfo;
struct xadMasterBase;

struct RarCall
{
  int op;                       /* RAR_xxx */
  long result;                  /* XADERR_xxx */
  struct xadArchiveInfo *ai;
  struct xadMasterBase *xad;
};

enum { RAR_GETINFO, RAR_UNARCHIVE, RAR_FREE };

#ifdef __cplusplus
extern "C" {
#endif
void RarWork(struct RarCall *c);  /* rarclient.cpp, on the client's own stack */
void RarFreeAll(void);            /* runtime.c */
#ifdef __cplusplus
}
#endif

#endif
