/*  ISO9660 file system client for XAD.
    Rock Ridge (with the Amiga field AS) and Joliet names, images with sectors
    of 2048 bytes and raw ones of 2352 bytes.

    XAD library system for archive handling
    Copyright (C) 2026 Apollo Team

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

/* Written from ECMA-119, the Joliet specification, SUSP 1.12 and RRIP 1.12.
   Every number in the image is checked before it is used. Order of the names:
   Rock Ridge, Joliet, ISO9660. */

#include "xadClient.h"

#ifndef XADMASTERVERSION
  #define XADMASTERVERSION      13
#endif

XADCLIENTVERSTR("ISO9660 2.0 (22.12.2026)")

#define ISO_VERSION     2
#define ISO_REVISION    0

#define SECTOR          2048
#define MAXNAME         1024    /* one name, a link or a comment */
#define MAXPATH         4000    /* path and name */
#define MAXCONT         32      /* continuation areas of one entry */

/* offsets in a directory record; numbers are there in both byte orders */
#define DR_LEN          0
#define DR_EXTATTR      1
#define DR_EXTENT       2
#define DR_SIZE         10
#define DR_DATE         18
#define DR_FLAGS        25
#define DR_UNIT         26
#define DR_GAP          27
#define DR_NAMELEN      32
#define DR_NAME         33

#define DRF_DIR         2
#define DRF_ASSOC       4       /* the resource fork of a Mac file */
#define DRF_MORE        128     /* one more part of this file follows */

/* what can't be unpacked, in struct IsoFile */
#define ISO_TOOBIG      1       /* 4 GB or more */
#define ISO_UNKNOWN     2       /* interleaved, in pieces or compressed */

struct IsoFile {
  xadUINT32 sector;
  xadUINT32 problem;
};

struct IsoDir {
  struct IsoDir      *next;
  struct xadFileInfo *fi;       /* 0: root */
  xadUINT32          sector;
  xadUINT32          size;
};

struct Text {
  xadUINT32 len;
  xadUINT8  s[MAXNAME];
};

struct Iso {
  struct xadMasterBase  *xadMasterBase;
  struct xadArchiveInfo *ai;
  xadUINT32 stride;             /* bytes per sector in the image */
  xadUINT32 offset;             /* of the data in them */
  xadUINT32 sectors;            /* of the image */
  xadUINT32 joliet;
  xadINT32  rock;               /* skipped bytes, -1: no Rock Ridge */
  struct IsoDir *first, *last;
  struct xadFileInfo *lastfi;   /* added last, */
  struct xadFileInfo *before;   /* and the last one before this directory */
  xadUINT8  *seen;              /* one bit per sector: directory read */

  /* of the entry */
  struct Text name, link, comment;
  xadUINT32 hasas, prot;        /* Amiga protection bits */
  xadUINT32 hasmode, mode, uid, gid;
  xadUINT32 child;              /* sector of a moved directory */
  xadUINT32 moved, islink, packed;
  xadUINT32 rootpart;           /* the link starts with a / */
  xadUINT32 lossy;              /* the name has characters we don't have */
  const xadUINT8 *date;         /* 7 bytes, or 17 characters */
  xadUINT8  datebuf[17], longdate;

  xadUINT8  dir[SECTOR];
  xadUINT8  cont[SECTOR];
};

#define ISOPI(ai)       ((struct Iso *) (ai)->xai_PrivateClient)
#define FILEPI(fi)      ((struct IsoFile *) (fi)->xfi_PrivateInfo)

static xadERROR readsector(struct Iso *d, xadUINT32 sector, xadUINT8 *buf)
{
  struct xadMasterBase *xadMasterBase = d->xadMasterBase;
  struct xadArchiveInfo *ai = d->ai;
  xadUINT32 pos;
  xadERROR err = XADERR_OK;

  if(sector >= d->sectors)
    return XADERR_ILLEGALDATA;
  pos = sector * d->stride + d->offset;
  if(pos != ai->xai_InPos)
    err = xadHookAccess(XADM XADAC_INPUTSEEK, pos - ai->xai_InPos, 0, ai);
  if(!err)
    err = xadHookAccess(XADM XADAC_READ, SECTOR, buf, ai);
  return err;
}

static void addtext(struct Text *t, const xadUINT8 *s, xadUINT32 len)
{
  if(len > MAXNAME - t->len)
    len = MAXNAME - t->len;
  memcpy(t->s + t->len, s, len);
  t->len += len;
}

