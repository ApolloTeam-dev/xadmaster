#ifndef XADMASTER_ZIP_C
#define XADMASTER_ZIP_C

/*  $Id: Zip.c,v 1.3.4.3 2026/09/30 07:11:15 piru Exp $
    Zip file archiver client

    XAD library system for archive handling
    Copyright (C) 1998 and later by Dirk Stöcker <soft@dstoecker.de>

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

#include "xadClient.h"
#include "fastbits.h"

/* The library has the decoder of bzip2 from its own client, included before. */
#undef ERROR_DISK_FULL /* the SDK has its own, not used here */
#include "../lzma-sdk/7zTypes.h"
#include "../lzma-sdk/Aes.h"
#include "../lzma-sdk/CpuArch.h"
#include "../lzma-sdk/LzmaDec.h"
#define NODEDEC_STRUCT
#include "nodedec.h"
#include "zipaes.h"
#include "../../../portable/compose.h"

#ifndef XADMASTERVERSION
  #define XADMASTERVERSION 13
#endif

XADCLIENTVERSTR("Zip 1.16 (22.12.2026)")

#define ZIP_VERSION             1
#define ZIP_REVISION            16
#define WINZIP_VERSION          ZIP_VERSION
#define WINZIP_REVISION         ZIP_REVISION
#define GZIP_VERSION            ZIP_VERSION
#define GZIP_REVISION           ZIP_REVISION
#define ZIPEXE_VERSION          ZIP_VERSION
#define ZIPEXE_REVISION         ZIP_REVISION
#define GZIPSFX_VERSION         ZIP_VERSION
#define GZIPSFX_REVISION        ZIP_REVISION

#define ZIPMULTI        0x504B0708
#define ZIPSTRANGE      0x504B3030

#define ZIPEND          0x504B0506
#define ZIPLOCAL        0x504B0304
#define ZIPCENTRAL      0x504B0102
#define ZIP64END        0x504B0606
#define ZIP64LOCATOR    0x504B0607

#define ZIPM_STORED     0
#define ZIPM_SHRUNK     1
#define ZIPM_REDUCED1   2
#define ZIPM_REDUCED2   3
#define ZIPM_REDUCED3   4
#define ZIPM_REDUCED4   5
#define ZIPM_IMPLODED   6
#define ZIPM_TOKENIZED  7
#define ZIPM_DEFLATED   8
#define ZIPM_DEFLATE64  9
#define ZIPM_BZIP2      12
#define ZIPM_LZMA       14
#define ZIPM_AES        99      /* the real method is in the extra field */

#define ZIPM_COPY       50

struct ZipQDirect {
  xadUINT8 Length[4];   /* file length */
  xadUINT8 Access;      /* file access type */
  xadUINT8 Type;        /* file type */
  xadUINT8 DataLen[4];  /* data length */
  xadUINT8 Reserved[4];
  xadUINT8 NameSize[2]; /* size of filename */
  xadUINT8 Name[36];    /* filename */
  xadUINT8 UpdTime[4];  /* time of last update */
  xadUINT8 RefDate[4];  /* file version number */
  xadUINT8 BakTime[4];  /* time of last backup (archive date) */
};

#define ZIPPRIVFLAG_OWNCOMMENT  (1<<0)
#define ZIPPRIVFLAG_TOOBIG      (1<<1)  /* 4 GB or more */
#define ZIPPRIVFLAG_NOCRC       (1<<2)  /* AE-2 */

struct ZipPrivate {
  xadUINT8 CompressionMethod;
  xadUINT8 PrivFlags;
  xadUINT16 Flags;
  xadUINT32 CRC32;
  xadUINT32 Date;
  xadUINT32 Offset;
  xadUINT8 AESStrength; /* 1: 128, 2: 192, 3: 256 bits */
  xadUINT32 NameCRC;    /* of the name as it is in the archive */
};

struct ZipLocal {
  xadUINT8 ExtractVersion[2];
  xadUINT8 Flags[2];
  xadUINT8 CompressionMethod[2];
  xadUINT8 Date[4];
  xadUINT8 CRC32[4];
  xadUINT8 CompSize[4];
  xadUINT8 UnCompSize[4];
  xadUINT8 NameLength[2];
  xadUINT8 ExtraLength[2];
  /* followed by filename and extra field */
};

struct ZipNoSeekData { /* for no seek archives */
  xadUINT8 CRC32[4];
  xadUINT8 CompSize[4];
  xadUINT8 UnCompSize[4];
};

struct ZipCentral {
  xadUINT8 CreaterVersion;
  xadUINT8 System;
  xadUINT8 ExtractVersion[2];
  xadUINT8 Flags[2];
  xadUINT8 CompressionMethod[2];
  xadUINT8 Date[4];
  xadUINT8 CRC32[4];
  xadUINT8 CompSize[4];
  xadUINT8 UnCompSize[4];
  xadUINT8 NameLength[2];
  xadUINT8 ExtraLength[2];
  xadUINT8 CommentLength[2];
  xadUINT8 StartDisk[2];
  xadUINT8 IntFileAttrib[2];
  xadUINT8 ExtFileAttrib[4];
  xadUINT8 LocHeaderOffset[4];
  /* followed by filename, extra field and comment */
};

struct ZipExtra {
  xadUINT8 ID[2];
  xadUINT8 Size[2];
};

struct ZipEnd {
  xadUINT8 DiskNumber[2];
  xadUINT8 CentralDirStartDisk[2];
  xadUINT8 NumEntriesDisk[2];
  xadUINT8 NumEntries[2];
  xadUINT8 CentralSize[4];
  xadUINT8 CentralOffset[4];
  xadUINT8 CommentLength[2];
  /* followed by comment */
};

#define ZIPPI(a) ((struct ZipPrivate *) ((a)->xfi_PrivateInfo))

static const xadSTRPTR ziptypes[] = {
"stored", "shrunk", "reduced 1", "reduced 2", "reduced 3", "reduced 4",
"imploded", 0, "deflated", "deflate64", 0, 0, "bzip2", 0, "lzma"};

XADRECOGDATA(Zip)
{
  if(data[0] == 'P' && data[1] == 'K' && ((data[2] == 3 && data[3] == 4) ||
  (data[4] == 'P' && data[5] == 'K' && data[6] == 3 && data[7] == 4)))
    return 1;
  return 0;
}

/* A name in UTF-8, converted as in the 7z and RAR clients. s has a zero byte at
   the end. Returns 0 when it is plain ASCII or not UTF-8 at all: then the name
   is handled as one without the UTF-8 flag. With "guess" nothing in the archive
   says that it is UTF-8 (the Mac's own programs): then every character must be
   one of Latin-1 too, or the name stays as it is. */
static xadSTRPTR ZIPFromUTF8(xadUINT8 *s, xadUINT32 guess,
struct xadMasterBase *xadMasterBase)
{
  xadUINT8 *p, *t;
  xadUINT32 n, c, last = 0, high = 0;

  for(p = s; *p; ++p)
  {
    if(*p >= 0x80)
    {
      if(*p >= 0xC2 && *p < 0xE0)      { n = 1; c = *p & 0x1F; }
      else if(*p >= 0xE0 && *p < 0xF0) { n = 2; c = *p & 0x0F; }
      else if(*p >= 0xF0 && *p < 0xF5) { n = 3; c = *p & 0x07; }
      else
        return 0;
      for(high = 1; n; --n)
      {
        if((*(++p) & 0xC0) != 0x80)
          return 0;
        c = (c << 6) | (*p & 0x3F);
      }
      if(guess && (c < 0xA0 || c > 0xFF) && !(c = compose(last, c)))
        return 0;
      last = c;
    }
    else
      last = *p;
  }
  if(!high)
    return 0;
  for(p = t = s; *p;) /* xadConvertName() knows no characters above 0xFFFF */
  {
    if(*p >= 0xF0)
    {
      *t++ = '_';
      p += 4;
    }
    else
      *t++ = *p++;
  }
  *t = 0;
  return xadConvertName(XADM CHARSET_HOST, XAD_CHARACTERSET,
  CHARSET_UNICODE_UTF8, XAD_CSTRING, s, TAG_DONE);
}

static xadINT32 ParseZipExt(xadUINT32 len, struct xadFileInfo *fi,
struct xadArchiveInfo *ai, struct xadMasterBase *xadMasterBase)
{
  xadINT32 err = 0;
  xadUINT32 j;
  struct ZipExtra ze;

  while(len >= 9 && !err)
  {
    if(!(err = xadHookAccess(XADM XADAC_READ, 4, &ze, ai)))
    {
      len -= 4; j = EndGetI16(ze.Size);
      if((xadUINT32)j > len)
        break;
      else if(EndGetM16(ze.ID) == 0x5554 && j == 5)
      {
        xadUINT8 r[5];

        if(!(err = xadHookAccess(XADM XADAC_READ, 5, r, ai)))
        {
          len -= 5;
          if(r[0] == 1)
          {
            xadConvertDates(XADM XAD_DATEUNIX, (r[1])+(r[2]<<8)+(r[3]<<16)
            +(r[4]<<24), XAD_GETDATEXADDATE, &fi->xfi_Date, XAD_MAKELOCALDATE,
            XADTRUE, TAG_DONE);
          }
        }
      }
      else if(EndGetM16(ze.ID) == 0x0199 && j == 7) /* AES */
      {
        xadUINT8 r[7]; /* version, "AE", strength, method */

        if(!(err = xadHookAccess(XADM XADAC_READ, 7, r, ai)))
        {
          len -= 7;
          if(ZIPPI(fi)->CompressionMethod == ZIPM_AES && r[2] == 'A'
          && r[3] == 'E' && r[4] >= 1 && r[4] <= 3 && !r[6])
          {
            ZIPPI(fi)->CompressionMethod = r[5];
            ZIPPI(fi)->AESStrength = r[4];
            if(r[0] == 2)
              ZIPPI(fi)->PrivFlags |= ZIPPRIVFLAG_NOCRC;
          }
        }
      }
      else if(EndGetM16(ze.ID) == 0x0100 && j >= 16
      && fi->xfi_Size == 0xFFFFFFFF && fi->xfi_CrunchSize == 0xFFFFFFFF)
      { /* ZIP64: the sizes, 64 bits each. Only the local header has -1 here. */
        xadUINT8 r[16];

        if(!(err = xadHookAccess(XADM XADAC_READ, 16, r, ai)))
        {
          fi->xfi_Size = EndGetI32(r);
          fi->xfi_CrunchSize = EndGetI32(r+8);
          if(EndGetI32(r+4) || EndGetI32(r+12))
          {
            ZIPPI(fi)->PrivFlags |= ZIPPRIVFLAG_TOOBIG;
            fi->xfi_Size = 0xFFFFFFFF;
            if(EndGetI32(r+12))
              fi->xfi_CrunchSize = 0xFFFFFFFF;
          }
          if(j > 16)
            err = xadHookAccess(XADM XADAC_INPUTSEEK, j-16, 0, ai);
          len -= j;
        }
      }
      else if(EndGetM16(ze.ID) == 0x7570 && j > 5
      && !(fi->xfi_Flags & (XADFIF_XADSTRFILENAME|XADFIF_NOFILENAME)))
      { /* Info-ZIP: version 1, CRC of the normal name, the name in UTF-8 */
        xadUINT8 *u;

        if(!(u = (xadUINT8 *) xadAllocVec(XADM j+1, XADMEMF_CLEAR)))
          err = XADERR_NOMEMORY;
        else
        {
          if(!(err = xadHookAccess(XADM XADAC_READ, j, u, ai)))
          {
            xadSTRPTR name;

            len -= j;
            if(u[0] == 1 && EndGetI32(u+1) == ZIPPI(fi)->NameCRC
            && (name = ZIPFromUTF8(u+5, 0, xadMasterBase)))
            {
              j = strlen((const char *) name);
              if(j > 1 && name[j-1] == '/' && (fi->xfi_Flags & XADFIF_DIRECTORY))
                name[j-1] = 0;
              fi->xfi_FileName = name; /* the other one is part of fi */
              fi->xfi_Flags |= XADFIF_XADSTRFILENAME;
            }
          }
          xadFreeObjectA(XADM u, 0);
        }
      }
      else if(EndGetM16(ze.ID) == 0x4AFB && j >= 64+4)
      {
        xadUINT32 r, s = 0;
        xadUINT8 buf[4];
        if(!(err = xadHookAccess(XADM XADAC_READ, 4, &buf, ai)))
        {
          s = 4;
          r = EndGetM32(buf);
          if(r == 0x515A4844 || r == 0x51444F53)
          {
            struct ZipQDirect zd;

            if(r == 0x51444F53)
            {
              xadHookAccess(XADM XADAC_INPUTSEEK, 4, 0, ai);
              s += 4;
            }

            if(!(err = xadHookAccess(XADM XADAC_READ, sizeof(struct ZipQDirect),
            &zd, ai)))
            {
              s += sizeof(struct ZipQDirect);
              if(!fi->xfi_Comment && (fi->xfi_Comment =
              (xadSTRPTR) xadAllocVec(XADM 25, XADMEMF_PUBLIC)))
              {
                ZIPPI(fi)->PrivFlags |= ZIPPRIVFLAG_OWNCOMMENT;
                sprintf(fi->xfi_Comment, "QL_TASK:0406%08lx",
                (long)EndGetM32(zd.DataLen));
              }
            }
          }
        }
        if(s < j)
          err = xadHookAccess(XADM XADAC_INPUTSEEK, (xadUINT32) j-s, 0, ai);
        len -= j;
      }
      else
      {
        err = xadHookAccess(XADM XADAC_INPUTSEEK, (xadUINT32) j, 0, ai);
        len -= j;
      }
    }
  }

  if(len && !err)
    err = xadHookAccess(XADM XADAC_INPUTSEEK, len, 0, ai);

  return err;
}

#define ZIPBUFFSIZE 10240
static xadINT32 ZIPScanNext(xadSize *lastpos, struct xadArchiveInfo *ai,
struct xadMasterBase *xadMasterBase)
{
  xadINT32 err = 0, found = 0;
  xadSTRPTR buf;
  xadUINT32 i, bufsize, fsize, spos = 0;

  if((fsize = ai->xai_InSize-*lastpos) < 15)
    return 0;

  if((i = *lastpos - ai->xai_InPos))
  {
    if((err = xadHookAccess(XADM XADAC_INPUTSEEK, i, 0, ai)))
      return err;
  }

  if((bufsize = ZIPBUFFSIZE) > fsize)
    bufsize = fsize;

  if(!(buf = xadAllocVec(XADM bufsize, XADMEMF_PUBLIC)))
    return XADERR_NOMEMORY;

  while(!err && !found && fsize >= 15)
  {
    if(!(err = xadHookAccess(XADM XADAC_READ, bufsize-spos, buf+spos, ai)))
    {
      for(i = 0; i < bufsize - 10 && !found; ++i)
      {
        if(buf[i] == 'P' && buf[i+1] == 'K' && (
        (buf[i+2] == 3 && buf[i+3] == 4 && buf[i+4] >= 10 && buf[i+4] < 64
        && !buf[i+9]) ||
        (buf[i+2] == 1 && buf[i+3] == 2 && buf[i+4] >= 10 && buf[i+4] < 64)))
          found = 1;
      }
      if(!found)
      {
        xadCopyMem(XADM buf+i, buf, 10);
        spos = 10;
        fsize -= bufsize - 10;
        if(fsize < bufsize)
          bufsize = fsize;
      }
    }
  }

