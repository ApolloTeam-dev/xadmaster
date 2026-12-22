/* RAR client: reads the headers and unpacks the files with the UnRAR code.
   It also holds the replacements of the UnRAR files that deal with the
   operating system: file, errhnd, volume, system and cmddata.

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

#include "../rar.hpp"
#include <libraries/xadmaster.h>
#include <utility/tagitem.h>
#include <proto/xadmaster.h>
#include "xadrar.h"

/* The one of the C++ library prints with stdio, and brings all of it in. */
namespace __gnu_cxx { void __verbose_terminate_handler() {abort();} }

struct XadError { long code; };

static void Fail(long code)
{
  XadError e={code};
  throw e;
}

/* ------------------------------------------- the file UnRAR works with */

/* One call of the client. A hook of the caller can open another archive in
   the middle of it: RarWork() puts the old one back. */
struct XadIO
{
  struct xadArchiveInfo *ai;
  struct xadMasterBase *xad;
  std::vector<uint> *vol;       /* start of every volume, and the end */
};
XadIO *CurIO;
bool NameIsRaw;
ErrorHandler ErrHandler;

#define XADBASE struct xadMasterBase *xadMasterBase=CurIO->xad

static void XadRead(uint pos,void *data,uint size)
{
  XADBASE;
  struct xadArchiveInfo *ai=CurIO->ai;
  long err=0;
  if (pos!=ai->xai_InPos)
    err=xadHookAccess(XADAC_INPUTSEEK,pos-ai->xai_InPos,0,ai);
  if (!err)
    err=xadHookAccess(XADAC_READ,size,data,ai);
  if (err)
    Fail(err);
}

/* hFile is the number of the volume, with 1 more. */
File::File()
{
  hFile=FILE_BAD_HANDLE;
  CurFilePos=0;
  HandleType=FILE_HANDLENORMAL;
  ErrorType=FILE_SUCCESS;
  OpenShared=false;
}
File::~File() {}
bool File::Open(const std::wstring &Name,uint Mode) {return false;}
bool File::Close() {hFile=FILE_BAD_HANDLE;CurFilePos=0;return true;}
bool File::IsDevice() {return false;}
int64 File::Tell() {return CurFilePos;}

int64 File::FileLength()
{
  return hFile==FILE_BAD_HANDLE ? 0:(*CurIO->vol)[hFile]-(*CurIO->vol)[hFile-1];
}

void File::Seek(int64 Offset,int Method)
{
  if (Method==SEEK_CUR)
    Offset+=CurFilePos;
  else
    if (Method==SEEK_END)
      Offset+=FileLength();
  CurFilePos=Offset<0 ? 0:Offset; // Beyond the end nothing is read.
}

int File::Read(void *Data,size_t Size)
{
  int64 Left=FileLength()-CurFilePos;
  if (Left<=0)
    return 0;
  if ((int64)Size>Left)
    Size=(size_t)Left;
  if (Size>0)
    XadRead((*CurIO->vol)[hFile-1]+(uint)CurFilePos,Data,Size);
  CurFilePos+=Size;
  return (int)Size;
}

byte File::GetByte()
{
  byte b=0;
  Read(&b,1);
  return b;
}

bool File::Write(const void *Data,size_t Size)
{
  XADBASE;
  if (Size>0)
  {
    long err=xadHookAccess(XADAC_WRITE,Size,(void *)Data,CurIO->ai);
    if (err)
      Fail(err);
  }
  return true;
}

/* ------------------------------------------------ errors and settings */

ErrorHandler::ErrorHandler() {Clean();}
void ErrorHandler::Clean() {ExitCode=RARX_SUCCESS;ErrCount=0;UserBreak=false;}
void ErrorHandler::SetErrorCode(RAR_EXIT Code) {ExitCode=Code;}
void ErrorHandler::MemoryError() {throw std::bad_alloc();}
void ErrorHandler::OpenError(const std::wstring &FileName) {Fail(XADERR_NOTSUPPORTED);}
void ErrorHandler::GeneralErrMsg(const wchar *fmt,...) {}
void ErrorHandler::Exit(RAR_EXIT Code)
{
  switch(Code)
  {
    case RARX_USERBREAK: // No password.
    case RARX_BADPWD: Fail(XADERR_PASSWORD);
    case RARX_MEMORY: Fail(XADERR_NOMEMORY);
    case RARX_CRC:    Fail(XADERR_CHECKSUM);
    default:          Fail(XADERR_ILLEGALDATA);
  }
}