/* The Latin-1 character for one of Unicode, 0 when there is none */
static xadUINT32 latin1(xadUINT32 c)
{
  if(c == 0x2018 || c == 0x2019) /* quotes and dashes of word processors */
    return '\'';
  if(c == 0x2013 || c == 0x2014)
    return '-';
  return c > 0xFF ? 0 : c;
}

/* Names from newer systems are UTF-8. When all of it is valid it becomes
   Latin-1; else it is Latin-1 already. Returns 1 when characters are lost. */
static xadUINT32 fromutf8(struct Text *t)
{
  xadUINT32 i, j, k, n, c, lossy = 0;

  for(k = 0; k < 2; ++k) /* first only look */
  {
    for(i = j = 0; i < t->len; ++j)
    {
      c = t->s[i++];
      if(c >= 0x80)
      {
        if(c >= 0xC2 && c < 0xE0)      { n = 1; c &= 0x1F; }
        else if(c >= 0xE0 && c < 0xF0) { n = 2; c &= 0x0F; }
        else if(c >= 0xF0 && c < 0xF5) { n = 3; c &= 0x07; }
        else
          return 0;
        while(n--)
        {
          if(i >= t->len || (t->s[i] & 0xC0) != 0x80)
            return 0;
          c = (c << 6) | (t->s[i++] & 0x3F);
        }
        /* the Mac writes an accent as a character of its own */
        if(c >= 0x300 && c < 0x370 && j)
        {
          static const xadUINT8 comb[] = "AEIOUaeiouNnCcYyAOao";
          static const xadUINT8 mark[5][21] = {
            "\xC0\xC8\xCC\xD2\xD9\xE0\xE8\xEC\xF2\xF9",         /* grave */
            "\xC1\xC9\xCD\xD3\xDA\xE1\xE9\xED\xF3\xFA\0\0\0\0\xDD\xFD",
            "\xC2\xCA\xCE\xD4\xDB\xE2\xEA\xEE\xF4\xFB",         /* circumflex */
            "\xC3\0\0\xD5\0\xE3\0\0\xF5\0\xD1\xF1",             /* tilde */
            "\xC4\xCB\xCF\xD6\xDC\xE4\xEB\xEF\xF6\xFC\0\0\0\0\0\xFF"
          };
          xadUINT32 m = c == 0x308 ? 4 : c < 0x304 ? c - 0x300 : 5, p;

          if(k)
          {
            for(p = 0; comb[p] && comb[p] != t->s[j-1]; ++p)
              ;
            if(comb[p])
            {
              if(m < 5 && mark[m][p])
                t->s[j-1] = mark[m][p];
              else if(c == 0x30A && (comb[p] == 'A' || comb[p] == 'a'))
                t->s[j-1] = comb[p] == 'A' ? 0xC5 : 0xE5;
              else if(c == 0x327 && (comb[p] == 'C' || comb[p] == 'c'))
                t->s[j-1] = comb[p] == 'C' ? 0xC7 : 0xE7;
            }
          }
          --j;
          continue;
        }
        if(c && !(c = latin1(c)))
        {
          c = '_';
          lossy = 1;
        }
      }
      if(k)
        t->s[j] = c;
    }
  }
  t->len = j;
  return lossy;
}