  xadFreeObjectA(XADM buf, 0);

  if(found)
  {
    err = xadHookAccess(XADM XADAC_INPUTSEEK, i-1-bufsize, 0, ai);
    *lastpos = ai->xai_InPos + 2;
  }
  else if(!err)
    *lastpos = ai->xai_InSize; /* nothing more to find */

  return err;
}

static xadINT32 ZIPScanSize(struct xadArchiveInfo *ai, struct xadFileInfo *fi,
struct xadMasterBase *xadMasterBase)
{
  xadINT32 err = 0, found = 0;
  xadSTRPTR buf;
  xadSize i=0,bufsize, fsize, spos = 0, size = 0;

  if((fsize = ai->xai_InSize-ai->xai_InPos) < 29)
    return 0;

  if((bufsize = ZIPBUFFSIZE) > fsize)
    bufsize = fsize;

  if(!(buf = xadAllocVec(XADM bufsize, XADMEMF_PUBLIC)))
    return XADERR_NOMEMORY;

  while(!err && !found && fsize >= 29)
  {
    if(!(err = xadHookAccess(XADM XADAC_READ, bufsize-spos, buf+spos, ai)))
    {
      for(i = 0; i < bufsize - 28 && !found; ++i)
      {
        if(buf[i] == 'P' && buf[i+1] == 'K' && buf[i+2] == 7 && buf[i+3] == 8
        && (xadSize)EndGetI32(buf+i+8) == size)
          found = 2;
        else if((ZIPPI(fi)->CompressionMethod != 0) && ((xadSize)EndGetI32(buf+i+4) == size)  /* cyfm 2018/11/15: relax check only for compressed data */
        && buf[i+12] == 'P' && buf[i+13] == 'K' && (buf[i+14] == 1 && buf[i+15] == 2 || buf[i+14] == 3 && buf[i+15] == 4))   /* HC 05/Dec/2026: added PK test to avoid false positive on small files */
          found = 1;
        ++size;
      }
      if(!found)
      {
        xadCopyMem(XADM buf+i, buf, 28);
        spos = 28;
        fsize -= bufsize - 28;
        if(fsize < bufsize)
          bufsize = fsize;
      }
    }
  }

  if(found)
  {
    --i;
    if(found == 2)
      i += 4;
    fi->xfi_Size = EndGetI32(buf+i+8);
    fi->xfi_CrunchSize = EndGetI32(buf+i+4);
    ZIPPI(fi)->CRC32 = EndGetI32(buf+i);
    i += 12;
    /* ZIP64: sizes of 64 bits, and only then another header follows here */
    if(found == 2 && !EndGetI32(buf+i-4) && (fi->xfi_CrunchSize
    || (!EndGetI32(buf+i) && !EndGetI32(buf+i+4))) && buf[i+8] == 'P' && buf[i+9] == 'K')
    {
      fi->xfi_Size = EndGetI32(buf+i);
      if(EndGetI32(buf+i+4))
      {
        ZIPPI(fi)->PrivFlags |= ZIPPRIVFLAG_TOOBIG;
        fi->xfi_Size = 0xFFFFFFFF;
      }
      i += 8;
    }
    err = xadHookAccess(XADM XADAC_INPUTSEEK, i-bufsize, 0, ai);
  }

  xadFreeObjectA(XADM buf, 0);

  return err;
}

/* FIXME: Should use charset conversion */
/* remap the 0x80 to 0x9F chars of PC8. This should fix some name problems */
static const xadUINT8 remapPC8[32-5] = {
  199,252,233,226,228,224,229,231,234,235,232,239,238,236,196,197,
  201,230,198,244,246,242,251,249,255,214,220
};

XADGETINFO(Zip)
{
  struct xadFileInfo *fi = 0, *fi2, *ficentral = 0;
  struct ZipLocal zl;
  struct ZipCentral zc;
  struct ZipEnd ze;
  xadINT32 err = 0, stop = 0;
  xadUINT32 lastpos, o;
  xadUINT8 id[4];

  lastpos = ai->xai_InPos;
  while(ai->xai_InPos + 3 < ai->xai_InSize && !stop)
  {
    if(!(err = xadHookAccess(XADM XADAC_READ, 4, id, ai)))
    {
      switch(EndGetM32(id))
      {
      case ZIPLOCAL: lastpos = ai->xai_InPos;
        if(!(err = xadHookAccess(XADM XADAC_READ, sizeof(struct ZipLocal), &zl, ai)))
        {
          xadUINT32 i;
          i = EndGetI16(zl.NameLength);

          if(EndGetI16(zl.CompressionMethod) > 20
          && EndGetI16(zl.CompressionMethod) != ZIPM_AES)
            err = XADERR_ILLEGALDATA;
          else if(!(fi2 = (struct xadFileInfo *) xadAllocObject(XADM XADOBJ_FILEINFO, i ? XAD_OBJNAMESIZE : TAG_IGNORE, i+1,
          XAD_OBJPRIVINFOSIZE, sizeof(struct ZipPrivate), TAG_DONE)))
            return XADERR_NOMEMORY;
          else
          {
            if(i && (err = xadHookAccess(XADM XADAC_READ, i, fi2->xfi_FileName, ai)))
              xadFreeObjectA(XADM fi2, 0);
            else
            {
              xadSTRPTR name = 0;

              if(i)
              {
                ZIPPI(fi2)->NameCRC = ~xadCalcCRC32(XADM XADCRC32_ID1, ~0, i,
                (const xadUINT8 *) fi2->xfi_FileName);
                name = ZIPFromUTF8((xadUINT8 *) fi2->xfi_FileName,
                !(EndGetI16(zl.Flags) & (1<<11)), xadMasterBase);
              }
              if(name)
              {
                fi2->xfi_FileName = name; /* the other one is part of fi2 */
                fi2->xfi_Flags |= XADFIF_XADSTRFILENAME;
                i = strlen((const char *) name);
              }
              else for(o = 0; o < i; ++o)
              {
                if((xadUINT8)fi2->xfi_FileName[o] >= 0x80 && (xadUINT8)fi2->xfi_FileName[o] < 0x9B)
                  fi2->xfi_FileName[o] = remapPC8[fi2->xfi_FileName[o]-0x80];
                if((fi2->xfi_FileName[o]&0x7F) < 0x20)
                {
                  fi2->xfi_FileName[o] = 0;
                  i = o;
                }
              }

              if(!i)
              {
                fi2->xfi_FileName = xadGetDefaultName(XADM XAD_ARCHIVEINFO, ai,
                XAD_EXTENSION, ".zip", TAG_DONE);
                fi2->xfi_Flags |= XADFIF_NOFILENAME|XADFIF_XADSTRFILENAME;
              }
              else if(fi2->xfi_FileName[--i] == '/' && !fi2->xfi_Size)
              {
                fi2->xfi_FileName[i] = 0;
                fi2->xfi_Flags |= XADFIF_DIRECTORY;
              }
              else if(fi && !fi->xfi_Size && !(fi->xfi_Flags & XADFIF_DIRECTORY))
              {
                for(i = 0; fi2->xfi_FileName[i] && fi->xfi_FileName[i] == fi2->xfi_FileName[i]; ++i)
                  ;
                if(!fi->xfi_FileName[i] && fi2->xfi_FileName[i] == '/')
                  fi->xfi_Flags |= XADFIF_DIRECTORY;
              }

              xadConvertDates(XADM XAD_DATEMSDOS, EndGetI32(zl.Date), XAD_GETDATEXADDATE,
              &fi2->xfi_Date, TAG_DONE);

              /* the extra field can change these three */
              ZIPPI(fi2)->CompressionMethod = EndGetI16(zl.CompressionMethod);
              fi2->xfi_Size = EndGetI32(zl.UnCompSize);
              fi2->xfi_CrunchSize = EndGetI32(zl.CompSize);
              if((i = EndGetI16(zl.ExtraLength)))
                err = ParseZipExt(i, fi2, ai, xadMasterBase);

              ZIPPI(fi2)->Offset = lastpos-4;
#ifdef DEBUG
  if(ZIPPI(fi2)->CompressionMethod == 2 || ZIPPI(fi2)->CompressionMethod == 3
  || ZIPPI(fi2)->CompressionMethod == 4 || ZIPPI(fi2)->CompressionMethod == 7)
    DebugFileSearched(ai, "Untested compression method %d",
    ZIPPI(fi2)->CompressionMethod);
#endif

              fi2->xfi_EntryInfo = ZIPPI(fi2)->CompressionMethod < sizeof(ziptypes)/sizeof(ziptypes[0]) ?
              ziptypes[ZIPPI(fi2)->CompressionMethod] : 0;
              ZIPPI(fi2)->Flags = EndGetI16(zl.Flags);
              if(ZIPPI(fi2)->Flags & (1<<0))
              {
                fi2->xfi_Flags |= XADFIF_CRYPTED;
                ai->xai_Flags |= XADAIF_CRYPTED;
              }
              fi2->xfi_DataPos = ai->xai_InPos;
              fi2->xfi_Flags |= XADFIF_SEEKDATAPOS|XADFIF_ENTRYMAYCHANGE|XADFIF_EXTRACTONBUILD;

              if(ZIPPI(fi2)->Flags & (1<<3))
              {
                fi2->xfi_Size = fi2->xfi_CrunchSize = 0;
                err = ZIPScanSize(ai, fi2, xadMasterBase);
              }
              else
              {
                ZIPPI(fi2)->Date = EndGetI32(zl.Date);
                ZIPPI(fi2)->CRC32 = EndGetI32(zl.CRC32);
              }

              if(err)
              {
                if(fi2->xfi_Flags & XADFIF_XADSTRFILENAME)
                  xadFreeObjectA(XADM fi2->xfi_FileName, 0);
                xadFreeObjectA(XADM fi2, 0);
              }
              else
              {
                err = xadAddFileEntry(XADM fi2, ai, XAD_SETINPOS, ai->xai_InPos, TAG_DONE);
                fi = fi2;
              }

              if(err)
                stop = 1;
              else if(!(ZIPPI(fi2)->Flags & (1<<3)))
              {
                if(fi2->xfi_CrunchSize > ai->xai_InSize-ai->xai_InPos)
                {
                  ai->xai_Flags |= XADAIF_FILECORRUPT; /* cannot seek, scan for next! */
                }
                else if((err = xadHookAccess(XADM XADAC_INPUTSEEK, fi2->xfi_CrunchSize, 0, ai)))
                  stop = 1;
              }
            }
          }
        }
        else
          stop = 1;
        break;
      case ZIPCENTRAL: lastpos = ai->xai_InPos;
        if(!(err = xadHookAccess(XADM XADAC_READ, sizeof(struct ZipCentral), &zc, ai)))
        {
          xadUINT32 i;

          if(zc.NameLength)
            err = xadHookAccess(XADM XADAC_INPUTSEEK, (xadUINT32) EndGetI16(zc.NameLength), 0, ai);
          o = EndGetI32(zc.LocHeaderOffset);
          if((i = EndGetI16(zc.StartDisk)) && ai->xai_MultiVolume)
          {
            xadUINT32 j;

            for(j = 1; j < i && ai->xai_MultiVolume[j]; ++j) /* security loop for field access */
              ;
            j = ai->xai_MultiVolume[j] + o;
            /* This either results in o (when not enough entries) or in correct pos */

            for(fi2 = ai->xai_FileInfo; fi2 && ZIPPI(fi2)->Offset != o &&
            ZIPPI(fi2)->Offset != j; fi2 = fi2->xfi_Next)
              ;
          }
          else
          {
            /* mostly in the same order: look from the last one found first */
            for(fi2 = ficentral; fi2 && ZIPPI(fi2)->Offset != o; fi2 = fi2->xfi_Next)
              ;
            if(!fi2)
              for(fi2 = ai->xai_FileInfo; fi2 && ZIPPI(fi2)->Offset != o; fi2 = fi2->xfi_Next)
                ;
            if(fi2)
              ficentral = fi2;
          }

          if(fi2 && !err)
          {
            if(EndGetI32(zc.Date))
              ZIPPI(fi2)->Date = EndGetI32(zc.Date);
            if(EndGetI32(zc.CRC32) && !ZIPPI(fi2)->CRC32)
              ZIPPI(fi2)->CRC32 = EndGetI32(zc.CRC32);
            if(zc.System == 1)
              fi2->xfi_Protection = ((EndGetI32(zc.ExtFileAttrib)>>16)^15)&0xFF;
            else if(!zc.System)
            {
              xadConvertProtection(XADM XAD_PROTMSDOS, EndGetI32(zc.ExtFileAttrib), XAD_GETPROTAMIGA,
              &fi2->xfi_Protection, TAG_DONE);
              if(EndGetI32(zc.ExtFileAttrib) & (1<<4))
                fi2->xfi_Flags |= XADFIF_DIRECTORY;
            }
            else if(zc.System == 2)
              xadConvertProtection(XADM XAD_PROTUNIX, EndGetI32(zc.ExtFileAttrib), XAD_GETPROTAMIGA,
              &fi2->xfi_Protection, TAG_DONE);

            if((i = EndGetI16(zc.ExtraLength)))
              err = ParseZipExt(i, fi2, ai, xadMasterBase);
            if(!err && (i = EndGetI16(zc.CommentLength)))
            {
              if(!fi2->xfi_Comment && (fi2->xfi_Comment = (xadSTRPTR)
              xadAllocVec(XADM i+1, XADMEMF_CLEAR|XADMEMF_PUBLIC)))
              {
                err = xadHookAccess(XADM XADAC_READ, i, fi2->xfi_Comment, ai);
                ZIPPI(fi2)->PrivFlags |= ZIPPRIVFLAG_OWNCOMMENT;
              }
              else
                err = xadHookAccess(XADM XADAC_INPUTSEEK, i, 0, ai);
            }
          }
          else if(!err)
          {
            if(EndGetI16(zc.ExtraLength))
              if((err = xadHookAccess(XADM XADAC_INPUTSEEK, (xadUINT32) EndGetI16(zc.ExtraLength), 0, ai)))
                stop = 1;
            if(EndGetI16(zc.CommentLength) && !err)
              if((err = xadHookAccess(XADM XADAC_INPUTSEEK, (xadUINT32) EndGetI16(zc.CommentLength), 0, ai)))
                stop = 1;
          }
        }
        else
          stop = 1;
        break;
      case ZIPEND:
        if(!(err = xadHookAccess(XADM XADAC_READ, sizeof(struct ZipEnd), &ze, ai)))
        {
          xadINT32 i;

          if((i = EndGetI16(ze.CommentLength)))
          {
            if(!(fi2 = (struct xadFileInfo *) xadAllocObject(XADM XADOBJ_FILEINFO,
            XAD_OBJPRIVINFOSIZE, sizeof(struct ZipPrivate), TAG_DONE)))
              return XADERR_NOMEMORY;
            else
            {
              xadConvertDates(XADM XAD_DATECURRENTTIME, XADTRUE, XAD_GETDATEXADDATE, &fi2->xfi_Date, TAG_DONE);

              fi2->xfi_FileName = "ZipInfo.TXT";
              fi2->xfi_Size = fi2->xfi_CrunchSize = i;

              ZIPPI(fi2)->CompressionMethod = ZIPM_COPY;
              fi2->xfi_DataPos = ai->xai_InPos;
              fi2->xfi_Flags = XADFIF_NODATE|XADFIF_SEEKDATAPOS|XADFIF_INFOTEXT|XADFIF_NOFILENAME|XADFIF_EXTRACTONBUILD;

              if((err = xadAddFileEntry(XADM fi2, ai, XAD_SETINPOS, ai->xai_InPos+i, TAG_DONE)))
                stop = 1;
              fi = fi2;
            }
          }
        }
        else
          stop = 1;
        lastpos = ai->xai_InPos;
        break;
      case ZIP64LOCATOR:
        if((err = xadHookAccess(XADM XADAC_INPUTSEEK, 16, 0, ai)))
          stop = 1;
        lastpos = ai->xai_InPos;
        break;
      case ZIP64END:
        {
          xadUINT8 len[8];

          if(!(err = xadHookAccess(XADM XADAC_READ, 8, len, ai)))
          {
            if(EndGetI32(len+4) || EndGetI32(len) > ai->xai_InSize - ai->xai_InPos)
              err = XADERR_ILLEGALDATA;
            else if((err = xadHookAccess(XADM XADAC_INPUTSEEK, EndGetI32(len), 0, ai)))
              stop = 1;
          }
          else
            stop = 1;
        }
        if(!err)
          lastpos = ai->xai_InPos;
        break;
      case ZIPMULTI: case ZIPSTRANGE: /* ignore these, use break of ZIPEND */
        lastpos = ai->xai_InPos;
        break;
      default: err = XADERR_DATAFORMAT; break;
      }
    }
    else
      stop = 1;

    if(err)
    {
      ai->xai_Flags |= XADAIF_FILECORRUPT;
      ai->xai_LastError = err;
      if(!stop)
      {
        if((err = ZIPScanNext(&lastpos, ai, xadMasterBase)))
          stop = 1;
      }
    }
  }

  return (ai->xai_FileInfo ? 0 : err);
}