void Wait() {}
void CheckRuntime(uint StartTime,uint MaxTime,const std::wstring &ArcName) {}
void CheckDiskWrite(uint64 CurWrite,uint64 MaxWrite,const std::wstring &ArcName) {}

CommandData::CommandData() {Init();}
void CommandData::Init()
{
  *(RAROptions*)this={};
  RAROptions::Init();
}
void RAROptions::Init()
{
  ConvertNames=NAMES_ORIGINALCASE;
  FileSizeLess=FileSizeMore=INT64NDF;
  HashType=HASH_CRC32;
}

/* From here to the empty line: UnRAR code the client never gets to. */
void File::TOpen(const std::wstring &Name,uint Mode) {Fail(XADERR_NOTSUPPORTED);}
bool File::WOpen(const std::wstring &Name,uint Mode) {return false;}
const wchar *St(MSGID StringId) {return L"";}
void OutComment(const std::wstring &Comment) {}
bool FileExist(const std::wstring &Name) {return false;}
bool WildFileExist(const std::wstring &Name) {return false;}
FindFile::FindFile() {}
FindFile::~FindFile() {}
void FindFile::SetMask(const std::wstring &Mask) {}
bool FindFile::Next(FindData *fd,bool GetSymLink) {return false;}

void CmdExtract::UnstoreFile(ComprDataIO &DataIO,int64 DestUnpSize)
{
  std::vector<byte> Buffer(0x10000);
  while (true)
  {
    int ReadSize=DataIO.UnpRead(Buffer.data(),Buffer.size());
    if (ReadSize<=0)
      break;
    int WriteSize=ReadSize<DestUnpSize ? ReadSize:(int)DestUnpSize;
    if (WriteSize>0)
    {
      DataIO.UnpWrite(Buffer.data(),WriteSize);
      DestUnpSize-=WriteSize;
    }
  }
}

/* The next volume. All of them are in the input, one after the other. */
static void OpenVolume(Archive &Arc,uint Vol)
{
  Arc.SetHandle(Vol+1);
  Arc.FailedHeaderDecryption=false;
  if (!Arc.IsArchive(true))
    Fail(Arc.FailedHeaderDecryption ? XADERR_PASSWORD:XADERR_ILLEGALDATA);
}

bool MergeArchive(Archive &Arc,ComprDataIO *DataIO,bool ShowFileName,wchar Command)
{
  HEADER_TYPE HeaderType=Arc.GetHeaderType();
  FileHeader *hd=HeaderType==HEAD_SERVICE ? &Arc.SubHead:&Arc.FileHead;
  bool SplitHeader=(HeaderType==HEAD_FILE || HeaderType==HEAD_SERVICE) &&
                   hd->SplitAfter;
  bool PrevVolEncrypted=Arc.Encrypted;
  uint Vol=(uint)Arc.GetHandle(); // Number of the current one with 1 more.

  if (Vol+1>=CurIO->vol->size())
    return false;
  OpenVolume(Arc,Vol);
  if (Arc.Encrypted!=PrevVolEncrypted) // See the original in volume.cpp.
    Fail(XADERR_ILLEGALDATA);

  if (SplitHeader)
    Arc.SearchBlock(HeaderType);
  else
    Arc.ReadHeader();
  if (Arc.GetHeaderType()==HEAD_FILE)
    Arc.Seek(Arc.NextBlockPos-Arc.FileHead.PackSize,SEEK_SET);
  else
    if (SplitHeader && HeaderType==HEAD_FILE)
      return false;
  if (DataIO!=NULL)
  {
    if (HeaderType==HEAD_ENDARC)
      DataIO->UnpVolume=false;
    else
    {
      DataIO->UnpVolume=hd->SplitAfter;
      DataIO->SetPackedSizeToRead(hd->PackSize);
      DataIO->SetUnpackedSizeToWrite(hd->UnpSize);
    }
    DataIO->CurUnpRead=0;
    DataIO->PackedDataHash.Init(hd->FileHash.Type,1);
  }
  return true;
}

/* ------------------------------------------------------- the archive */