/* The system use fields of one record: SUSP and Rock Ridge */
static xadERROR rockridge(struct Iso *d, const xadUINT8 *p, xadUINT32 len)
{
  xadUINT32 sector = 0, off = 0, size = 0, conts = 0, l, i, linkopen = 0;

  for(;;)
  {
    while(len >= 4 && (l = p[2]) >= 4 && l <= len)
    {
      switch((p[0] << 8) | p[1])
      {
      case ('C'<<8)|'E':
        if(l >= 28)
        {
          sector = EndGetI32(p+4); off = EndGetI32(p+12); size = EndGetI32(p+20);
        }
        break;
      case ('S'<<8)|'T': len = l; break;
      case ('N'<<8)|'M':
        if(l > 5 && !(p[4] & 6)) /* else "." or ".." */
          addtext(&d->name, p+5, l-5);
        break;
      case ('P'<<8)|'X':
        if(l >= 36)
        {
          d->mode = EndGetI32(p+4);
          d->uid = EndGetI32(p+20);
          d->gid = EndGetI32(p+28);
          d->hasmode = 1;
        }
        break;
      case ('S'<<8)|'L':
        d->islink = 1;
        for(i = 5; i + 2 <= l && i + 2 + p[i+1] <= l; i += 2 + p[i+1])
        {
          if(d->link.len && !linkopen && !d->rootpart)
            addtext(&d->link, (const xadUINT8 *) "/", 1);
          d->rootpart = 0;
          if(p[i] & 8)
          {
            addtext(&d->link, (const xadUINT8 *) "/", 1);
            d->rootpart = 1;
          }
          else if(p[i] & 4)
            addtext(&d->link, (const xadUINT8 *) "..", 2);
          else if(p[i] & 2)
            addtext(&d->link, (const xadUINT8 *) ".", 1);
          else
            addtext(&d->link, p+i+2, p[i+1]);
          linkopen = p[i] & 1;
        }
        break;
      case ('C'<<8)|'L':
        if(l >= 12)
          d->child = EndGetI32(p+4);
        break;
      case ('R'<<8)|'E': d->moved = 1; break;
      case ('Z'<<8)|'F': d->packed = 1; break;
      case ('T'<<8)|'F':
        if(l > 5)
        {
          xadUINT32 one = p[4] & 0x80 ? 17 : 7, at = 5;

          if((p[4] & 3) == 3) /* made, then changed: that one is wanted */
            at += one;
          if((p[4] & 3) && at + one <= l)
          {
            memcpy(d->datebuf, p+at, one);
            d->date = d->datebuf;
            d->longdate = one == 17;
          }
        }
        break;
      case ('A'<<8)|'S': /* Amiga: protection bits and a comment */
        if(l > 5)
        {
          i = 5;
          if((p[4] & 1) && i + 4 <= l)
          {
            d->prot = EndGetM32(p+i);
            d->hasas = 1;
            i += 4;
          }
          if((p[4] & 2) && i < l && p[i] && i + p[i] <= l)
            addtext(&d->comment, p+i+1, p[i]-1);
        }
        break;
      }
      p += l;
      len -= l;
    }

    if(!size)
      return XADERR_OK;
    if(++conts > MAXCONT || off >= SECTOR || size > SECTOR - off)
      return XADERR_ILLEGALDATA;
    {
      xadERROR err = readsector(d, sector, d->cont);
      if(err)
        return err;
    }
    p = d->cont + off;
    len = size;
    size = 0;
  }
}

static xadUINT32 number(const xadUINT8 *s, xadUINT32 n)
{
  xadUINT32 v = 0;

  while(n--)
  {
    if(*s < '0' || *s > '9')
      return 0;
    v = v * 10 + *s++ - '0';
  }
  return v;
}

/* The time as it was where the image was made: the offset to GMT is there,
   but the Amiga's own time zone is often not set. */
static void setdate(struct Iso *d, struct xadFileInfo *fi)
{
  struct xadMasterBase *xadMasterBase = d->xadMasterBase;
  const xadUINT8 *p = d->date;
  struct xadDate x;

  memset(&x, 0, sizeof(x));
  if(d->longdate)
  {
    x.xd_Year = number(p, 4); x.xd_Month = number(p+4, 2);
    x.xd_Day = number(p+6, 2); x.xd_Hour = number(p+8, 2);
    x.xd_Minute = number(p+10, 2); x.xd_Second = number(p+12, 2);
    x.xd_Micros = number(p+14, 2) * 10000;
  }
  else
  {
    x.xd_Year = 1900 + p[0]; x.xd_Month = p[1]; x.xd_Day = p[2];
    x.xd_Hour = p[3]; x.xd_Minute = p[4]; x.xd_Second = p[5];
  }
  if(x.xd_Year < 1900 || x.xd_Month < 1 || x.xd_Month > 12 || x.xd_Day < 1
  || x.xd_Day > 31 || x.xd_Hour > 23 || x.xd_Minute > 59 || x.xd_Second > 59
  || xadConvertDates(XADM XAD_DATEXADDATE, (xadUINT32) &x, XAD_GETDATEXADDATE,
  (xadUINT32) &fi->xfi_Date, TAG_DONE))
    fi->xfi_Flags |= XADFIF_NODATE;
}