/**************************************************************************************************/

#define ZIPWSIZE        0x8000  /* window size--must be a power of two, and at least 32K for zip's deflate method */
#define ZIPLBITS        9       /* bits in base literal/length lookup table */
#define ZIPDBITS        6       /* bits in base distance lookup table */
#define ZIPBMAX         16      /* maximum bit length of any code (16 for explode) */
#define ZIPN_MAX        288     /* maximum number of codes in any set */

struct Ziphuft {          /* 8 bytes; inflate reads the first 4 at once */
  xadUINT16 n;            /* literal, length base, or distance base */
  xadUINT8 e;             /* number of extra bits or operation */
  xadUINT8 b;             /* number of bits in this code or subcode */
  struct Ziphuft *t;      /* pointer to next level of table */
};

#define ZIPPOOLSIZE     1920    /* entries: enough for the tables of a good deflate block */

struct ZipData {
  struct xadMasterBase *xadMasterBase;
  struct xadArchiveInfo *ai;
  xadUINT32 insize;
  xadUINT32 csize;     /* this stays unmodified! */
  xadUINT32 ucsize;
  xadUINT32 errcode;
  xadUINT32 eofcnt;    /* bytes asked for after the end */
  xadUINT32 CRC;
  xadUINT32 Flags;
  xadUINT32 Crypt;     /* 0: none, 1: PKZIP, 2: AES */
  xadUINT32 Keys[3];
  xadSTRPTR Password;
  struct ZipAES *AES;
  xadUINT8 *inpos;
  xadUINT8 *inend;

  /* inflate */
  xadUINT32  bb;               /* bit buffer */
  xadUINT32  bk;               /* bits in bit buffer */
  xadUINT32  wp;               /* current position in slide */
  xadUINT32  ll[288+32];       /* literal/length and distance code lengths */
  xadUINT32  c[ZIPBMAX+1];     /* bit length count table */
  xadINT32   lx[ZIPBMAX+1];    /* memory for l[-1..ZIPBMAX-1] */
  struct Ziphuft *u[ZIPBMAX];  /* table stack */
  xadUINT32  v[ZIPN_MAX];      /* values in order of bit length */
  xadUINT32  x[ZIPBMAX+1];     /* bit offsets, then code stack */
  xadUINT32  poolused;         /* entries */
  xadUINT32  pooltables;       /* tables in use */

  xadUINT8   Slide[ZIPWSIZE];  /* explode(), inflate(), unreduce() */
  xadUINT8   Stack[8192];      /* reduce uses only 256 byte of this! */

  /* the rest is not cleared */
  struct Ziphuft Pool[ZIPPOOLSIZE]; /* tables, without a memory allocation for each */
  xadUINT8   inbuf[ZIPWSIZE];
  xadUINT32  crctab[256];           /* for Crypt 1 */
};

/* Decrypts input in place, returns how much of it is data. */
static xadUINT32 Zipdecrypt(struct ZipData *zd, xadUINT8 *p, xadUINT32 size)
{
  if(zd->Crypt == 1)
  {
    const xadUINT32 *tab = zd->crctab;
    xadUINT32 k0 = zd->Keys[0], k1 = zd->Keys[1], k2 = zd->Keys[2], i, c;

    for(i = 0; i < size; ++i)
    {
      c = (k2 | 2) & 0xFFFF;
      c = *p ^ (xadUINT8) ((c * (c ^ 1)) >> 8);
      *p++ = c;
      k0 = tab[(k0 ^ c) & 0xFF] ^ (k0 >> 8);
      k1 = (k1 + (k0 & 0xFF)) * 134775813 + 1;
      k2 = tab[(k2 ^ (k1 >> 24)) & 0xFF] ^ (k2 >> 8);
    }
    zd->Keys[0] = k0;
    zd->Keys[1] = k1;
    zd->Keys[2] = k2;
  }
  else if(zd->Crypt == 2)
    size = zipaes_block(zd->AES, p, size);
  return size;
}

/* Reads the next input: 1 when there is some. */
static xadINT32 Zipfill(struct ZipData *zd)
{
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;

  while(zd->insize && !zd->errcode)
  {
    xadUINT32 s = zd->insize < ZIPWSIZE ? zd->insize : ZIPWSIZE;

    if(!(zd->errcode = xadHookAccess(XADM XADAC_READ, s, zd->inbuf, zd->ai)))
    {
      zd->insize -= s;
      s = Zipdecrypt(zd, zd->inbuf, s);
      zd->inpos = zd->inbuf;
      zd->inend = zd->inbuf+s;
      if(s)
        return 1;
    }
  }
  return 0;
}

/* The rare cases (buffer empty, error) stay out of line. With them inside,
   every input byte paid for saving and restoring eight registers. */
#if defined(__GNUC__)
static xadINT32 Zipgetbyteslow(struct ZipData *zd) __attribute__((noinline));
#endif
static xadINT32 Zipgetbyteslow(struct ZipData *zd)
{
  if(zd->errcode || (zd->inpos == zd->inend && !Zipfill(zd)))
    return -1;
  return *(zd->inpos++);
}

INLINE xadINT32 Zipgetbyte(struct ZipData *zd)
{
  if(zd->inpos != zd->inend && !zd->errcode)
    return *(zd->inpos++);
  return Zipgetbyteslow(zd);
}

static void Zipflush(struct ZipData *zd, xadUINT32 size)
{
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;
  if(!zd->errcode)
  {
    zd->errcode = xadHookTagAccess(XADM XADAC_WRITE, size, zd->Slide, zd->ai, XAD_GETCRC32, &zd->CRC, TAG_DONE);
  }
}

/**************************************************************************************************/

/* Tables for deflate from PKZIP's appnote.txt. */
static const xadUINT8 Zipborder[] = /* Order of the bit length code lengths */
{ 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
static const xadUINT16 Zipcplens[] = /* Copy lengths for literal codes 257..285 */
{ 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51,
 59, 67, 83, 99, 115, 131, 163, 195, 227, 258, 0, 0};
static const xadUINT16 Zipcplext[] = /* Extra bits for literal codes 257..285 */
{ 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
  4, 5, 5, 5, 5, 0, 99, 99}; /* 99==invalid */
static const xadUINT16 Zipcpdist[] = /* Copy offsets for distance codes 0..29 */
{ 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577, 0, 0};
static const xadUINT16 Zipcpdext[] = /* Extra bits for distance codes */
{ 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10,
10, 11, 11, 12, 12, 13, 13, 99, 99}; /* 99==invalid */

/* And'ing with Zipmask[n] masks the lower n bits */

#if !defined(XADMASTERFILE) || defined(XAD_APOLLO) /* DMS is a separate file */
static const xadUINT16 Zipmask[17] = {
 0x0000, 0x0001, 0x0003, 0x0007, 0x000f, 0x001f, 0x003f, 0x007f, 0x00ff,
 0x01ff, 0x03ff, 0x07ff, 0x0fff, 0x1fff, 0x3fff, 0x7fff, 0xffff
};
#else /* save space, as this is double used, except it is xadUINT32 now */
static const xadUINT32 DMS_mask_bits[25];
#define Zipmask DMS_mask_bits
#endif

/* Looking ahead takes a few bytes more than there are; many more is an error. */
#define ZIPNEEDBITS(n) {while(k<(n)){xadINT32 c=Zipgetbyte(zd);if(c==-1){\
    if(++zd->eofcnt>8&&!zd->errcode)zd->errcode=XADERR_INPUT;c=0;}\
    b|=((xadUINT32)c)<<k;k+=8;}}
#define ZIPDUMPBITS(n) {b>>=(n);k-=(n);}
/* The first four bytes of a table entry (n, e, b) as one value, and dropping
   its b bits. On the 68k a shift uses only the lowest six bits of the count,
   and k stays below 32: neither needs b on its own. */
#if defined(__mc68080__) || defined(XAD_APOLLO)
#define ZIPENTRY(t) (*(const xadUINT32 *) (t))
#define ZIPDUMPENTRY(b,k,x) __asm__("lsr.l %2,%0\n\tsub.b %2,%1" : "+d" (b), "+d" (k) : "d" (x) : "cc");
#else
#define ZIPENTRY(t) (((xadUINT32) (t)->n << 16) | ((t)->e << 8) | (t)->b)
#define ZIPDUMPENTRY(b,k,x) {(b)>>=(x)&0xFF;(k)-=(x)&0xFF;}
#endif

/* Fills the buffer up to at least 24 bits from p. The bits above k are the
   next ones already; reading them again does not change them. */
#define ZIPREFILL {b|=xadGet32I(p)<<k;p+=(31-k)>>3;k|=24;}

static xadINT32 Ziphuft_free(struct ZipData *zd, struct Ziphuft *t)
{
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;
  register struct Ziphuft *p, *q;

  /* Go through linked list, freeing from the allocated (t[-1]) address. */
  p = t;
  while (p != (struct Ziphuft *)NULL)
  {
    q = (--p)->t;
    if(p >= zd->Pool && p < zd->Pool + ZIPPOOLSIZE)
    {
      if(!--zd->pooltables)
        zd->poolused = 0;
    }
    else
      xadFreeObjectA(XADM p, 0);
    p = q;
  }
  return 0;
}

static xadINT32 Ziphuft_build(struct ZipData *zd, xadUINT32 *b,
xadUINT32 n, xadUINT32 s, xadUINT16 *d, xadUINT16 *e,
struct Ziphuft **t, xadINT32 *m)
{
  xadUINT32 a;                 /* counter for codes of length k */
  xadUINT32 el;                /* length of EOB code (value 256) */
  xadUINT32 f;                 /* i repeats in table every f entries */
  xadINT32 g;                  /* maximum code length */
  xadINT32 h;                  /* table level */
  register xadUINT32 i;        /* counter, current code */
  register xadUINT32 j;        /* counter */
  register xadINT32 k;         /* number of bits in current code */
  xadINT32 *l;                 /* stack of bits per table */
  register xadUINT32 *p;       /* pointer into zd->c[], zd->b[], or zd->v[] */
  register struct Ziphuft *q;  /* points to current table */
  struct Ziphuft r;            /* table entry for structure assignment */
  register xadINT32 w;         /* bits before this table == (l * h) */
  xadUINT32 *xp;               /* pointer into x */
  xadINT32 y;                  /* number of dummy codes added */
  xadUINT32 z;                 /* number of entries in current table */
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;

  l = zd->lx+1;

  /* Generate counts for each bit length */
  el = n > 256 ? b[256] : ZIPBMAX; /* set length of EOB code, if any */

  memset(zd->c, 0, sizeof(zd->c));
  p = b;  i = n;
  do
  {
    zd->c[*p]++; p++;               /* assume all entries <= ZIPBMAX */
  } while (--i);
  if (zd->c[0] == n)                /* null input--all zero length codes */
  {
    *t = (struct Ziphuft *)NULL;
    *m = 0;
    return 0;
  }

  /* Find minimum and maximum length, bound *m by those */
  for (j = 1; j <= ZIPBMAX; j++)
    if (zd->c[j])
      break;
  k = j;                        /* minimum code length */
  if ((xadUINT32)*m < j)
    *m = j;
  for (i = ZIPBMAX; i; i--)
    if (zd->c[i])
      break;
  g = i;                        /* maximum code length */
  if ((xadUINT32)*m > i)
    *m = i;

  /* Adjust last length count to fill out codes, if needed */
  for (y = 1 << j; j < i; j++, y <<= 1)
    if ((y -= zd->c[j]) < 0)
      return 2;                 /* bad input: more codes than bits */
  if ((y -= zd->c[i]) < 0)
    return 2;
  zd->c[i] += y;

  /* Generate starting offsets LONGo the value table for each length */
  zd->x[1] = j = 0;
  p = zd->c + 1;  xp = zd->x + 2;
  while (--i)
  {                 /* note that i == g from above */
    *xp++ = (j += *p++);
  }

  /* Make a table of values in order of bit lengths */
  p = b;  i = 0;
  do{
    if ((j = *p++) != 0)
      zd->v[zd->x[j]++] = i;
  } while (++i < n);
  n = zd->x[g];                 /* the number of values in it */

  /* Generate the Huffman codes and for each, make the table entries */
  zd->x[0] = i = 0;             /* first Huffman code is zero */
  p = zd->v;                    /* grab values in bit order */
  h = -1;                       /* no tables yet--level -1 */
  w = l[-1] = 0;                /* no bits decoded yet */
  zd->u[0] = (struct Ziphuft *)NULL;   /* just to keep compilers happy */
  q = (struct Ziphuft *)NULL;      /* ditto */
  z = 0;                        /* ditto */

