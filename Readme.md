# xadmaster 13 for the Apollo V4

xadmaster.library unpacks archives and disk images for other programs. This
repository brings it to ApolloOS on the Apollo V4 (68080), built with GCC.
Progress: [ROADMAP.md](ROADMAP.md). It is a test version, not a release.

## Building

Needs ApolloCrossDev with GCC-6.50-Dev.

    make -C apollo

This gives, in `apollo/build/`:

| Drawer | Contents |
|---|---|
| `xadmaster.library` | the library, with Zip, gzip, LhA, LZX, Tar and bzip2 inside |
| `xad/` | 30 clients for LIBS:xad, RAR and 7z among them. HA, MS-TNEF, TR-DOS, ar and bzip are GPL and stay separate files |
| `C/` | xadUnFile, xadUnFileM (archives in several parts), xadUnDisk, xadUnTar, xadList, xadLibInfo |

### With XPK

Some disk archives hold data packed with XPK. Reading those needs the XPK
developer headers at build time. They are not in this repository, because their
licence allows only non-commercial distribution. Get `xpk_Develop.lha` from
Aminet (`util/pack/xpk_Develop.lha`), unpack it, and build with

    make -C apollo OUT=build-xpk XPK=-I<path>/xpk_Develop/Include/C

Use another `OUT` than for a build without XPK: a change of flags does not
rebuild files by itself. On the V4 such a build also needs
`xpkmaster.library` in LIBS:, which ApolloOS R10 does not ship. Without the
headers everything else works, and XPK-packed data gives an error.

### Licences of RAR and 7z

`RAR` is made from the UnRAR source of Alexander Roshal, in
`libxad/amiga/source/unrar`, with its own licence in `license.txt` there. It
may be used to handle RAR archives without limitations free of charge, but not
to develop a RAR (WinRAR) compatible archiver or to re-create the RAR
compression algorithm, which is proprietary. Nothing under LGPL or GPL is
linked into it. `7z` uses the LZMA SDK of Igor Pavlov, which is public domain.
The library itself uses two files of that SDK, `LzmaDec.c` and `Aes.c`, for zip
archives with LZMA or AES. Public domain code may be part of a library under
the LGPL; the library as a whole stays LGPL. SHA-1 for zip is our own code
(`zipaes.h`), not that of UnRAR.

### Test archives

`apollo/tests/mktests.py OUTDIR` writes 45 archives and disk images for 20
clients with a checksum for everything that must come out, and damaged copies
of them.

## About the source

The text below is from the Amiga source this repository started from
(<https://github.com/Hagbard-Celin/xadmaster_Amiga_68k>).

Firstly, I'm not the right person to maintain this. The mathematics of compression is way over my head.
This version exists only because of my personal need. And the fact that I would feel bad about myself if I sat on a working version, and did not share it.
And my only criteria for success is that it compiles/runs, and does not fill my serial-log with muForce/PatchWork hits.

Except making most clients external, to avoid the main library getting un-practically big(in my opinion) for m68k,
the only changes I've done are the absolute minimum required to get it compiling/working on m68k Amiga again, and some trivial bug fixes.

The goal of this project is to get a working v12.0 for m68k, but few updates are imported from the only active upstream I could find(MorphOS).

Except bug-fixes trivial enough for me to understand them, any updates beyond upstream are out of scope for this project. For this reason pull-requests are disabled.

Compiled with sas/c, no GCC needed.

The relevant files for compiling are:
"libxad/portable/amiga/SMakeFile"
"libxad/amiga/source/clients/SMakeFile"

See also "libxad/needed_assigns"

All copyrights belongs to the authors, see respective files for info.

The binary release contains only the xadmaster.library for 68000-68060 and the clients that goes Libs:xad.
Anything else that might be needed can be collected from the official xadmaster v12.1a release on Aminet.

-Hagbard Celine