/* The name of a record into d->name, when Rock Ridge gave none */
static void isoname(struct Iso *d, const xadUINT8 *r)
{
  const xadUINT8 *s = r + DR_NAME;
  xadUINT8 *t = d->name.s;
  xadUINT32 i, n = r[DR_NAMELEN], c;

  if(d->joliet)
  {
    for(i = 0; i + 1 < n; i += 2)
    {
      c = (s[i] << 8) | s[i+1];
      if(c && !(c = latin1(c)))
      {
        c = '_';
        d->lossy = 1;
      }
      *t++ = c;
    }
  }
  else
  {
    memcpy(t, s, n);
    t += n;
  }
  n = t - d->name.s;
  if(!(r[DR_FLAGS] & DRF_DIR))
  {
    for(i = n; i > 1 && d->name.s[i-1] >= '0' && d->name.s[i-1] <= '9'; --i)
      ;
    if(i > 1 && i < n && d->name.s[i-1] == ';') /* the version */
      n = i - 1;
    if(n > 1 && !d->joliet && d->name.s[n-1] == '.')
      --n;
  }
  d->name.len = n;
}

/* Two names that differ only in characters we don't have would be one file:
   the next ones get a number, before the last dot. */
static void uniquename(struct Iso *d, xadUINT32 plen)
{
  struct xadFileInfo *fi;
  struct Text *t = &d->name;
  xadUINT32 num = 0, alike, same, dot, i, v, tlen;
  xadUINT8 tail[32], digits[12];

  for(dot = t->len; dot && t->s[dot-1] != '.'; --dot)
    ;
  dot = dot > 1 && t->len - dot < sizeof(tail) ? dot - 1 : t->len;
  tlen = t->len - dot;
  if(t->len + sizeof(digits) > MAXNAME)
    return;
  memcpy(tail, t->s + dot, tlen);
  for(;;)
  {
    alike = same = 0;
    for(fi = d->before ? d->before->xfi_Next : d->ai->xai_FileInfo; fi;
    fi = fi->xfi_Next)
    {
      const xadUINT8 *s = (const xadUINT8 *) fi->xfi_FileName + plen;

      for(i = 0; i < t->len && s[i] == t->s[i]; ++i)
        ;
      if(i >= dot)
        ++alike;
      if(i == t->len && !s[i])
        same = 1;
    }
    if(!same)
      return;
    num = num ? num + 1 : alike + 1; /* at once past those in use */
    t->len = dot;
    t->s[t->len++] = '~';
    for(i = 0, v = num; v; v /= 10)
      digits[i++] = '0' + v % 10;
    while(i)
      t->s[t->len++] = digits[--i];
    memcpy(t->s + t->len, tail, tlen);
    t->len += tlen;
  }
}

static xadERROR addentry(struct Iso *d, struct IsoDir *dir, const xadUINT8 *r,
struct xadFileInfo **part)
{
  struct xadMasterBase *xadMasterBase = d->xadMasterBase;
  struct xadFileInfo *fi;
  xadUINT32 flags = r[DR_FLAGS], sector = EndGetI32(r+DR_EXTENT) + r[DR_EXTATTR],
  size = EndGetI32(r+DR_SIZE), n, plen = 0, i;
  xadUINT8 *s;
  xadERROR err = XADERR_OK;

  if(*part) /* one more part of the last file: it must follow the others */
  {
    struct IsoFile *f = FILEPI(*part);

    if(sector != f->sector + (*part)->xfi_Size / SECTOR
    || (*part)->xfi_Size % SECTOR)
      f->problem |= ISO_UNKNOWN;
    if(size > 0xFFFFFFFF - (*part)->xfi_Size)
    {
      f->problem |= ISO_TOOBIG;
      (*part)->xfi_Size = 0xFFFFFFFF & ~(SECTOR-1);
    }
    else
      (*part)->xfi_Size += size;
    (*part)->xfi_CrunchSize = (*part)->xfi_Size;
    if(!(flags & DRF_MORE))
      *part = 0;
    return XADERR_OK;
  }