  /* go through the bit lengths (k already is bits in shortest code) */
  for (; k <= g; k++)
  {
    a = zd->c[k];
    while (a--)
    {
      /* here i is the Huffman code of length k bits for value *p */
      /* make tables up to required level */
      while (k > w + l[h])
      {
        w += l[h++];            /* add bits already decoded */

        /* compute minimum size table less than or equal to *m bits */
        z = (z = g - w) > (xadUINT32)*m ? (xadUINT32)*m : z;        /* upper limit */
        if ((f = 1 << (j = k - w)) > a + 1)     /* try a k-w bit table */
        {                       /* too few codes for k-w bit table */
          f -= a + 1;           /* deduct codes from patterns left */
          xp = zd->c + k;
          while (++j < z)       /* try smaller tables up to z bits */
          {
            if ((f <<= 1) <= *++xp)
              break;            /* enough codes to use up j bits */
            f -= *xp;           /* else deduct codes from patterns */
          }
        }
        if ((xadUINT32)w + j > el && (xadUINT32)w < el)
          j = el - w;           /* make EOB code end at table */
        z = 1 << j;             /* table entries for j-bit table */
        l[h] = j;               /* set table size in stack */

        /* allocate and link in new table */
        if (z + 1 <= ZIPPOOLSIZE - zd->poolused)
        {
          q = zd->Pool + zd->poolused;
          zd->poolused += z + 1;
          ++zd->pooltables;
        }
        else if (!(q = (struct Ziphuft *) xadAllocVec(XADM (z + 1)
        *sizeof(struct Ziphuft), XADMEMF_PUBLIC)))
        {
          if(h)
            Ziphuft_free(zd, zd->u[0]);
          zd->errcode = XADERR_NOMEMORY;
          return 3;             /* not enough memory */
        }
        *t = q + 1;             /* link to list for Ziphuft_free() */
        *(t = &(q->t)) = (struct Ziphuft *)NULL;
        zd->u[h] = ++q;             /* table starts after link */

        /* connect to last table, if there is one */
        if (h)
        {
          zd->x[h] = i;             /* save pattern for backing up */
          r.b = (xadUINT8)l[h-1];    /* bits to dump before this table */
          r.e = (xadUINT8)(16 + j);  /* bits in this table */
          r.t = q;            /* pointer to this table */
          j = (i & ((1 << w) - 1)) >> (w - l[h-1]);
          zd->u[h-1][j] = r;        /* connect to last table */
        }
      }

      /* set up table entry in r */
      r.b = (xadUINT8)(k - w);
      if (p >= zd->v + n)
        r.e = 99;               /* out of values--invalid code */
      else if (*p < s)
      {
        r.e = (xadUINT8)(*p < 256 ? 16 : 15);    /* 256 is end-of-block code */
        r.n = *p++;           /* simple code is just the value */
      }
      else
      {
        r.e = (xadUINT8)e[*p - s];   /* non-simple--look up in lists */
        r.n = d[*p++ - s];
      }

      /* fill code-like entries with r */
      f = 1 << (k - w);
      for (j = i >> w; j < z; j += f)
        q[j] = r;

      /* backwards increment the k-bit code i */
      for (j = 1 << (k - 1); i & j; j >>= 1)
        i ^= j;
      i ^= j;

      /* backup over finished tables */
      while ((i & ((1 << w) - 1)) != zd->x[h])
        w -= l[--h];            /* don't need to update q */
    }
  }

  /* return actual size of base table */
  *m = l[0];

  /* Return true (1) if we were given an incomplete table */
  return y != 0 && g != 1;
}

/* Decodes as long as 32 bits can be read at once and a whole match fits in the
   window. The rest, encrypted files and all errors are for the normal loop.
   Returns 0: go on there, 1: bad data, 2: end of block. */
XADINNERLOOP xadINT32 Zipinflate_fast(struct ZipData *zd, struct Ziphuft *tl,
struct Ziphuft *td, xadUINT32 ml, xadUINT32 md)
{
  xadUINT32 b = zd->bb, k = zd->bk, e, n, d, x;
  const xadUINT8 *p = zd->inpos, *pend = zd->inend - 16;
  xadUINT8 *q = zd->Slide + zd->wp, *qend = zd->Slide + ZIPWSIZE - 32 - 258;
  const xadUINT8 *s;
  struct Ziphuft *t;
  xadINT32 r = 0;

  for(;;)
  {
    if(k < 15)
    {
      if(p > pend || q > qend)
        break;
      ZIPREFILL
    }
    t = tl + (b & ml);
    x = ZIPENTRY(t);
    ZIPDUMPENTRY(b, k, x)
    e = (xadUINT8) (x >> 8);
    while(e > 16) /* the tables can be up to three deep */
    {
      if(e == 99)
        return 1;
      t = t->t + (b & Zipmask[e-16]);
      x = ZIPENTRY(t);
      ZIPDUMPENTRY(b, k, x)
      e = (xadUINT8) (x >> 8);
    }
    if(e == 16)
    {
      *q++ = x >> 16;
      continue;
    }
    if(e == 15)
    {
      r = 2;
      break;
    }

    /* The match needs up to 33 more bits. There is room for them: p and q
       were checked at the last refill, and are checked again below. */
    if(k < 5)
      ZIPREFILL
    n = (x >> 16) + (b & Zipmask[e]);
    ZIPDUMPBITS(e)
    if(k < 15)
      ZIPREFILL
    t = td + (b & md);
    x = ZIPENTRY(t);
    ZIPDUMPENTRY(b, k, x)
    e = (xadUINT8) (x >> 8);
    while(e > 16)
    {
      if(e == 99)
        return 1;
      t = t->t + (b & Zipmask[e-16]);
      x = ZIPENTRY(t);
      ZIPDUMPENTRY(b, k, x)
      e = (xadUINT8) (x >> 8);
    }
    if(k < e)
      ZIPREFILL
    d = (x >> 16) + (b & Zipmask[e]);
    ZIPDUMPBITS(e)

    s = q - d;
    if(s < zd->Slide) /* starts at the end of the window */
    {
      s += ZIPWSIZE;
      d = zd->Slide + ZIPWSIZE - s;
      if(d < n)
      {
        n -= d;
        do
          *q++ = *s++;
        while(--d);
        s = zd->Slide;
      }
    }
    do
      *q++ = *s++;
    while(--n);

    if(p > pend || q > qend)
      break;
  }

  zd->inpos = (xadUINT8 *) p;
  zd->wp = q - zd->Slide;
  zd->bb = b & ((1UL << k) - 1); /* the bits above are not counted yet */
  zd->bk = k;
  return r;
}

static xadINT32 Zipinflate_codes(struct ZipData *zd, struct Ziphuft *tl,
struct Ziphuft *td, xadINT32 bl, xadINT32 bd)
{
  register xadUINT32 e;  /* table entry flag/number of extra bits */
  xadUINT32 n, d;        /* length and index for copy */
  xadUINT32 w;           /* current window position */
  struct Ziphuft *t;       /* pointer to table entry */
  xadUINT32 ml, md;      /* masks for bl and bd bits */
  register xadUINT32 b;       /* bit buffer */
  register xadUINT32 k;  /* number of bits in bit buffer */

  /* make local copies of globals */
  b = zd->bb;                       /* initialize bit buffer */
  k = zd->bk;
  w = zd->wp;                       /* initialize window position */