struct Entry
{
  uint Vol;             /* where its header is */
  int64 Pos;
  uint64 Win;           /* dictionary */
  int Same;             /* RAR 5: number of the entry with the data, or -1 */
  bool Solid;           /* needs the files before it */
  bool Packed;          /* not stored, no directory */
  std::wstring Target;  /* RAR 5: what a link points at */
};

struct Session
{
  std::vector<uint> Vol;
  std::vector<Entry> List;
  Archive Arc;
  ComprDataIO IO;
  File Out;
  Unpack *Unp;
  int Done;             /* last entry that went through Unp, or -1 */

  Session():Unp(NULL),Done(-1) {}
  ~Session() {delete Unp;}

  void Open(struct xadArchiveInfo *ai);
  void ReadList();
  void Add(std::vector<std::wstring> &Refs);
  void SetDictionaries();
  bool Extract(int i,bool Write);
  void UnArchive(int i);
};

void Session::Open(struct xadArchiveInfo *ai)
{
  /* A volume starts with a RAR signature. A part without one comes from an
     archive that was cut in pieces later: it belongs to the one before. */
  Vol.push_back(0);
  if (ai->xai_MultiVolume)
    for (uint i=1;ai->xai_MultiVolume[i];i++)
    {
      byte Mark[7];
      uint Start=ai->xai_MultiVolume[i];
      if (Start>=ai->xai_InSize || Start<=Vol.back())
        break;
      if (ai->xai_InSize-Start<sizeof(Mark))
        continue;
      XadRead(Start,Mark,sizeof(Mark));
      if (Archive::IsSignature(Mark,sizeof(Mark))!=RARFMT_NONE)
        Vol.push_back(Start);
    }
  Vol.push_back(ai->xai_InSize);

  if (ai->xai_Password!=NULL && *ai->xai_Password!=0)
  {
    std::wstring Psw;
    for (const byte *s=(const byte *)ai->xai_Password;*s!=0 && Psw.size()<MAXPASSWORD-1;s++)
      Psw.push_back(*s);
    Arc.GetCommandData()->Password.Set(Psw.c_str());
  }
  Arc.SetSilentOpen(true);
}