  d->name.len = d->link.len = d->comment.len = 0;
  d->hasas = d->hasmode = d->child = d->moved = d->islink = d->packed = 0;
  d->rootpart = d->longdate = d->lossy = 0;
  d->date = r + DR_DATE;
  if(d->rock >= 0)
  {
    n = DR_NAME + r[DR_NAMELEN];
    n += (n & 1) + d->rock;
    if(n < r[DR_LEN])
      err = rockridge(d, r + n, r[DR_LEN] - n);
    if(err)
    {
      d->ai->xai_Flags |= XADAIF_FILECORRUPT;
      d->ai->xai_LastError = err;
      err = XADERR_OK;
    }
    if(d->moved) /* it is listed where it belongs, with CL */
      return XADERR_OK;
    d->lossy = fromutf8(&d->name);
    fromutf8(&d->link);
    if(d->child)
      flags |= DRF_DIR;
  }
  if(!d->name.len)
    isoname(d, r);
  if(!d->name.len)
    return XADERR_OK;
  for(i = 0; i < d->name.len; ++i)
  {
    if(!d->name.s[i] || d->name.s[i] == '/' || d->name.s[i] == ':')
      d->name.s[i] = '_';
  }

  if(dir->fi)
    plen = strlen(dir->fi->xfi_FileName) + 1;
  if(d->lossy)
    uniquename(d, plen);
  if(plen + d->name.len > MAXPATH)
    return XADERR_ILLEGALDATA;
  n = plen + d->name.len + 1;
  if(!(fi = (struct xadFileInfo *) xadAllocObject(XADM XADOBJ_FILEINFO,
  XAD_OBJPRIVINFOSIZE, sizeof(struct IsoFile), XAD_OBJNAMESIZE,
  n + (d->islink ? d->link.len + 1 : 0),
  d->comment.len ? XAD_OBJCOMMENTSIZE : TAG_IGNORE, d->comment.len + 1,
  TAG_DONE)))
    return XADERR_NOMEMORY;

  s = (xadUINT8 *) fi->xfi_FileName;
  if(plen)
  {
    memcpy(s, dir->fi->xfi_FileName, plen - 1);
    s[plen-1] = '/';
  }
  memcpy(s + plen, d->name.s, d->name.len);
  s[n-1] = 0;
  if(d->islink)
  {
    fi->xfi_LinkName = (xadSTRPTR) s + n;
    memcpy(s + n, d->link.s, d->link.len);
    s[n + d->link.len] = 0;
    fi->xfi_Flags |= XADFIF_LINK;
    flags &= ~DRF_DIR;
    size = 0;
  }
  if(d->comment.len)
  {
    memcpy(fi->xfi_Comment, d->comment.s, d->comment.len);
    ((xadUINT8 *) fi->xfi_Comment)[d->comment.len] = 0;
  }
  setdate(d, fi);

  if(d->hasmode)
  {
    fi->xfi_OwnerUID = d->uid;
    fi->xfi_OwnerGID = d->gid;
    fi->xfi_UnixProtect = d->mode;
    fi->xfi_Flags |= XADFIF_UNIXPROTECTION;
    xadConvertProtection(XADM XAD_PROTUNIX, d->mode, XAD_GETPROTAMIGA,
    (xadUINT32) &fi->xfi_Protection, TAG_DONE);
  }
  if(d->hasas)
    fi->xfi_Protection = d->prot;

  FILEPI(fi)->sector = sector;
  if(flags & DRF_DIR)
  {
    struct IsoDir *nd;

    fi->xfi_Flags |= XADFIF_DIRECTORY;
    if(!(nd = (struct IsoDir *) xadAllocVec(XADM sizeof(struct IsoDir),
    XADMEMF_ANY)))
      err = XADERR_NOMEMORY;
    else
    {
      nd->next = 0;
      nd->fi = fi;
      nd->sector = d->child ? d->child : sector;
      nd->size = d->child ? 0 : size; /* 0: its first record knows it */
      d->last->next = nd;
      d->last = nd;
    }
  }
  else
  {
    fi->xfi_Size = fi->xfi_CrunchSize = size;
    if(r[DR_UNIT] || r[DR_GAP] || d->packed)
      FILEPI(fi)->problem = ISO_UNKNOWN;
    if(flags & DRF_MORE)
      *part = fi;
  }

  /* after an error too: then the list has it, and it is freed with that */
  {
    xadERROR e = xadAddFileEntry(XADM fi, d->ai, TAG_DONE);

    d->lastfi = fi;
    return err ? err : e;
  }
}