  /* inflate the coded data */
  ml = Zipmask[bl];             /* precompute masks for speed */
  md = Zipmask[bd];
  while(!zd->errcode)           /* do until end of block */
  {
    if(zd->inend - zd->inpos >= 16 && w <= ZIPWSIZE - 32 - 258)
    {
      zd->bb = b;
      zd->bk = k;
      zd->wp = w;
      if((e = Zipinflate_fast(zd, tl, td, ml, md)) == 1)
        return 1;
      b = zd->bb;
      k = zd->bk;
      w = zd->wp;
      if(e)
        break;
    }
    ZIPNEEDBITS((xadUINT32)bl)
    if((e = (t = tl + ((xadUINT32)b & ml))->e) > 16)
      do
      {
        if (e == 99)
          return 1;
        ZIPDUMPBITS(t->b)
        e -= 16;
        ZIPNEEDBITS(e)
      } while ((e = (t = t->t + ((xadUINT32)b & Zipmask[e]))->e) > 16);
    ZIPDUMPBITS(t->b)
    if (e == 16)                /* then it's a literal */
    {
      zd->Slide[w++] = (xadUINT8)t->n;
      if(w == ZIPWSIZE)
      {
        Zipflush(zd, w);
        w = 0;
      }
    }
    else                        /* it's an EOB or a length */
    {
      /* exit if end of block */
      if (e == 15)
        break;

      /* get length of block to copy */
      ZIPNEEDBITS(e)
      n = t->n + ((xadUINT32)b & Zipmask[e]);
      ZIPDUMPBITS(e);

      /* decode distance of block to copy */
      ZIPNEEDBITS((xadUINT32)bd)
      if ((e = (t = td + ((xadUINT32)b & md))->e) > 16)
        do {
          if (e == 99)
            return 1;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while ((e = (t = t->t + ((xadUINT32)b & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      ZIPNEEDBITS(e)
      d = w - t->n - ((xadUINT32)b & Zipmask[e]);
      ZIPDUMPBITS(e)

      /* do the copy */
      do
      {
        n -= (e = (e = ZIPWSIZE - ((d &= ZIPWSIZE-1) > w ? d : w)) > n ? n : e);
        do
        {
          zd->Slide[w++] = zd->Slide[d++];
        } while (--e);
        if (w == ZIPWSIZE)
        {
          Zipflush(zd, w);
          w = 0;
        }
      } while (n);
    }
  }

  /* restore the globals from the locals */
  zd->wp = w;                       /* restore global window pointer */
  zd->bb = b;                       /* restore global bit buffer */
  zd->bk = k;

  /* done */
  return 0;
}

/* "decompress" an inflated type 0 (stored) block. */
static xadINT32 Zipinflate_stored(struct ZipData *zd)
{
  xadUINT32 n;           /* number of bytes in block */
  xadUINT32 w;           /* current window position */
  register xadUINT32 b;       /* bit buffer */
  register xadUINT32 k;  /* number of bits in bit buffer */

  /* make local copies of globals */
  b = zd->bb;                       /* initialize bit buffer */
  k = zd->bk;
  w = zd->wp;                       /* initialize window position */

  /* go to byte boundary */
  n = k & 7;
  ZIPDUMPBITS(n);

  /* get the length and its complement */
  ZIPNEEDBITS(16)
  n = ((xadUINT32)b & 0xffff);
  ZIPDUMPBITS(16)
  ZIPNEEDBITS(16)
  if (n != (xadUINT32)((~b) & 0xffff))
    return 1;                   /* error in compressed data */
  ZIPDUMPBITS(16)

  /* read and output the compressed data */
  while(n--)
  {
    ZIPNEEDBITS(8)
    zd->Slide[w++] = (xadUINT8)b;
    if (w == ZIPWSIZE)
    {
      Zipflush(zd, w);
      w = 0;
    }
    ZIPDUMPBITS(8)
  }

  /* restore the globals from the locals */
  zd->wp = w;                       /* restore global window pointer */
  zd->bb = b;                       /* restore global bit buffer */
  zd->bk = k;
  return 0;
}

static xadINT32 Zipinflate_fixed(struct ZipData *zd)
{
  struct Ziphuft *fixed_tl;
  struct Ziphuft *fixed_td;
  xadINT32 fixed_bl, fixed_bd;
  xadINT32 i;                /* temporary variable */
  xadUINT32 *l;

  l = zd->ll;

  /* literal table */
  for(i = 0; i < 144; i++)
    l[i] = 8;
  for(; i < 256; i++)
    l[i] = 9;
  for(; i < 280; i++)
    l[i] = 7;
  for(; i < 288; i++)          /* make a complete, but wrong code set */
    l[i] = 8;
  fixed_bl = 7;
  if((i = Ziphuft_build(zd, l, 288, 257, (xadUINT16 *) Zipcplens, (xadUINT16 *) Zipcplext, &fixed_tl, &fixed_bl)))
    return i;

  /* distance table */
  for(i = 0; i < 30; i++)      /* make an incomplete code set */
    l[i] = 5;
  fixed_bd = 5;
  if((i = Ziphuft_build(zd, l, 30, 0, (xadUINT16 *) Zipcpdist, (xadUINT16 *) Zipcpdext, &fixed_td, &fixed_bd)) > 1)
  {
    Ziphuft_free(zd, fixed_tl);
    return i;
  }

  /* decompress until an end-of-block code */
  i = Zipinflate_codes(zd, fixed_tl, fixed_td, fixed_bl, fixed_bd);

  Ziphuft_free(zd, fixed_td);
  Ziphuft_free(zd, fixed_tl);
  return i;
}

/* decompress an inflated type 2 (dynamic Huffman codes) block. */
static xadINT32 Zipinflate_dynamic(struct ZipData *zd)
{
  xadINT32 i;           /* temporary variables */
  xadUINT32 j;
  xadUINT32 *ll;
  xadUINT32 l;                  /* last length */
  xadUINT32 m;                  /* mask for bit lengths table */
  xadUINT32 n;                  /* number of lengths to get */
  struct Ziphuft *tl;      /* literal/length code table */
  struct Ziphuft *td;      /* distance code table */
  struct Ziphuft nodist;   /* takes the place of an empty td */
  xadINT32 bl;              /* lookup bits for tl */
  xadINT32 bd;              /* lookup bits for td */
  xadUINT32 nb;                 /* number of bit length codes */
  xadUINT32 nl;                 /* number of literal/length codes */
  xadUINT32 nd;                 /* number of distance codes */
  register xadUINT32 b;     /* bit buffer */
  register xadUINT32 k; /* number of bits in bit buffer */

  /* make local bit buffer */
  b = zd->bb;
  k = zd->bk;
  ll = zd->ll;

  /* read in table lengths */
  ZIPNEEDBITS(5)
  nl = 257 + ((xadUINT32)b & 0x1f);      /* number of literal/length codes */
  ZIPDUMPBITS(5)
  ZIPNEEDBITS(5)
  nd = 1 + ((xadUINT32)b & 0x1f);        /* number of distance codes */
  ZIPDUMPBITS(5)
  ZIPNEEDBITS(4)
  nb = 4 + ((xadUINT32)b & 0xf);         /* number of bit length codes */
  ZIPDUMPBITS(4)
  if(nl > 288 || nd > 32)
    return 1;                   /* bad lengths */

  /* read in bit-length-code lengths */
  for(j = 0; j < nb; j++)
  {
    ZIPNEEDBITS(3)
    ll[Zipborder[j]] = (xadUINT32)b & 7;
    ZIPDUMPBITS(3)
  }
  for(; j < 19; j++)
    ll[Zipborder[j]] = 0;

  /* build decoding table for trees--single level, 7 bit lookup */
  bl = 7;
  if((i = Ziphuft_build(zd, ll, 19, 19, NULL, NULL, &tl, &bl)) != 0)
  {
    if(i == 1)
      Ziphuft_free(zd, tl);
    return i;                   /* incomplete code set */
  }

  if(!tl)
    return 1;                   /* no codes at all */

  /* read in literal and distance code lengths */
  n = nl + nd;
  m = Zipmask[bl];
  i = l = 0;
  while((xadUINT32)i < n && !zd->errcode)
  {
    ZIPNEEDBITS((xadUINT32)bl)
    j = (td = tl + ((xadUINT32)b & m))->b;
    ZIPDUMPBITS(j)
    j = td->n;
    if (j < 16)                 /* length of code in bits (0..15) */
      ll[i++] = l = j;          /* save last length in l */
    else if (j == 16)           /* repeat last length 3 to 6 times */
    {
      ZIPNEEDBITS(2)
      j = 3 + ((xadUINT32)b & 3);
      ZIPDUMPBITS(2)
      if((xadUINT32)i + j > n)
      {
        Ziphuft_free(zd, tl);
        return 1;
      }
      while (j--)
        ll[i++] = l;
    }
    else if (j == 17)           /* 3 to 10 zero length codes */
    {
      ZIPNEEDBITS(3)
      j = 3 + ((xadUINT32)b & 7);
      ZIPDUMPBITS(3)
      if ((xadUINT32)i + j > n)
      {
        Ziphuft_free(zd, tl);
        return 1;
      }
      while (j--)
        ll[i++] = 0;
      l = 0;
    }
    else                        /* j == 18: 11 to 138 zero length codes */
    {
      ZIPNEEDBITS(7)
      j = 11 + ((xadUINT32)b & 0x7f);
      ZIPDUMPBITS(7)
      if ((xadUINT32)i + j > n)
      {
        Ziphuft_free(zd, tl);
        return 1;
      }
      while (j--)
        ll[i++] = 0;
      l = 0;
    }
  }

  /* free decoding table for trees */
  Ziphuft_free(zd, tl);

  /* restore the global bit buffer */
  zd->bb = b;
  zd->bk = k;

  /* build the decoding tables for literal/length and distance codes */
  bl = ZIPLBITS;
  if((i = Ziphuft_build(zd, ll, nl, 257, (xadUINT16 *) Zipcplens, (xadUINT16 *) Zipcplext, &tl, &bl)) != 0)
  {
    if(i == 1)
      Ziphuft_free(zd, tl);
    return i;                   /* incomplete code set */
  }
  if(!tl)
    return 1;                   /* no literal codes at all */
  bd = ZIPDBITS;
  if((i = Ziphuft_build(zd, ll + nl, nd, 0, (xadUINT16 *) Zipcpdist, (xadUINT16 *) Zipcpdext, &td, &bd)) > 1)
  { /* its tables are freed already, or were never made */
    Ziphuft_free(zd, tl);
    return i;
  }
  nodist.e = 99;                /* no distance codes: a match is an error */
  nodist.b = 0;

  /* decompress until an end-of-block code */
  i = Zipinflate_codes(zd, tl, td ? td : &nodist, bl, bd);

  /* free the decoding tables, return */
  Ziphuft_free(zd, tl);
  Ziphuft_free(zd, td);
  return i;
}

static xadINT32 Zipinflate_block(struct ZipData *zd, xadINT32 *e) /* e == last block flag */
{ /* decompress an inflated block */
  xadUINT32 t;                  /* block type */
  register xadUINT32 b;     /* bit buffer */
  register xadUINT32 k;     /* number of bits in bit buffer */

  /* make local bit buffer */
  b = zd->bb;
  k = zd->bk;

  /* read in last block bit */
  ZIPNEEDBITS(1)
  *e = (xadINT32)b & 1;
  ZIPDUMPBITS(1)

  /* read in block type */
  ZIPNEEDBITS(2)
  t = (xadUINT32)b & 3;
  ZIPDUMPBITS(2)

  /* restore the global bit buffer */
  zd->bb = b;
  zd->bk = k;

  /* inflate that block type */
  if(t == 2)
    return Zipinflate_dynamic(zd);
  if(t == 0)
    return Zipinflate_stored(zd);
  if(t == 1)
    return Zipinflate_fixed(zd);

  /* bad block type */
  return 2;
}

static xadINT32 Zipinflate(struct ZipData *zd) /* decompress an inflated entry */
{
  xadINT32 e;               /* last block flag */
  xadINT32 r;           /* result code */

  /* initialize window, bit buffer */
  /* zd->wp = 0; */
  /* zd->bk = 0; */
  /* zd->bb = 0; */

  /* decompress until the last block */
  do
  {
    if((r = Zipinflate_block(zd, &e)))
      return r;
  } while(!e);

  Zipflush(zd, zd->wp);

  /* return success */
  return 0;
}

/**************************************************************************************************/

struct ZIPshrinkleaf {
  struct ZIPshrinkleaf *parent;
  struct ZIPshrinkleaf *next_sibling;
  struct ZIPshrinkleaf *first_child;
  xadUINT8 value;
};

#define ZIPREADBITS(nbits,zdest) {if(nbits>bits_left) {xadUINT32 temp; zipeof=1;\
  while (bits_left<=8*(sizeof(bitbuf)-1) && (temp=Zipgetbyte(zd))!=~0) {\
  bitbuf|=temp<<bits_left; bits_left+=8; zipeof=0;}\
  if(nbits>bits_left) zipeof=1;}\
  zdest=(xadINT32)((xadUINT16)bitbuf&Zipmask[nbits]);bitbuf>>=nbits;bits_left-=nbits;}

/* Removes all nodes without children. The parent links lead back up: with
 * recursion a long string would need more stack than there is.
 */
static void Zippartial_clear(struct ZIPshrinkleaf *node)
{
  struct ZIPshrinkleaf *cursib = node, *lastsib = 0, *parent = node + 256;

  for(;;)
  {
    if(cursib->first_child)
    {
      parent = cursib;
      cursib = cursib->first_child;
      lastsib = 0;
      continue;
    }
    if((cursib - node) > 256) /* no children (leaf):  clear it */
    {
      if(!lastsib)
        parent->first_child = cursib->next_sibling;
      else
        lastsib->next_sibling = cursib->next_sibling;
      cursib->parent = 0;
    }
    else
      lastsib = cursib;
    cursib = cursib->next_sibling;
    while(!cursib)
    {
      if(parent == node + 256)
        return;
      lastsib = parent;
      cursib = parent->next_sibling;
      parent = parent->parent;
    }
  }
}

static void Zipunshrink(struct ZipData *zd)
{
  xadUINT8 *stacktop, *newstr, *outptr;
  struct ZIPshrinkleaf *node, *bogusnode, *lastfreenode, *freenode, *curnode, *lastnode, *oldnode;
  xadINT32 codesize=9, code, oldcode, len, KwKwK;
  xadUINT32 outcnt = 0, bitbuf = 0, zipeof = 0, bits_left = 0;
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;

  stacktop = zd->Stack + 8192 - 1;
  outptr = zd->Slide;

  if((node = (struct ZIPshrinkleaf *) xadAllocVec(XADM 8192
  *sizeof(struct ZIPshrinkleaf), XADMEMF_CLEAR)))
  {
    lastnode = node;
    bogusnode = node + 256;
    lastfreenode = node + 256;

    for(code = 0; code < 256; ++code)
    {
      node[code].value = code;
      node[code].parent = bogusnode;
      node[code].next_sibling = &node[code+1];
      /* node[code].first_child = 0; */
    }
    node[255].next_sibling = 0;
    /* for(code = 257; code < 8192; ++code) */
    /*   node[code].parent = node[code].next_sibling = 0; */

    /* Get and output first code, then loop over remaining ones. */

    ZIPREADBITS(codesize, oldcode)
    if(!zipeof)
    {
      *(outptr++) = (xadUINT8)oldcode;
      ++outcnt;
    }

    do
    {
      ZIPREADBITS(codesize, code)
      if(zipeof)
        break;
      if(code == 256)
      {
        ZIPREADBITS(codesize, code)
        if(code == 1)
        {
          if(++codesize > 13)
          {
            zd->errcode = XADERR_ILLEGALDATA;
            break;
          }
        }
        else if(code == 2)
        {
          Zippartial_clear(node);    /* clear the leafs */
          lastfreenode = bogusnode;  /* reset start of free-node search */
        }
        continue;
      }

      /* Translate code:  traverse tree from leaf back to root. */

      curnode = &node[code];
      newstr = stacktop;

      if(curnode->parent)
        KwKwK = XADFALSE;
      else
      {
        KwKwK = XADTRUE;
        --newstr;   /* last character will be same as first character */
        curnode = &node[oldcode];
      }

      do
      {
        if(newstr < zd->Stack)      /* the chain goes round */
        {
          curnode = 0;
          break;
        }
        *newstr-- = curnode->value;
        curnode = curnode->parent;
      } while(curnode != bogusnode && curnode);

      if(!curnode)
      {
        zd->errcode = XADERR_ILLEGALDATA;
        break;
      }

      len = stacktop - newstr++;
      if(KwKwK)
        *stacktop = *newstr;

      /* Write expanded string in reverse order to output buffer. */

      {
        register xadUINT8 *p;

        for(p = newstr; p < newstr+len; ++p)
        {
          *outptr++ = *p;
          if(++outcnt == ZIPWSIZE)
          {
            Zipflush(zd, outcnt);
            outptr = zd->Slide;
            outcnt = 0;
          }
        }
      }

      /* Add new leaf (first character of newstr) to tree as child of oldcode. */

      /* search for freenode */
      freenode = lastfreenode + 1;
      while(freenode < node+8192 && freenode->parent)
        ++freenode;
      if(freenode >= node+8192)     /* tree is full, nothing to add */
      {
        lastfreenode = node+8192-1;
        oldcode = code;
        continue;
      }
      lastfreenode = freenode;

      oldnode = &node[oldcode];
      if(!oldnode->first_child)   /* no children yet:  add first one */
      {
        if(!oldnode->parent)
        {
          oldnode->next_sibling = bogusnode;
        }
        oldnode->first_child = freenode;
      }
      else
      {
        curnode = oldnode->first_child;
        while(curnode)          /* find last child in sibling chain */
        {
          lastnode = curnode;
          curnode = curnode->next_sibling;
        }
        lastnode->next_sibling = freenode;
      }
      freenode->value = *newstr;
      freenode->parent = oldnode;
      if(freenode->next_sibling != bogusnode)  /* no adoptions today... */
        freenode->first_child = 0;
      freenode->next_sibling = 0;

      oldcode = code;
    } while(!zipeof);

    if(outcnt > 0)
      Zipflush(zd, outcnt);

    xadFreeObjectA(XADM node, 0);
  }
  else
    zd->errcode = XADERR_NOMEMORY;
}
/**************************************************************************************************/

/* Tables for length and distance */
static const xadUINT16 Zipcplen2[] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17,
  18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34,
  35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51,
  52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65};
static const xadUINT16 Zipcplen3[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
  19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
  36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52,
  53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66};
static const xadUINT16 Zipextra[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  8};
static const xadUINT16 Zipcpdist4[] = {1, 65, 129, 193, 257, 321, 385, 449, 513, 577, 641, 705,
  769, 833, 897, 961, 1025, 1089, 1153, 1217, 1281, 1345, 1409, 1473,
  1537, 1601, 1665, 1729, 1793, 1857, 1921, 1985, 2049, 2113, 2177,
  2241, 2305, 2369, 2433, 2497, 2561, 2625, 2689, 2753, 2817, 2881,
  2945, 3009, 3073, 3137, 3201, 3265, 3329, 3393, 3457, 3521, 3585,
  3649, 3713, 3777, 3841, 3905, 3969, 4033};
static const xadUINT16 Zipcpdist8[] = {1, 129, 257, 385, 513, 641, 769, 897, 1025, 1153, 1281,
  1409, 1537, 1665, 1793, 1921, 2049, 2177, 2305, 2433, 2561, 2689,
  2817, 2945, 3073, 3201, 3329, 3457, 3585, 3713, 3841, 3969, 4097,
  4225, 4353, 4481, 4609, 4737, 4865, 4993, 5121, 5249, 5377, 5505,
  5633, 5761, 5889, 6017, 6145, 6273, 6401, 6529, 6657, 6785, 6913,
  7041, 7169, 7297, 7425, 7553, 7681, 7809, 7937, 8065};

static xadINT32 Zipget_tree(struct ZipData *zd, xadUINT32 *l, xadUINT32 n)
{
  xadUINT32 i;           /* bytes remaining in list */
  xadUINT32 k;           /* lengths entered */
  xadUINT32 j;           /* number of codes */
  xadUINT32 b;           /* bit length for those codes */

  /* get bit lengths */
  i = Zipgetbyte(zd) + 1;                     /* length/count pairs to read */
  k = 0;                                /* next code */
  do {
    b = ((j = Zipgetbyte(zd)) & 0xf) + 1;     /* bits in code (1..16) */
    j = ((j & 0xf0) >> 4) + 1;          /* codes with those bits (1..16) */
    if(k + j > n)
      return 4;                         /* don't overflow l[] */
    do {
      l[k++] = b;
    } while(--j);
  } while(--i);
  return k != n ? 4 : 0;                /* should have read n of them */
}

static void Zipexplode_lit8(struct ZipData *zd, struct Ziphuft *tb, struct Ziphuft *tl, struct Ziphuft *td, xadINT32 bb, xadINT32 bl, xadINT32 bd)
{
  xadINT32 s;               /* bytes to decompress */
  register xadUINT32 e;  /* table entry flag/number of extra bits */
  xadUINT32 n, d;        /* length and index for copy */
  xadUINT32 w;           /* current window position */
  struct Ziphuft *t;       /* pointer to table entry */
  xadUINT32 mb, ml, md;  /* masks for bb, bl, and bd bits */
  register xadUINT32 b;       /* bit buffer */
  register xadUINT32 k;  /* number of bits in bit buffer */
  xadUINT32 u;           /* true if unflushed */

  /* Zipexplode the coded data */
  b = k = w = 0;                /* initialize bit buffer, window */
  u = 1;                        /* buffer unflushed */
  mb = Zipmask[bb];           /* precompute masks for speed */
  ml = Zipmask[bl];
  md = Zipmask[bd];
  s = zd->ucsize;
  while(s > 0 && !zd->errcode)  /* do until zd->ucsize bytes uncompressed */
  {
    ZIPNEEDBITS(1)
    if(b & 1)                  /* then literal--decode it */
    {
      ZIPDUMPBITS(1)
      s--;
      ZIPNEEDBITS((xadUINT32)bb)    /* get coded literal */
      if((e = (t = tb + ((~(xadUINT32)b) & mb))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      zd->Slide[w++] = (xadUINT8)t->n;
      if(w == ZIPWSIZE)
      {
        Zipflush(zd, w);
        w = u = 0;
      }
    }
    else                        /* else distance/length */
    {
      ZIPDUMPBITS(1)
      ZIPNEEDBITS(7)               /* get distance low bits */
      d = (xadUINT32)b & 0x7f;
      ZIPDUMPBITS(7)
      ZIPNEEDBITS((xadUINT32)bd)    /* get coded distance high bits */
      if((e = (t = td + ((~(xadUINT32)b) & md))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      d = w - d - t->n;       /* construct offset */
      ZIPNEEDBITS((xadUINT32)bl)    /* get coded length */
      if((e = (t = tl + ((~(xadUINT32)b) & ml))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      n = t->n;
      if(e)                    /* get length extra bits */
      {
        ZIPNEEDBITS(8)
        n += (xadUINT32)b & 0xff;
        ZIPDUMPBITS(8)
      }

      /* do the copy */
      s -= n;
      do {
        n -= (e = (e = ZIPWSIZE - ((d &= ZIPWSIZE-1) > w ? d : w)) > n ? n : e);
        if(u && w <= d)
        {
          memset(zd->Slide + w, 0, e);
          w += e;
          d += e;
        }
        else /* or use xadCopyMem */
            do {
              zd->Slide[w++] = zd->Slide[d++];
            } while(--e);
        if(w == ZIPWSIZE)
        {
          Zipflush(zd, w);
          w = u = 0;
        }
      } while(n);
    }
  }

  Zipflush(zd, w);
}

static void Zipexplode_lit4(struct ZipData *zd, struct Ziphuft *tb,
struct Ziphuft *tl, struct Ziphuft *td, xadINT32 bb, xadINT32 bl, xadINT32 bd)
{
  xadINT32 s;               /* bytes to decompress */
  register xadUINT32 e;  /* table entry flag/number of extra bits */
  xadUINT32 n, d;        /* length and index for copy */
  xadUINT32 w;           /* current window position */
  struct Ziphuft *t;       /* pointer to table entry */
  xadUINT32 mb, ml, md;  /* masks for bb, bl, and bd bits */
  register xadUINT32 b;       /* bit buffer */
  register xadUINT32 k;  /* number of bits in bit buffer */
  xadUINT32 u;           /* true if unflushed */

  /* Zipexplode the coded data */
  b = k = w = 0;                /* initialize bit buffer, window */
  u = 1;                        /* buffer unflushed */
  mb = Zipmask[bb];           /* precompute masks for speed */
  ml = Zipmask[bl];
  md = Zipmask[bd];
  s = zd->ucsize;
  while(s > 0 && !zd->errcode)  /* do until zd->ucsize bytes uncompressed */
  {
    ZIPNEEDBITS(1)
    if(b & 1)                  /* then literal--decode it */
    {
      ZIPDUMPBITS(1)
      s--;
      ZIPNEEDBITS((xadUINT32)bb)    /* get coded literal */
      if((e = (t = tb + ((~(xadUINT32)b) & mb))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      zd->Slide[w++] = (xadUINT8)t->n;
      if(w == ZIPWSIZE)
      {
        Zipflush(zd, w);
        w = u = 0;
      }
    }
    else                        /* else distance/length */
    {
      ZIPDUMPBITS(1)
      ZIPNEEDBITS(6)               /* get distance low bits */
      d = (xadUINT32)b & 0x3f;
      ZIPDUMPBITS(6)
      ZIPNEEDBITS((xadUINT32)bd)    /* get coded distance high bits */
      if((e = (t = td + ((~(xadUINT32)b) & md))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      d = w - d - t->n;       /* construct offset */
      ZIPNEEDBITS((xadUINT32)bl)    /* get coded length */
      if((e = (t = tl + ((~(xadUINT32)b) & ml))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      n = t->n;
      if(e)                    /* get length extra bits */
      {
        ZIPNEEDBITS(8)
        n += (xadUINT32)b & 0xff;
        ZIPDUMPBITS(8)
      }

      /* do the copy */
      s -= n;
      do {
        n -= (e = (e = ZIPWSIZE - ((d &= ZIPWSIZE-1) > w ? d : w)) > n ? n : e);
        if(u && w <= d)
        {
          memset(zd->Slide + w, 0, e);
          w += e;
          d += e;
        }
        else /* or use xadCopyMem */
            do {
              zd->Slide[w++] = zd->Slide[d++];
            } while(--e);
        if(w == ZIPWSIZE)
        {
          Zipflush(zd, w);
          w = u = 0;
        }
      } while(n);
    }
  }

  Zipflush(zd, w);
}

static void Zipexplode_nolit8(struct ZipData *zd, struct Ziphuft *tl,
struct Ziphuft *td, xadINT32 bl, xadINT32 bd)
{
  xadINT32 s;               /* bytes to decompress */
  register xadUINT32 e;  /* table entry flag/number of extra bits */
  xadUINT32 n, d;        /* length and index for copy */
  xadUINT32 w;           /* current window position */
  struct Ziphuft *t;       /* pointer to table entry */
  xadUINT32 ml, md;      /* masks for bl and bd bits */
  register xadUINT32 b;       /* bit buffer */
  register xadUINT32 k;  /* number of bits in bit buffer */
  xadUINT32 u;           /* true if unflushed */

  /* Zipexplode the coded data */
  b = k = w = 0;                /* initialize bit buffer, window */
  u = 1;                        /* buffer unflushed */
  ml = Zipmask[bl];           /* precompute masks for speed */
  md = Zipmask[bd];
  s = zd->ucsize;
  while(s > 0 && !zd->errcode)  /* do until zd->ucsize bytes uncompressed */
  {
    ZIPNEEDBITS(1)
    if(b & 1)                  /* then literal--get eight bits */
    {
      ZIPDUMPBITS(1)
      s--;
      ZIPNEEDBITS(8)
      zd->Slide[w++] = (xadUINT8)b;
      if(w == ZIPWSIZE)
      {
        Zipflush(zd, w);
        w = u = 0;
      }
      ZIPDUMPBITS(8)
    }
    else                        /* else distance/length */
    {
      ZIPDUMPBITS(1)
      ZIPNEEDBITS(7)               /* get distance low bits */
      d = (xadUINT32)b & 0x7f;
      ZIPDUMPBITS(7)
      ZIPNEEDBITS((xadUINT32)bd)    /* get coded distance high bits */
      if((e = (t = td + ((~(xadUINT32)b) & md))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      d = w - d - t->n;       /* construct offset */
      ZIPNEEDBITS((xadUINT32)bl)    /* get coded length */
      if((e = (t = tl + ((~(xadUINT32)b) & ml))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      n = t->n;
      if(e)                    /* get length extra bits */
      {
        ZIPNEEDBITS(8)
        n += (xadUINT32)b & 0xff;
        ZIPDUMPBITS(8)
      }

      /* do the copy */
      s -= n;
      do {
        n -= (e = (e = ZIPWSIZE - ((d &= ZIPWSIZE-1) > w ? d : w)) > n ? n : e);
        if(u && w <= d)
        {
          memset(zd->Slide + w, 0, e);
          w += e;
          d += e;
        }
        else /* or use xadCopyMem */
            do {
              zd->Slide[w++] = zd->Slide[d++];
            } while(--e);
        if(w == ZIPWSIZE)
        {
          Zipflush(zd, w);
          w = u = 0;
        }
      } while(n);
    }
  }

  Zipflush(zd, w);
}

static void Zipexplode_nolit4(struct ZipData *zd, struct Ziphuft *tl,
struct Ziphuft *td, xadUINT32 bl, xadUINT32 bd)
{
  xadINT32 s;               /* bytes to decompress */
  register xadUINT32 e;  /* table entry flag/number of extra bits */
  xadUINT32 n, d;        /* length and index for copy */
  xadUINT32 w;           /* current window position */
  struct Ziphuft *t;       /* pointer to table entry */
  xadUINT32 ml, md;      /* masks for bl and bd bits */
  register xadUINT32 b;       /* bit buffer */
  register xadUINT32 k;  /* number of bits in bit buffer */
  xadUINT32 u;           /* true if unflushed */

  /* Zipexplode the coded data */
  b = k = w = 0;                /* initialize bit buffer, window */
  u = 1;                        /* buffer unflushed */
  ml = Zipmask[bl];           /* precompute masks for speed */
  md = Zipmask[bd];
  s = zd->ucsize;
  while(s > 0 && !zd->errcode)  /* do until zd->ucsize bytes uncompressed */
  {
    ZIPNEEDBITS(1)
    if(b & 1)                  /* then literal--get eight bits */
    {
      ZIPDUMPBITS(1)
      s--;
      ZIPNEEDBITS(8)
      zd->Slide[w++] = (xadUINT8)b;
      if(w == ZIPWSIZE)
      {
        Zipflush(zd, w);
        w = u = 0;
      }
      ZIPDUMPBITS(8)
    }
    else                        /* else distance/length */
    {
      ZIPDUMPBITS(1)
      ZIPNEEDBITS(6)               /* get distance low bits */
      d = (xadUINT32)b & 0x3f;
      ZIPDUMPBITS(6)
      ZIPNEEDBITS((xadUINT32)bd)    /* get coded distance high bits */
      if((e = (t = td + ((~(xadUINT32)b) & md))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      d = w - d - t->n;       /* construct offset */
      ZIPNEEDBITS((xadUINT32)bl)    /* get coded length */
      if((e = (t = tl + ((~(xadUINT32)b) & ml))->e) > 16)
        do {
          if(e == 99)
            return;
          ZIPDUMPBITS(t->b)
          e -= 16;
          ZIPNEEDBITS(e)
        } while((e = (t = t->t + ((~(xadUINT32)b) & Zipmask[e]))->e) > 16);
      ZIPDUMPBITS(t->b)
      n = t->n;
      if(e)                    /* get length extra bits */
      {
        ZIPNEEDBITS(8)
        n += (xadUINT32)b & 0xff;
        ZIPDUMPBITS(8)
      }

      /* do the copy */
      s -= n;
      do {
        n -= (e = (e = ZIPWSIZE - ((d &= ZIPWSIZE-1) > w ? d : w)) > n ? n : e);
        if(u && w <= d)
        {
          memset(zd->Slide + w, 0, e);
          w += e;
          d += e;
        }
        else /* or use xadCopyMem */
            do {
              zd->Slide[w++] = zd->Slide[d++];
            } while(--e);
        if(w == ZIPWSIZE)
        {
          Zipflush(zd, w);
          w = u = 0;
        }
      } while(n);
    }
  }

  Zipflush(zd, w);
}

static void Zipexplode(struct ZipData *zd)
{
  xadUINT32 r;           /* return codes */
  struct Ziphuft *tb;      /* literal code table */
  struct Ziphuft *tl;      /* length code table */
  struct Ziphuft *td;      /* distance code table */
  xadINT32 bb;               /* bits for tb */
  xadINT32 bl;               /* bits for tl */
  xadINT32 bd;               /* bits for td */
  xadUINT32 *l;          /* bit lengths for codes */

  l = zd->ll;
  /* Tune base table sizes.  Note: I thought that to truly optimize speed,
     I would have to select different bl, bd, and bb values for different
     compressed file sizes.  I was suprised to find out the the values of
     7, 7, and 9 worked best over a very wide range of sizes, except that
     bd = 8 worked marginally better for large compressed sizes. */
  bl = 7;
  bd = zd->csize > 200000L ? 8 : 7;

  /* With literal tree--minimum match length is 3 */
  if(zd->Flags & 4)
  {
    bb = 9;                     /* base table size for literals */
    if(Zipget_tree(zd,l, 256))
      return;
    if((r = Ziphuft_build(zd, l, 256, 256, NULL, NULL, &tb, &bb)))
    {
      if(r == 1)
        Ziphuft_free(zd, tb);
      return;
    }
    if(Zipget_tree(zd,l, 64))
    {
      Ziphuft_free(zd, tb);
      return;
    }
    if((r = Ziphuft_build(zd, l, 64, 0, (xadUINT16 *) Zipcplen3,
    (xadUINT16 *) Zipextra, &tl, &bl)))
    {
      if(r == 1)
        Ziphuft_free(zd, tl);
      Ziphuft_free(zd, tb);
      return;
    }
    if(Zipget_tree(zd,l, 64))
    {
      Ziphuft_free(zd, tl);
      Ziphuft_free(zd, tb);
      return;
    }
    if(zd->Flags & 2)      /* true if 8K */
    {
      if((r = Ziphuft_build(zd, l, 64, 0, (xadUINT16 *) Zipcpdist8,
      (xadUINT16 *) Zipextra, &td, &bd)))
      {
        if(r == 1)
          Ziphuft_free(zd, td);
        Ziphuft_free(zd, tl);
        Ziphuft_free(zd, tb);
        return;
      }
      Zipexplode_lit8(zd, tb, tl, td, bb, bl, bd);
    }
    else                                        /* else 4K */
    {
      if((r = Ziphuft_build(zd, l, 64, 0, (xadUINT16 *) Zipcpdist4, (xadUINT16 *) Zipextra, &td, &bd)))
      {
        if(r == 1)
          Ziphuft_free(zd, td);
        Ziphuft_free(zd, tl);
        Ziphuft_free(zd, tb);
        return ;
      }
      Zipexplode_lit4(zd, tb, tl, td, bb, bl, bd);
    }
    Ziphuft_free(zd, td);
    Ziphuft_free(zd, tl);
    Ziphuft_free(zd, tb);
  }
  else /* No literal tree--minimum match length is 2 */
  {
    if(Zipget_tree(zd,l, 64))
      return;
    if((r = Ziphuft_build(zd, l, 64, 0, (xadUINT16 *) Zipcplen2, (xadUINT16 *) Zipextra, &tl, &bl)))
    {
      if(r == 1)
        Ziphuft_free(zd, tl);
      return;
    }
    if((r = Zipget_tree(zd,l, 64)))
    {
      Ziphuft_free(zd, tl);
      return;
    }
    if(zd->Flags & 2)      /* true if 8K */
    {
      if((r = Ziphuft_build(zd, l, 64, 0, (xadUINT16 *) Zipcpdist8, (xadUINT16 *) Zipextra, &td, &bd)))
      {
        if(r == 1)
          Ziphuft_free(zd, td);
        Ziphuft_free(zd, tl);
        return;
      }
      Zipexplode_nolit8(zd, tl, td, bl, bd);
    }
    else                                        /* else 4K */
    {
      if((r = Ziphuft_build(zd, l, 64, 0, (xadUINT16 *) Zipcpdist4, (xadUINT16 *) Zipextra, &td, &bd)))
      {
        if(r == 1)
          Ziphuft_free(zd, td);
        Ziphuft_free(zd, tl);
        return;
      }
      Zipexplode_nolit4(zd, tl, td, (xadUINT32) bl, (xadUINT32) bd);
    }
    Ziphuft_free(zd, td);
    Ziphuft_free(zd, tl);
  }
}

/**************************************************************************************************/

#define ZIPDLE    144
typedef xadUINT8 Zipf_array[64];        /* for followers[256][64] */

static const xadUINT8 ZipL_table[] = {0, 0x7f, 0x3f, 0x1f, 0x0f};
static const xadUINT8 ZipD_shift[] = {0, 0x07, 0x06, 0x05, 0x04};
static const xadUINT8 ZipB_table[] = {
 8, 1, 1, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 5,
 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6,
 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7,
 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
 8, 8, 8, 8
};

static void Zipunreduce(struct ZipData *zd, xadINT32 factor)   /* expand probabilistically reduced data */
{
  register xadINT32 lchar = 0;
  xadINT32 nchar, ExState = 0, V = 0, Len = 0;
  xadINT32 s = zd->ucsize;  /* number of bytes left to decompress */
  xadUINT32 w = 0;      /* position in output window slide[] */
  xadUINT32 u = 1;      /* true if slide[] unflushed */
  xadUINT32 zipeof = 0, bits_left = 0, bitbuf = 0;
  xadUINT8 *Slen, *slide;
  Zipf_array *followers;     /* shared work space */

  Slen = zd->Stack;
  slide = zd->Slide;
  followers = (Zipf_array *)(zd->Slide + 0x4000);
  --factor; /* factor is compression method - 1 */

  {
    register xadINT32 x;
    register xadINT32 i;

    for(x = 255; x >= 0; x--)
    {
       ZIPREADBITS(6, Slen[x])   /* ; */
       for(i = 0; (xadUINT8)i < Slen[x]; i++)
         ZIPREADBITS(8, followers[x][i])   /* ; */
    }
  }

  while(s > 0 && !zipeof)
  {
    if(Slen[lchar] == 0)
      ZIPREADBITS(8, nchar)   /* ; */
    else
    {
      ZIPREADBITS(1, nchar)   /* ; */
      if(nchar != 0)
        ZIPREADBITS(8, nchar)       /* ; */
      else
      {
        xadINT32 follower;
        xadINT32 bitsneeded = ZipB_table[Slen[lchar]];

        ZIPREADBITS(bitsneeded, follower)   /* ; */
        nchar = followers[lchar][follower];
      }
    }
    /* expand the resulting byte */
    switch(ExState)
    {
    case 0:
      if(nchar != ZIPDLE)
      {
        s--;
        slide[w++] = (xadUINT8)nchar;
        if(w == 0x4000)
        {
          Zipflush(zd, w);
          w = u = 0;
        }
      }
      else
        ExState = 1;
      break;
    case 1:
      if(nchar != 0)
      {
        V = nchar;
        Len = V & ZipL_table[factor];
        if(Len == ZipL_table[factor])
          ExState = 2;
        else
          ExState = 3;
      }
      else
      {
        s--;
        slide[w++] = ZIPDLE;
        if(w == 0x4000)
        {
          Zipflush(zd, w);
          w = u = 0;
        }
        ExState = 0;
      }
      break;
    case 2:
      Len += nchar;
      ExState = 3;
      break;
    case 3:
      {
        register xadUINT32 e, n = Len + 3, d = w - ((((V >> ZipD_shift[factor]) & Zipmask[factor]) << 8) + nchar + 1);

        s -= n;
        do
        {
          n -= (e = (e = 0x4000 - ((d &= 0x3fff) > w ? d : w)) > n ? n : e);
          if(u && w <= d)
          {
            memset(slide + w, 0, e);
            w += e;
            d += e;
          }
          else /* or use xadCopyMem */
          {
            do
            {
              slide[w++] = slide[d++];
            } while(--e);
          }
          if(w == 0x4000)
          {
            Zipflush(zd, w);
            w = u = 0;
          }
        } while(n);

        ExState = 0;
      }
      break;
    }

    /* store character for next iteration */
    lchar = nchar;
  }

  /* flush out slide */
  Zipflush(zd, w);
}

/**************************************************************************************************/

/* The input behind a header is in the buffer already, still encrypted. */
static void Zipdecryptrest(struct ZipData *zd, xadUINT32 crypt)
{
  zd->Crypt = crypt;
  zd->inend = zd->inpos + Zipdecrypt(zd, zd->inpos, zd->inend - zd->inpos);
}

static xadINT32 CheckZipPWD(struct ZipData *zd, struct xadMasterBase *xadMasterBase, xadUINT32 val)
{
  xadUINT32 i;
  xadSTRPTR pwd;
  xadUINT8 head[12];

  if(!(pwd = zd->Password) || !*pwd)
    return XADERR_PASSWORD;

  for(i = 0; i < 256; ++i)
  {
    xadUINT8 b = i;
    zd->crctab[i] = xadCalcCRC32(XADM XADCRC32_ID1, 0, 1, &b);
  }

  zd->Keys[0] = 305419896;
  zd->Keys[1] = 591751049;
  zd->Keys[2] = 878082192;

  while(*pwd)
  {
    xadUINT32 k = zd->Keys[0];

    k = zd->crctab[(k ^ (xadUINT8) *(pwd++)) & 0xFF] ^ (k >> 8);
    zd->Keys[0] = k;
    zd->Keys[1] = (zd->Keys[1] + (k & 0xFF)) * 134775813 + 1;
    k = zd->Keys[2];
    zd->Keys[2] = zd->crctab[(k ^ (zd->Keys[1] >> 24)) & 0xFF] ^ (k >> 8);
  }

  for(i = 0; i < 12; ++i)
    head[i] = Zipgetbyte(zd);
  if(zd->errcode)
    return zd->errcode;
  zd->Crypt = 1;
  Zipdecrypt(zd, head, 12);
  Zipdecryptrest(zd, 1);

  return (val == head[11]) ? XADERR_OK : XADERR_PASSWORD;
}

/* Layout of the data: salt (8, 12 or 16 bytes), two bytes to check the
   password, the data, ten bytes of the authentication code. */
static xadINT32 Zipaesstart(struct ZipData *zd, xadUINT32 strength)
{
  static volatile xadINT32 ready;
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;
  struct ZipAES *a;
  xadUINT8 head[18], key[66];
  xadUINT32 i, salt = 4 + 4*strength, len = 8 + 8*strength;

  if(!zd->Password || !*zd->Password)
    return XADERR_PASSWORD;
  if(zd->csize < salt + 12)
    return XADERR_ILLEGALDATA;
  if(!(zd->AES = a = (struct ZipAES *) xadAllocVec(XADM sizeof(struct ZipAES),
  XADMEMF_PUBLIC|XADMEMF_CLEAR)))
    return XADERR_NOMEMORY;
  if(!ready) /* two tasks may do this together: both write the same */
  {
    AesGenTables();
    ready = 1;
  }

  for(i = 0; i < salt + 2; ++i)
    head[i] = Zipgetbyte(zd);
  if(zd->errcode)
    return zd->errcode;
  pbkdf2(&a->hmac, (xadUINT8 *) zd->Password, strlen(zd->Password), head, salt,
  key, 2*len + 2);
  if(key[2*len] != head[salt] || key[2*len+1] != head[salt+1])
    return XADERR_PASSWORD;
  Aes_SetKey_Enc((UInt32 *) a->aes + 4, key, len); /* the counter before it is 0 */
  hmac_key(&a->hmac, key + len, len);
  a->left = zd->csize - salt - 12;
  Zipdecryptrest(zd, 2);
  return XADERR_OK;
}

/* Reads what the decoder left, and compares the code. */
static xadINT32 Zipaescheck(struct ZipData *zd)
{
  xadUINT8 mac[20], bad = 0;
  xadUINT32 i;

  while(Zipfill(zd))
    ;
  if(zd->errcode)
    return zd->errcode;
  if(zd->AES->left || zd->AES->maclen != 10)
    return XADERR_INPUT;
  hmac_end(&zd->AES->hmac, mac);
  for(i = 0; i < 10; ++i)
    bad |= mac[i] ^ zd->AES->mac[i];
  return bad ? XADERR_CHECKSUM : XADERR_OK;
}

/**************************************************************************************************/
/* Deflate64, bzip2 and LZMA, with the decoders of the 7z client */

struct SzNode {
  struct ZipData *zd;
  Byte           *buf;
  size_t         pos, lim;
  Byte           eof;
  Byte           big;     /* Deflate64 */
  union {
    struct Inflate inf;
    struct { bz_stream s; struct mh *base; Byte on; } bz;
    struct { CLzmaDec d; ISzAlloc alloc; struct xadMasterBase *xad; } lzma;
  } u;
};

static SRes fill(struct SzNode *n)
{
  struct ZipData *zd = n->zd;

  n->pos = n->lim = 0;
  if(zd->inpos != zd->inend || Zipfill(zd))
  {
    n->buf = zd->inpos;
    n->lim = zd->inend - zd->inpos;
    zd->inpos = zd->inend;
  }
  else
    n->eof = 1;
  return zd->errcode ? SZ_ERROR_READ : SZ_OK;
}

#include "nodedec.h"

static void *ziplzmaalloc(ISzAllocPtr p, size_t size)
{
  struct xadMasterBase *xadMasterBase =
  Z7_CONTAINER_FROM_VTBL(p, struct SzNode, u.lzma.alloc)->u.lzma.xad;

  return size && size < 0x7FFFFFF0 ? xadAllocVec(XADM size, XADMEMF_ANY) : 0;
}

static void ziplzmafree(ISzAllocPtr p, void *mem)
{
  struct xadMasterBase *xadMasterBase =
  Z7_CONTAINER_FROM_VTBL(p, struct SzNode, u.lzma.alloc)->u.lzma.xad;

  if(mem)
    xadFreeObjectA(XADM mem, 0);
}

/* Data: version (2), size of the properties (2), the properties, the stream */
static SRes ziplzmastart(struct SzNode *n)
{
  Byte h[9];
  UInt32 i, d, size = n->zd->ucsize;

  for(i = 0; i < 9; ++i)
  {
    xadINT32 c = Zipgetbyte(n->zd);
    if(c == -1)
      return SZ_ERROR_DATA;
    h[i] = c;
  }
  if(h[2] != 5 || h[3])
    return SZ_ERROR_UNSUPPORTED;
  d = GetUi32(h+5);
  if(size < d) /* never more than the data can use */
    SetUi32(h+5, size < 4096 ? 4096 : size)
  n->u.lzma.alloc.Alloc = ziplzmaalloc;
  n->u.lzma.alloc.Free = ziplzmafree;
  RINOK(LzmaDec_Allocate(&n->u.lzma.d, h+4, 5, &n->u.lzma.alloc))
  LzmaDec_Init(&n->u.lzma.d);
  return SZ_OK;
}

static SRes unlzma(struct SzNode *n, Byte *out, size_t size)
{
  while(size)
  {
    SizeT o = size, i;
    ELzmaStatus st;

    if(n->pos == n->lim && !n->eof)
      RINOK(fill(n))
    i = n->lim - n->pos;
    RINOK(LzmaDec_DecodeToBuf(&n->u.lzma.d, out, &o, n->buf + n->pos, &i,
    LZMA_FINISH_ANY, &st))
    n->pos += i;
    out += o;
    size -= o;
    if(!o && !i)
      return SZ_ERROR_DATA;
  }
  return SZ_OK;
}

static void Zipnode(struct ZipData *zd, xadUINT32 method)
{
  struct xadMasterBase *xadMasterBase = zd->xadMasterBase;
  struct SzNode *n;
  xadUINT32 left, size;
  SRes res = SZ_OK;

  if(!(n = (struct SzNode *) xadAllocVec(XADM sizeof(struct SzNode),
  XADMEMF_PUBLIC|XADMEMF_CLEAR)))
  {
    zd->errcode = XADERR_NOMEMORY;
    return;
  }
  n->zd = zd;
  switch(method)
  {
  case ZIPM_DEFLATE64: n->big = 1; n->u.inf.type = -1; break;
  case ZIPM_LZMA:
    LzmaDec_Construct(&n->u.lzma.d);
    n->u.lzma.xad = xadMasterBase;
    res = ziplzmastart(n);
    break;
  case ZIPM_BZIP2:
    if(!(n->u.bz.base = initmem(xadMasterBase)))
      res = SZ_ERROR_MEM;
    n->u.bz.s.bzalloc = bzalloc;
    n->u.bz.s.bzfree = bzfree;
    n->u.bz.s.opaque = n->u.bz.base;
    break;
  }

  for(left = zd->ucsize; left && res == SZ_OK && !zd->errcode; left -= size)
  {
    size = left < ZIPWSIZE ? left : ZIPWSIZE;
    switch(method)
    {
    case ZIPM_DEFLATE64: res = inflate(n, zd->Slide, size); break;
    case ZIPM_BZIP2:     res = bunzip(n, zd->Slide, size); break;
    default:             res = unlzma(n, zd->Slide, size); break;
    }
    if(res == SZ_OK)
      Zipflush(zd, size);
  }

  if(res != SZ_OK && !zd->errcode)
    zd->errcode = res == SZ_ERROR_MEM ? XADERR_NOMEMORY
    : res == SZ_ERROR_UNSUPPORTED ? XADERR_DATAFORMAT : XADERR_ILLEGALDATA;

  if(method == ZIPM_LZMA && n->u.lzma.alloc.Alloc)
    LzmaDec_Free(&n->u.lzma.d, &n->u.lzma.alloc);
  else if(method == ZIPM_BZIP2)
  {
    while(n->u.bz.base)
    {
      struct mh *next = n->u.bz.base->next;
      xadFreeObjectA(XADM n->u.bz.base, 0);
      n->u.bz.base = next;
    }
  }
  xadFreeObjectA(XADM n, 0);
}

/**************************************************************************************************/

XADUNARCHIVE(Zip)
{
  xadINT32 err = 0;
  xadUINT32 crc = (xadUINT32) ~0;
  struct xadFileInfo *fi;

  fi = ai->xai_CurFile;

  if(ZIPPI(fi)->PrivFlags & ZIPPRIVFLAG_TOOBIG)
    return XADERR_NOTSUPPORTED; /* 4 GB or more */
  else if(ZIPPI(fi)->CompressionMethod == ZIPM_STORED && !(fi->xfi_Flags & XADFIF_CRYPTED))
    err = xadHookTagAccess(XADM XADAC_COPY, fi->xfi_Size, 0, ai, XAD_GETCRC32, &crc, TAG_DONE);
  else if(ZIPPI(fi)->CompressionMethod == ZIPM_COPY) /* crc is automatically 0 */
    err = xadHookAccess(XADM XADAC_COPY, fi->xfi_Size, 0, ai);
  else
  {
    struct ZipData *zd;

    if((zd = (struct ZipData *) xadAllocVec(XADM
    sizeof(struct ZipData), XADMEMF_PUBLIC)))
    {
      memset(zd, 0, (xadUINT8 *) zd->Pool - (xadUINT8 *) zd);
      zd->CRC = crc;
      zd->Password = ai->xai_Password;
      zd->insize = zd->csize = fi->xfi_CrunchSize;
      zd->ucsize = fi->xfi_Size;
      zd->Flags = ZIPPI(fi)->Flags;
      zd->xadMasterBase = xadMasterBase;
      zd->ai = ai;
      zd->inpos = zd->inend = zd->inbuf+ZIPWSIZE;

      if(ZIPPI(fi)->AESStrength)
        err = Zipaesstart(zd, ZIPPI(fi)->AESStrength);
      else if(ZIPPI(fi)->CompressionMethod == ZIPM_AES)
        err = XADERR_DATAFORMAT; /* its extra field is missing */
      else if(zd->Flags & (1<<0))
        err = CheckZipPWD(zd, xadMasterBase, (zd->Flags & (1<<3) ?
        ZIPPI(fi)->Date>>8 : ZIPPI(fi)->CRC32>>24) & 0xFF);

      if(!err)
      {
        switch(ZIPPI(fi)->CompressionMethod)
        {
        case ZIPM_DEFLATED:
          if(Zipinflate(zd) && !zd->errcode)
            err = XADERR_ILLEGALDATA;
          break;
        case ZIPM_SHRUNK:
          Zipunshrink(zd); break;
        case ZIPM_IMPLODED:
          Zipexplode(zd); break;
        case ZIPM_REDUCED1: case ZIPM_REDUCED2: case ZIPM_REDUCED3: case ZIPM_REDUCED4:
          Zipunreduce(zd, ZIPPI(fi)->CompressionMethod); break;
        case ZIPM_DEFLATE64: case ZIPM_BZIP2: case ZIPM_LZMA:
          Zipnode(zd, ZIPPI(fi)->CompressionMethod); break;
        case ZIPM_STORED: /* for crypted files! */
          {
            xadUINT32 i, w = 0;
            for(i = zd->ucsize; i && !zd->errcode; --i)
            {
              xadINT32 c;

              if((c = Zipgetbyte(zd)) == -1)
              {
                if(!zd->errcode)
                  zd->errcode = XADERR_INPUT;
                break;
              }
              zd->Slide[w++] = c;
              if(w >= ZIPWSIZE)
              {
                Zipflush(zd, w);
                w = 0;
              }
            }
            if(w && !zd->errcode)
              Zipflush(zd, w);
          }
          break;
        default:
          err = XADERR_DATAFORMAT;
          break;
        }
      }
      if(!err)
        err = zd->errcode;
      if(zd->AES)
      {
        if(!err)
          err = Zipaescheck(zd);
        xadFreeObjectA(XADM zd->AES, 0);
      }
      crc = zd->CRC;

      xadFreeObjectA(XADM zd,0);
    }
    else
      err = XADERR_NOMEMORY;
  }

  if(!err && ~crc != ZIPPI(fi)->CRC32 && !(ZIPPI(fi)->PrivFlags
  & ZIPPRIVFLAG_NOCRC))
    err = XADERR_CHECKSUM;
  return err;
}

XADFREE(Zip)
{
  struct xadFileInfo *fi, *fi2;

  for(fi = ai->xai_FileInfo; fi; fi = fi2)
  {
    fi2 = fi->xfi_Next;
    if(ZIPPI(fi)->PrivFlags & ZIPPRIVFLAG_OWNCOMMENT)
      xadFreeObjectA(XADM fi->xfi_Comment, 0);
    if(fi->xfi_Flags & XADFIF_XADSTRFILENAME)
      xadFreeObjectA(XADM fi->xfi_FileName, 0);
    xadFreeObjectA(XADM fi, 0);
  }
  ai->xai_FileInfo = 0;
}

/**************************************************************************************************/

static const xadUINT8 WinZipTXT[] = "WinZip(R) Self-Extractor";
#define WinZipTXTSize   24

XADRECOGDATA(WinZip)
{
  xadUINT32 i, j;

  if(size < WinZipTXTSize+2 || data[0] != 0x4D || data[1] != 0x5A)
    return 0;

  for(i = 0; i < size-WinZipTXTSize; ++i)
  {
    j = 0;
    while(j < WinZipTXTSize && data[j] == WinZipTXT[j])
      ++j;
    if(j == WinZipTXTSize)
      return 1;
    ++data;
  }
  return 0;
}

XADGETINFO(WinZip)
{
  xadINT32 err, i;
  xadSTRPTR b;

  if((b = (xadSTRPTR) xadAllocVec(XADM 10240, XADMEMF_ANY)))
  {
    if(!(err = xadHookAccess(XADM XADAC_INPUTSEEK, ai->xai_InSize-10240, 0, ai)))
    {
      if(!(err = xadHookAccess(XADM XADAC_READ, 10240, b, ai)))
      {
        for(i = 10240-22; i; --i)
        {
          if(b[i] == 'P' && b[i+1] == 'K' && b[i+2] == 5 && b[i+3] == 6)
          {
            if(!(err = xadHookAccess(XADM XADAC_INPUTSEEK,
            EndGetI32(((struct ZipEnd *) (b+i+4))->CentralOffset)-ai->xai_InPos+4, 0, ai)))
            {
              if(!(err = xadHookAccess(XADM XADAC_READ, sizeof(struct ZipCentral), b, ai)))
              {
                if(!(err = xadHookAccess(XADM XADAC_INPUTSEEK,
                EndGetI32(((struct ZipCentral *) b)->LocHeaderOffset)-ai->xai_InPos, 0, ai)))
                  err = Zip_GetInfo(ai, xadMasterBase);
              }
            }
            break;
          }
        }
      }
    }
    xadFreeObjectA(XADM b, 0);
  }
  else
    err = XADERR_NOMEMORY;

  return err;
}

/**************************************************************************************************/

XADRECOGDATA(ZipEXE)
{
  xadUINT32 i;

  if(size < 11 || data[0] != 0x4D || data[1] != 0x5A)
    return 0;

  data += 2;
  for(i = 2; i < size-9; ++i)
  {
    if(data[0] == 'P' && data[1] == 'K' && data[2] == 3 && data[3] == 4 &&
    data[4] >= 10 && data[4] < 64 && !data[9])
      return 1;
    ++data;
  }
  return 0;
}

XADGETINFO(ZipEXE)
{
  xadUINT32 lastpos = 0;
  xadINT32 err;

  if(!(err = ZIPScanNext(&lastpos, ai, xadMasterBase)))
    err = Zip_GetInfo(ai, xadMasterBase);

  return err;
}

/**************************************************************************************************/

XADRECOGDATA(GZip)
{
  if(data[0] == 0x1F && (((data[1] == 0x8B || data[1] == 0x9E) && data[2] == 8) ||
  data[1] == 0xA1)) /* BSD-compress variant */
    return 1;
  return 0;
}

struct GZipHeader {
  xadUINT8 ID[2];
  xadUINT8 Method;
  xadUINT8 Flags;
  xadUINT8 Time[4];
  xadUINT8 ExtraFlags;
  xadUINT8 OS;
};

struct GZipBuf {
  xadINT32 err;
  xadUINT8 pos;
  xadUINT8 size;
  xadUINT8 buf[255];
};

struct GZipEndData {
  xadUINT8 CRC[4];
  xadUINT8 OutSize[4];
};

#define GZIPF_ASCII             (1<<0)
#define GZIPF_CONTINUATION      (1<<1)
#define GZIPF_EXTRA             (1<<2)
#define GZIPF_FILENAME          (1<<3)
#define GZIPF_COMMENT           (1<<4)
#define GZIPF_ENCRYPTED         (1<<5)

static xadUINT8 GZipGetByte(struct GZipBuf *gb, struct xadMasterBase *xadMasterBase, struct xadArchiveInfo *ai)
{
  xadUINT8 res = 0;
  xadUINT32 size;

  if(!gb->err)
  {
    if(gb->pos == gb->size)
    {
      if((size = ai->xai_InSize-ai->xai_InPos) > 255)
        size = 255;
      gb->size = size;
      gb->pos = 0;
      gb->err = size ? xadHookAccess(XADM XADAC_READ, size, gb->buf, ai) : XADERR_INPUT;
    }
    if(!gb->err)
      res = gb->buf[gb->pos++];
  }
  return res;
}

XADGETINFO(GZip)
{
  xadINT32 err, a, fsize = 0, csize = 0;
  struct gzData {
    struct GZipHeader gh;
    struct GZipBuf gb;
    struct GZipEndData ge;
    xadUINT8 FileName[256];
    xadUINT8 Comment[256];
  } *gz;

  if(!(gz = (struct gzData *) xadAllocVec(XADM sizeof(struct gzData),
  XADMEMF_CLEAR)))
    return XADERR_NOMEMORY;

  gz->gb.pos = gz->gb.size = 255;
  gz->gb.err = 0;

  if(!(err = xadHookAccess(XADM XADAC_READ, sizeof(struct GZipHeader), &gz->gh, ai)))
  {
    if(EndGetM16(gz->gh.ID) != 0x1FA1)
    {
      if(gz->gh.Flags & GZIPF_CONTINUATION)
      {
        GZipGetByte(&gz->gb, xadMasterBase, ai);
        GZipGetByte(&gz->gb, xadMasterBase, ai);
      }
      if(gz->gh.Flags & GZIPF_EXTRA)
      {
        a = GZipGetByte(&gz->gb, xadMasterBase, ai) << 8;
        a += GZipGetByte(&gz->gb, xadMasterBase, ai);
        while(a--)
          GZipGetByte(&gz->gb, xadMasterBase, ai);
      }
      if(gz->gh.Flags & GZIPF_FILENAME)
      {
        while((a = GZipGetByte(&gz->gb, xadMasterBase, ai)))
        {
          if(fsize < 255)
            gz->FileName[fsize++] = a;
        }
        if(fsize)
          gz->FileName[fsize++] = 0;
      }
      if(gz->gh.Flags & GZIPF_COMMENT)
      {
        while((a = GZipGetByte(&gz->gb, xadMasterBase, ai)))
        {
          if(csize < 255)
            gz->Comment[csize++] = a;
        }
        if(csize)
          gz->Comment[csize++] = 0;
      }
      a = ai->xai_InPos - gz->gb.size + gz->gb.pos;
    }
    else
      a = 2;

    err = gz->gb.err;
    if(!err && !(err = xadHookAccess(XADM XADAC_INPUTSEEK, ai->xai_InSize-8-ai->xai_InPos, 0, ai)))
    {
      if(!(err = xadHookAccess(XADM XADAC_READ, 8, &gz->ge, ai)))
      {
        struct xadFileInfo *fi;

        if((fi = (struct xadFileInfo *) xadAllocObject(XADM XADOBJ_FILEINFO,
        fsize ? XAD_OBJNAMESIZE : TAG_IGNORE, fsize, XAD_OBJPRIVINFOSIZE, sizeof(struct ZipPrivate),
        csize ? XAD_OBJCOMMENTSIZE : TAG_IGNORE, csize, TAG_DONE)))
        {
          xadConvertDates(XADM XAD_DATEUNIX, EndGetI32(gz->gh.Time), XAD_GETDATEXADDATE,
          &fi->xfi_Date, TAG_DONE);
          fi->xfi_Size = EndGetI32(gz->ge.OutSize);
          fi->xfi_CrunchSize = ai->xai_InSize-a-8;
          if(fsize)
            xadCopyMem(XADM gz->FileName, fi->xfi_FileName, (xadUINT32) fsize);
          else
          {
            fi->xfi_Flags |= XADFIF_NOFILENAME|XADFIF_XADSTRFILENAME;
            fi->xfi_FileName = xadGetDefaultName(XADM XAD_ARCHIVEINFO, ai,
            XAD_EXTENSION, ".gz",
            XAD_EXTENSION, ".tgz;.tar",
            XAD_EXTENSION, ".z",
            XAD_EXTENSION, ".adz;.adf",
            XAD_EXTENSION, ".tcx",
            XAD_EXTENSION, ".tzx",
            TAG_DONE);
          }
          if(csize)
            xadCopyMem(XADM gz->Comment, fi->xfi_Comment, (xadUINT32) csize);

          ZIPPI(fi)->CRC32 = EndGetI32(gz->ge.CRC);
          ZIPPI(fi)->CompressionMethod = ZIPM_DEFLATED;
          if(gz->gh.Flags & GZIPF_ENCRYPTED)
          {
            ZIPPI(fi)->Flags = (1<<0);
            fi->xfi_Flags |= XADFIF_CRYPTED;
            ai->xai_Flags |= XADAIF_CRYPTED;
          }
          fi->xfi_DataPos = a;
          fi->xfi_Flags |= XADFIF_SEEKDATAPOS|XADFIF_EXTRACTONBUILD;
          err = xadAddFileEntryA(XADM fi, ai, 0);
        }
        else
          err = XADERR_NOMEMORY;
      }
    }
  }

  xadFreeObjectA(XADM gz, 0);

  return err;
}

/**************************************************************************************************/

XADRECOGDATA(GZipSFX)
{
  xadUINT32 i;

  if(size < 5)
    return 0;
  if(size > 5000)
    size = 5000;

  if(data[0] == '#' && data[1] == '!')
  {
    for(i = 2; i < size-3; ++i)
    {
      if(data[i] == 0x1F && (data[i+1] == 0x8B || data[i+1] == 0x9E) && data[i+2] == 8)
        return 1;
    }
  }
  return 0;
}

XADGETINFO(GZipSFX)
{
  xadUINT32 i = 0;
  xadINT32 err, found = 0;
  xadSTRPTR buf;
  xadUINT32 bufsize, fsize, spos = 0;

  fsize = ai->xai_InSize;

  if((bufsize = 5000) > fsize)
    bufsize = fsize;

  if(!(buf = xadAllocVec(XADM bufsize, XADMEMF_PUBLIC)))
    return XADERR_NOMEMORY;

  if(!(err = xadHookAccess(XADM XADAC_READ, bufsize-spos, buf+spos, ai)))
  {
    for(i = 0; i < bufsize - 2 && !found; ++i)
    {
      if(buf[i] == 0x1F && ((xadUINT8)buf[i+1] == 0x8B || (xadUINT8)buf[i+1] == 0x9E) && buf[i+2] == 8)
        found = 1;
    }
  }
  xadFreeObjectA(XADM buf, 0);

  if(found)
  {
    if(!(err = xadHookAccess(XADM XADAC_INPUTSEEK, i-1-bufsize, 0, ai)))
      err = GZip_GetInfo(ai, xadMasterBase);
  }

  return err;
}

/**************************************************************************************************/

XADCLIENT(GZipSFX) {
  XADNEXTCLIENT,
  XADCLIENT_VERSION,
  XADMASTERVERSION,
  GZIPSFX_VERSION,
  GZIPSFX_REVISION,
  5000,
  XADCF_FILEARCHIVER|XADCF_FREEFILEINFO|XADCF_FREEXADSTRINGS|XADCF_NOCHECKSIZE,
  XADCID_GZIPSFX,
  "GZip SFX",
  XADRECOGDATAP(GZipSFX),
  XADGETINFOP(GZipSFX),
  XADUNARCHIVEP(Zip),
  0
};

XADCLIENT(GZip) {
  (struct xadClient *) &GZipSFX_Client,
  XADCLIENT_VERSION,
  XADMASTERVERSION,
  GZIP_VERSION,
  GZIP_REVISION,
  3,
  XADCF_FILEARCHIVER|XADCF_FREEFILEINFO|XADCF_FREEXADSTRINGS,
  XADCID_GZIP,
  "GZip",
  XADRECOGDATAP(GZip),
  XADGETINFOP(GZip),
  XADUNARCHIVEP(Zip),
  0
};

XADCLIENT(ZipEXE) {
  (struct xadClient *) &GZip_Client,
  XADCLIENT_VERSION,
  XADMASTERVERSION,
  ZIPEXE_VERSION,
  ZIPEXE_REVISION,
  0x10000,
  XADCF_FILEARCHIVER|XADCF_NOCHECKSIZE,
  XADCID_ZIPEXE,
  "Zip MS-EXE",
  XADRECOGDATAP(ZipEXE),
  XADGETINFOP(ZipEXE),
  XADUNARCHIVEP(Zip),
  XADFREEP(Zip)
};

XADCLIENT(WinZip) {
  (struct xadClient *) &ZipEXE_Client,
  XADCLIENT_VERSION,
  XADMASTERVERSION,
  WINZIP_VERSION,
  WINZIP_REVISION,
  20480,
  XADCF_FILEARCHIVER|XADCF_NOCHECKSIZE,
  XADCID_WINZIPEXE,
  "WinZip MS-EXE",
  XADRECOGDATAP(WinZip),
  XADGETINFOP(WinZip),
  XADUNARCHIVEP(Zip),
  XADFREEP(Zip)
};

XADFIRSTCLIENT(Zip) {
  (struct xadClient *) &WinZip_Client,
  XADCLIENT_VERSION,
  XADMASTERVERSION,
  ZIP_VERSION,
  ZIP_REVISION,
  8,
  XADCF_FILEARCHIVER,
  XADCID_ZIP,
  "Zip",
  XADRECOGDATAP(Zip),
  XADGETINFOP(Zip),
  XADUNARCHIVEP(Zip),
  XADFREEP(Zip)
};

#undef XADNEXTCLIENT
#define XADNEXTCLIENT XADNEXTCLIENTNAME(Zip)

#endif /* XADMASTER_ZIP_C */