/* The header in Arc.FileHead becomes an entry. */
void Session::Add(std::vector<std::wstring> &Refs)
{
  XADBASE;
  struct xadArchiveInfo *ai=CurIO->ai;
  FileHeader &hd=Arc.FileHead;
  bool Rar5=Arc.Format==RARFMT50;
  Entry e;

  e.Vol=(uint)Arc.GetHandle()-1;
  e.Pos=Arc.CurBlockPos;
  e.Same=-1;
  e.Packed=!hd.Dir && hd.Method!=0 && hd.RedirType!=FSREDIR_HARDLINK &&
           hd.RedirType!=FSREDIR_FILECOPY && (!Rar5 || hd.RedirType==FSREDIR_NONE);
  e.Solid=!Rar5 && hd.UnpVer<=15 ? !List.empty() && Arc.Solid : hd.Solid;
  e.Win=hd.WinSize;
  uint64 Size=hd.UnpSize;
  std::wstring Ref;
  if (Rar5 && hd.RedirType!=FSREDIR_NONE)
    if (hd.RedirType==FSREDIR_HARDLINK || hd.RedirType==FSREDIR_FILECOPY)
      Ref=hd.RedirName;
    else
    {
      e.Target=hd.RedirName;
      Size=e.Target.size();
    }

  struct xadFileInfo *fi=(struct xadFileInfo *)xadAllocObjectA(XADOBJ_FILEINFO,0);
  if (fi==NULL)
    Fail(XADERR_NOMEMORY);
  struct TagItem Tags[6];
  int t=0;
  std::vector<byte> Name; // Raw or 16-bit Unicode.
  for (size_t i=0;i<hd.FileName.size();i++)
  {
    uint c=hd.FileName[i];
    if (!NameIsRaw)
      Name.push_back(c>0xFFFF ? 0:c>>8);
    Name.push_back(c>0xFFFF ? '_':c);
  }
  if (Name.empty())
  {
    if (!NameIsRaw)
      Name.push_back(0);
    Name.push_back('_');
  }
  Tags[t].ti_Tag=XAD_CHARACTERSET;
  Tags[t++].ti_Data=!NameIsRaw ? CHARSET_UNICODE_UCS2_BIGENDIAN :
    hd.HSType==HSYS_UNIX ? CHARSET_ISO_8859_1 : CHARSET_CODEPAGE_437;
  Tags[t].ti_Tag=XAD_STRINGSIZE;
  Tags[t++].ti_Data=NameIsRaw ? Name.size():Name.size()/2;
  Tags[t].ti_Tag=XAD_CSTRING;
  Tags[t++].ti_Data=(ULONG)Name.data();
  Tags[t].ti_Tag=TAG_DONE;
  if ((fi->xfi_FileName=xadConvertNameA(CHARSET_HOST,Tags))==NULL)
  {
    xadFreeObjectA(fi,0);
    Fail(XADERR_NOMEMORY);
  }
  fi->xfi_Flags|=XADFIF_XADSTRFILENAME;
  fi->xfi_PrivateInfo=(xadPTR)List.size();
  fi->xfi_CrunchSize=hd.PackSize>>32 ? 0xFFFFFFFF:(uint)hd.PackSize;
  fi->xfi_Size=Size>>32 ? 0xFFFFFFFF:(uint)Size;
  if (hd.UnknownUnpSize)
  {
    fi->xfi_Flags|=XADFIF_NOUNCRUNCHSIZE;
    fi->xfi_Size=fi->xfi_CrunchSize;
  }
  if (hd.Dir)
  {
    fi->xfi_Flags|=XADFIF_DIRECTORY;
    fi->xfi_Size=0;
  }
  if (hd.Encrypted)
  {
    fi->xfi_Flags|=XADFIF_CRYPTED;
    ai->xai_Flags|=XADAIF_CRYPTED;
  }

  Tags[0].ti_Tag=hd.HSType==HSYS_UNIX ? XAD_PROTUNIX:XAD_PROTMSDOS;
  Tags[0].ti_Data=hd.FileAttr & (hd.HSType==HSYS_UNIX ? 0xFFFF:0xFF);
  Tags[1].ti_Tag=XAD_GETPROTFILEINFO;
  Tags[1].ti_Data=(ULONG)fi;
  Tags[2].ti_Tag=TAG_DONE;
  // A mode without any right for the owner is no mode, and only makes
  // a file that nobody can read.
  if (hd.HSType==HSYS_WINDOWS || hd.HSType==HSYS_UNIX && (hd.FileAttr & 0700)!=0)
    xadConvertProtectionA(Tags);

  /* RAR 5 stores UTC, the older ones local time. */
  t=0;
  if (hd.mtime.IsSet())
  {
    Tags[t].ti_Tag=XAD_DATEUNIX;
    Tags[t++].ti_Data=(ULONG)hd.mtime.GetUnix();
    if (Rar5)
    {
      Tags[t].ti_Tag=XAD_MAKELOCALDATE;
      Tags[t++].ti_Data=1;
    }
  }
  else
  {
    fi->xfi_Flags|=XADFIF_NODATE;
    Tags[t].ti_Tag=XAD_DATECURRENTTIME;
    Tags[t++].ti_Data=1;
  }
  Tags[t].ti_Tag=XAD_GETDATEXADDATE;
  Tags[t++].ti_Data=(ULONG)&fi->xfi_Date;
  Tags[t].ti_Tag=TAG_DONE;
  xadConvertDatesA(Tags);

  long err=xadAddFileEntryA(fi,ai,0);
  if (err)
    Fail(err);

  if (!Ref.empty()) // The data is that of a file before this one.
    for (size_t i=0;i<Refs.size();i++)
      if (Refs[i]==Ref)
      {
        e.Same=List[i].Same>=0 ? List[i].Same:(int)i;
        break;
      }
  Refs.push_back(hd.FileName);
  List.push_back(e);
}