static xadERROR readdir(struct Iso *d, struct IsoDir *dir)
{
  xadUINT32 sector = dir->sector, left = dir->size, pos, len, first = 1;
  struct xadFileInfo *part = 0;
  xadERROR err, bad = XADERR_OK;

  d->before = d->lastfi;
  do
  {
    /* a directory that is read twice would go on for ever */
    if(sector >= d->sectors || (d->seen[sector >> 3] & (1 << (sector & 7))))
      return XADERR_ILLEGALDATA;
    d->seen[sector >> 3] |= 1 << (sector & 7);
    if((err = readsector(d, sector++, d->dir)))
      return err;
    if(first && !left)
    {
      if(d->dir[DR_LEN] < DR_NAME + 1 || d->dir[DR_NAMELEN] != 1
      || d->dir[DR_NAME])
        return XADERR_ILLEGALDATA;
      left = EndGetI32(d->dir + DR_SIZE);
    }
    first = 0;

    for(pos = 0; pos < SECTOR && (len = d->dir[pos]); pos += len)
    {
      const xadUINT8 *r = d->dir + pos;

      if(len < DR_NAME + 1 || len > SECTOR - pos || !r[DR_NAMELEN]
      || DR_NAME + r[DR_NAMELEN] > len)
      {
        bad = XADERR_ILLEGALDATA; /* go on in the next sector */
        break;
      }
      if((r[DR_NAMELEN] == 1 && r[DR_NAME] <= 1) || (r[DR_FLAGS] & DRF_ASSOC))
        continue; /* the directory itself and the one above it */
      if((err = addentry(d, dir, r, &part)))
      {
        if(err != XADERR_ILLEGALDATA)
          return err;
        bad = err;
      }
    }
    left = left > SECTOR ? left - SECTOR : 0;
  } while(left);

  return bad;
}

/* Rock Ridge is there when the first record of the root has the field SP */
static xadERROR findrock(struct Iso *d, xadUINT32 sector)
{
  xadUINT32 len, pos;
  const xadUINT8 *p;
  xadERROR err;

  d->rock = -1;
  if((err = readsector(d, sector, d->dir)))
    return err;
  len = d->dir[DR_LEN];
  if(len >= DR_NAME + 1 && d->dir[DR_NAMELEN] == 1)
  {
    /* 14 bytes further on an XA disc */
    for(pos = 34; pos <= 48; pos += 14)
    {
      p = d->dir + pos;
      if(pos + 7 <= len && p[0] == 'S' && p[1] == 'P' && p[2] >= 7
      && p[4] == 0xBE && p[5] == 0xEF)
      {
        d->rock = p[6];
        break;
      }
    }
  }
  if(d->rock >= 0)
  {
    /* SP says only that there are fields. Look for names in this sector. */
    for(pos = 0; pos < SECTOR && (len = d->dir[pos]) >= DR_NAME + 1
    && len <= SECTOR - pos; pos += len)
    {
      p = d->dir + pos;
      if(p[DR_NAMELEN] == 1 && p[DR_NAME] <= 1)
        continue;
      d->name.len = d->link.len = d->comment.len = d->hasmode = d->hasas = 0;
      sector = DR_NAME + p[DR_NAMELEN];
      sector += (sector & 1) + d->rock;
      if(sector < len && !rockridge(d, p + sector, len - sector)
      && (d->name.len || d->hasmode || d->hasas))
        return XADERR_OK;
    }
    d->rock = -1;
  }
  return XADERR_OK;
}

XADGETINFO(ISO9660)
{
  static const xadUINT8 sync[12] = {0,255,255,255,255,255,255,255,255,255,255,0};
  struct Iso *d;
  struct IsoDir *dir;
  xadERROR err = XADERR_FILESYSTEM, e;
  xadUINT32 i, root = 0, size = 0, jroot = 0, jsize = 0;

  if(ai->xai_InSize < 18*SECTOR)
    return XADERR_FILESYSTEM;
  if(!(d = (struct Iso *) xadAllocVec(XADM sizeof(struct Iso), XADMEMF_CLEAR)))
    return XADERR_NOMEMORY;
  ai->xai_PrivateClient = d;
  d->xadMasterBase = xadMasterBase;
  d->ai = ai;
  d->stride = SECTOR;
  d->sectors = 1;
  if(!(e = readsector(d, 0, d->dir)))
  {
    if(!memcmp(d->dir, sync, 12))
    {
      d->stride = 2352;
      d->offset = d->dir[15] == 2 ? 24 : 16; /* mode 2 has a header more */
    }
    d->sectors = ai->xai_InSize / d->stride;

    for(i = 16; i < 16+64 && !(e = readsector(d, i, d->dir)); ++i)
    {
      const xadUINT8 *p = d->dir;

      if(memcmp(p+1, "CD001", 5) || p[0] == 255)
        break;
      if(p[0] == 1 && !root)
      {
        if(EndGetI16(p+128) != SECTOR) /* size of a block */
          break;
        root = EndGetI32(p+156+DR_EXTENT);
        size = EndGetI32(p+156+DR_SIZE);
      }
      else if(p[0] == 2 && !jroot && p[88] == '%' && p[89] == '/'
      && (p[90] == '@' || p[90] == 'C' || p[90] == 'E'))
      {
        jroot = EndGetI32(p+156+DR_EXTENT);
        jsize = EndGetI32(p+156+DR_SIZE);
      }
    }
    if(root)
    {
      err = findrock(d, root);
      if(d->rock < 0 && jroot)
      {
        d->joliet = 1;
        root = jroot;
        size = jsize;
        err = XADERR_OK;
      }
    }
  }

  if(!err)
  {
    if(!(d->seen = (xadUINT8 *) xadAllocVec(XADM (d->sectors >> 3) + 1,
    XADMEMF_CLEAR)) || !(d->first = d->last = (struct IsoDir *) xadAllocVec(XADM
    sizeof(struct IsoDir), XADMEMF_CLEAR)))
      err = XADERR_NOMEMORY;
    else
    {
      d->first->sector = root;
      d->first->size = size;
    }
    while(!err && (dir = d->first))
    {
      if((e = readdir(d, dir)))
      {
        if(e == XADERR_NOMEMORY || e == XADERR_BREAK)
          err = e;
        else /* the other directories can be good */
        {
          ai->xai_Flags |= XADAIF_FILECORRUPT;
          ai->xai_LastError = e;
        }
      }
      d->first = dir->next;
      xadFreeObjectA(XADM dir, 0);
    }
  }
  while((dir = d->first))
  {
    d->first = dir->next;
    xadFreeObjectA(XADM dir, 0);
  }
  if(d->seen)
    xadFreeObjectA(XADM d->seen, 0);
  d->seen = 0;
  if(err && !ai->xai_FileInfo)
  {
    xadFreeObjectA(XADM d, 0);
    ai->xai_PrivateClient = 0;
  }
  return err; /* no part of a list: the caller could not see that */
}

XADUNARCHIVE(ISO9660)
{
  struct Iso *d = ISOPI(ai);
  struct IsoFile *f = FILEPI(ai->xai_CurFile);
  xadUINT32 left = ai->xai_CurFile->xfi_Size, sector = f->sector, n, pos;
  xadERROR err = XADERR_OK;

  if(f->problem)
    return f->problem & ISO_TOOBIG ? XADERR_NOTSUPPORTED : XADERR_DATAFORMAT;
  if(!left)
    return XADERR_OK;
  if(sector >= d->sectors || (left - 1) / SECTOR >= d->sectors - sector)
    return XADERR_INPUT;
  while(left && !err)
  {
    pos = sector * d->stride + d->offset;
    n = left;
    if(d->stride != SECTOR && n > SECTOR)
      n = SECTOR;
    else if(n > 0x40000000) /* the hook has a signed size */
      n = 0x40000000;
    if(pos != ai->xai_InPos)
      err = xadHookAccess(XADM XADAC_INPUTSEEK, pos - ai->xai_InPos, 0, ai);
    if(!err)
      err = xadHookAccess(XADM XADAC_COPY, n, 0, ai);
    left -= n;
    sector += (n + SECTOR-1) / SECTOR;
  }
  return err;
}

XADFREE(ISO9660)
{
  if(ai->xai_PrivateClient)
    xadFreeObjectA(XADM ai->xai_PrivateClient, 0);
  ai->xai_PrivateClient = 0;
}

XADFIRSTCLIENT(ISO9660) {
  XADNEXTCLIENT,
  XADCLIENT_VERSION,
  XADMASTERVERSION,
  ISO_VERSION,
  ISO_REVISION,
  0,
  XADCF_FILESYSTEM|XADCF_FREEFILEINFO,
  0,
  "ISO 9660 CDFS",
  NULL,
  XADGETINFOP(ISO9660),
  XADUNARCHIVEP(ISO9660),
  XADFREEP(ISO9660)
};