void Session::ReadList()
{
  std::vector<std::wstring> Refs;
  bool Split=false; // The last entry goes on in the next volume.

  for (uint v=0;v+1<Vol.size();v++)
  {
    OpenVolume(Arc,v);
    while (true)
    {
      NameIsRaw=false;
      if (Arc.ReadHeader()==0)
      {
        // At the end this is fine: old archives have no end block.
        if (!Arc.FailedHeaderDecryption && Arc.CurBlockPos!=Arc.FileLength())
          Fail(XADERR_ILLEGALDATA);
        break;
      }
      HEADER_TYPE Type=Arc.GetHeaderType();
      if (Type==HEAD_ENDARC)
        break;
      if (Type==HEAD_FILE)
      {
        if (Arc.BrokenHeader)
          Fail(XADERR_CHECKSUM);
        if (!Arc.FileHead.SplitBefore)
          Add(Refs);
        else
          if (List.empty()) // The first volume is missing.
            Fail(XADERR_INPUT);
          else
            if (Split)
            {
              struct xadFileInfo *fi=CurIO->ai->xai_FileInfo;
              while (fi->xfi_Next!=NULL)
                fi=fi->xfi_Next;
              fi->xfi_CrunchSize+=(uint)Arc.FileHead.PackSize;
            }
        Split=Arc.FileHead.SplitAfter;
      }
      Arc.SeekToNext();
    }
    if (Arc.FailedHeaderDecryption)
      Fail(XADERR_PASSWORD);
    if (Arc.BrokenHeader)
      Fail(XADERR_CHECKSUM);
  }
  if (Split) // The next volume is missing.
    Fail(XADERR_INPUT);
}

/* No distance goes back further than the start of the first file of a solid
   group, so the dictionary need not be larger than all of its files. Only for
   RAR 5: the older methods count on a power of 2, and have 4 MB at most. */
void Session::SetDictionaries()
{
  if (Arc.Format!=RARFMT50)
    return;
  struct xadFileInfo *fi=CurIO->ai->xai_FileInfo;
  size_t First=0;
  uint64 Total=0;
  for (size_t i=0;i<=List.size();i++)
  {
    if (i==List.size() || List[i].Packed && !List[i].Solid)
    {
      Total=(Total+0x1FFFF) & ~(uint64)0xFFFF;
      for (size_t j=First;j<i;j++)
        List[j].Win=Min(List[j].Win,Total);
      First=i;
      Total=0;
    }
    if (i==List.size() || fi==NULL)
      break;
    if (List[i].Packed)
      if ((fi->xfi_Flags & XADFIF_NOUNCRUNCHSIZE) || fi->xfi_Size==0xFFFFFFFF)
        Total+=(uint64)1<<40;
      else
        Total+=fi->xfi_Size;
    fi=fi->xfi_Next;
  }
}

/* Unpacks entry i. Without Write it is only there for the ones after it in a
   solid archive; then the result tells nothing. */
bool Session::Extract(int i,bool Write)
{
  Entry &e=List[i];
  FileHeader &hd=Arc.FileHead;

  if (Arc.GetHandle()!=(FileHandle)(e.Vol+1))
    OpenVolume(Arc,e.Vol);
  Arc.BrokenHeader=false;
  Arc.Seek(e.Pos,SEEK_SET);
  if (Arc.ReadHeader()==0 || Arc.GetHeaderType()!=HEAD_FILE)
    Fail(Arc.FailedHeaderDecryption ? XADERR_PASSWORD:XADERR_ILLEGALDATA);
  bool Rar5=Arc.Format==RARFMT50;
  if (hd.Method>5 || (Rar5 ? hd.UnpVer>VER_UNPACK7:hd.UnpVer<13 || hd.UnpVer>VER_UNPACK))
    Fail(XADERR_NOTSUPPORTED);
  if (Write && hd.UnpSize>>32 && !hd.UnknownUnpSize)
    Fail(XADERR_NOTSUPPORTED);

  IO.UnpVolume=hd.SplitAfter;
  IO.NextVolumeMissing=false;
  Arc.Seek(Arc.NextBlockPos-hd.PackSize,SEEK_SET);

  if (hd.Encrypted)
  {
    SecPassword &Psw=Arc.GetCommandData()->Password;
    byte PswCheck[SIZE_PSWCHECK];
    if (hd.CryptMethod==CRYPT_UNKNOWN)
      Fail(XADERR_NOTSUPPORTED);
    if (!Psw.IsSet())
      Fail(XADERR_PASSWORD);
    bool EncSet=IO.SetEncryption(false,hd.CryptMethod,&Psw,
      hd.SaltSet ? hd.Salt:NULL,hd.InitV,hd.Lg2Count,hd.HashKey,PswCheck);
    if (EncSet && hd.UsePswCheck && memcmp(hd.PswCheck,PswCheck,SIZE_PSWCHECK)!=0)
      Fail(XADERR_PASSWORD);
  }
  else
    IO.SetEncryption(false,CRYPT_NONE,NULL,NULL,NULL,0,NULL,NULL);

  IO.CurUnpRead=0;
  IO.CurUnpWrite=0;
  IO.UnpHash.Init(hd.FileHash.Type,1);
  IO.PackedDataHash.Init(hd.FileHash.Type,1);
  IO.SetPackedSizeToRead(hd.PackSize);
  IO.SetUnpackedSizeToWrite(hd.UnpSize);
  IO.SetFiles(&Arc,&Out);
  IO.SetTestMode(!Write);
  IO.SetSkipUnpCRC(!Write);
  IO.EnableShowProgress(false);

  bool Good=true;
  if (hd.Method==0)
    CmdExtract::UnstoreFile(IO,hd.UnpSize);
  else
  {
    if (Unp==NULL)
      Unp=new Unpack(&IO);
    Unp->Init(e.Win,e.Solid);
    Unp->SetDestSize(hd.UnpSize);
    Good=Unp->DoUnpack(!Rar5 && hd.UnpVer<=15 ? 15:hd.UnpVer,e.Solid);
    Done=i;
  }
  if (!Write)
    return true;
  if (IO.NextVolumeMissing)
    Fail(XADERR_INPUT);
  if (!Good || !IO.UnpHash.Cmp(&hd.FileHash,hd.UseHashKey ? hd.HashKey:NULL))
    Fail(hd.Encrypted && !hd.UsePswCheck ? XADERR_PASSWORD :
      Good ? XADERR_CHECKSUM:XADERR_ILLEGALDATA);
  if (!hd.UnknownUnpSize && IO.CurUnpWrite!=hd.UnpSize)
    Fail(XADERR_ILLEGALDATA);
  return true;
}

void Session::UnArchive(int i)
{
  if (List[i].Same>=0)
    i=List[i].Same;
  if (!List[i].Target.empty())
  {
    std::string s;
    for (size_t j=0;j<List[i].Target.size();j++)
      s.push_back((uint)List[i].Target[j]<256 ? (char)List[i].Target[j]:'_');
    Out.Write(s.data(),s.size());
    return;
  }
  int First=i;
  if (List[i].Packed && List[i].Solid)
  {
    while (First>0 && !(List[First].Packed && !List[First].Solid))
      First--;
    if (Done>=First && Done<i)
      First=Done+1;
  }
  for (;First<i;First++)
    if (List[First].Packed)
      Extract(First,false);
  Extract(i,true);
}

extern "C" void RarWork(struct RarCall *c)
{
  XadIO io,*old=CurIO;
  struct xadArchiveInfo *ai=c->ai;
  Session *s=(Session *)ai->xai_PrivateClient;

  io.ai=ai;
  io.xad=c->xad;
  io.vol=NULL;
  CurIO=&io;
  c->result=XADERR_OK;
  try
  {
    switch(c->op)
    {
      case RAR_GETINFO:
        s=new Session;
        ai->xai_PrivateClient=(xadPTR)s;
        io.vol=&s->Vol;
        s->Open(ai);
        s->ReadList();
        s->SetDictionaries();
        break;
      case RAR_UNARCHIVE:
        io.vol=&s->Vol;
        s->UnArchive((int)ai->xai_CurFile->xfi_PrivateInfo);
        break;
      case RAR_FREE:
        delete s;
        break;
    }
  }
  catch (XadError &e)       { c->result=e.code; }
  catch (std::bad_alloc &)  { c->result=XADERR_NOMEMORY; }
  catch (...)               { c->result=XADERR_ILLEGALDATA; }

  if (c->result!=XADERR_OK)
    if (c->op==RAR_UNARCHIVE) // The state of the decoder is of no use now.
    {
      delete s->Unp;
      s->Unp=NULL;
      s->Done=-1;
      s->Arc.Close();
      s->Arc.FailedHeaderDecryption=false;
    }
    else
      if (c->op==RAR_GETINFO && ai->xai_FileInfo!=NULL)
      {
        if (io.vol!=NULL)
          s->SetDictionaries();
        ai->xai_Flags|=XADAIF_FILECORRUPT;
        ai->xai_LastError=c->result;
        c->result=XADERR_OK;
      }
  CurIO=old;
}
