# Memory

## Where the source comes from

- Upstream: https://github.com/Hagbard-Celin/xadmaster_Amiga_68k, commit
  7d30564 (14 December 2026, TestBuild 6). Its author takes no pull requests.
- The history here is filtered (Willem, 22 December 2026): `testfiles/` and
  `support/` are removed from every commit and tag. They held other people's
  programs, archives and documents with unclear terms, and mail samples with
  private names and addresses. All 18 commits keep author, dates and message,
  and the other files are identical, but the commit ids differ from upstream.
- So upstream fixes are taken over one by one (cherry-pick or patch), never
  merged. Never push a ref from an unfiltered clone to this repository.

## Decisions (plan of 22 December 2026)

- Delivery as its own module in ApolloSoftware.
- RAR: a new client on the current unRAR source. 7z: on the LZMA SDK.
- ISO9660 is rewritten; the other 16 clients without source stay as the
  freeware binaries.
- LhA, LZX, Zip (with gzip), Tar and bzip2 are inside the library again, as in
  12.1. Upstream had moved them to LIBS:xad.

## Facts

- The upstream `xadGetFilename` tested the character mask with `& 3` instead
  of `& 7`.
- libnix `stricmp`/`strnicmp` use a global UtilityBase that a library never
  opens, and `sprintf` pulls in stdio. `apollo/runtime.c` has replacements.
- The XPK developer headers are not in ApolloCrossDev and may not go into this
  repository (non-commercial licence). They come from Aminet, see README.
  Without them XPK-packed data is refused (`XAD_NO_XPK`). R10 does not ship
  `xpkmaster.library`.
- `make` does not rebuild when only flags change: use another `OUT`.
- GCC merged the decryption path of Zip into the byte reader, so every input
  byte saved and restored eight registers. Keep rare paths in a function of
  their own that is not inlined.
- `xadUnDisk` waits for a key on unknown data: give scripts `<NIL:`.
- Zip borrows the mask table of DMS when `XADMASTERFILE` is defined, and AMPK
  borrows two tables the same way. With DMS in its own file the borrowed table
  is silently all zeros. Check this for every client that is built in or out.
- Test 13 on a V4 without touching the disk: put it in a drawer in RAM: and
  place that drawer first in the LIBS: assign, then `avail flush`. A program
  with a `libs` drawer beside it loads from there first.
- A test on DEV sees no crash by itself: its crash catcher is off. Use the
  build with `EXTRA=-DXAD_GUARD OUT=build-guard`, which writes overwrites and
  blocks still in use to `RAM:xadguard.log`. Never ship it.
- A good archive says nothing about a decoder on damaged data: the CAB fault
  was as old as the client.
- C++ in a client works without startup code (trial on a V4: constructors,
  exceptions through two functions, `bad_alloc`; about 150 KB of runtime). The
  heads of the linker lists `.list___CTOR_LIST__` and others, normally in
  ncrt0.o, must be defined; then call `__init_eh()` and `__initcpp()`.
- GCC 6.5's exception tables: an object file's table can start at an address
  that is 2 past a multiple of 4, and then a size in it is wrong. The first
  `throw` through such a function ends in `abort()`. It depends on code size
  and also hits libstdc++ itself. `fix_eh()` in `unrar/xad/client.c` repairs
  the tables before `__init_eh()`.
- libnix's `wmemcpy()` copies 2 bytes per `wchar_t`, which has 4: half of every
  copied `std::wstring` is garbage. `unrar/xad/runtime.c` has its own.
- Own `malloc()` and `free()`: build that file with `-fno-builtin`, or GCC
  assumes `free()` changes none of your variables. `while(list) free(...)`
  then never ends.
- When the last user of the C++ code is gone, deregister the tables of
  `__init_eh()` too, or the next user registers them twice.
- `PASSWORD password` on a command line: ReadArgs takes the second word as the
  keyword again. Put the value in quotes.
- Compare times only within one session on the V4: the same 12.1 library took
  18 to 30 s for the same zip on one day.
- Long match copies, a sorted table build for LZX and a faster `xadCopyMem`
  were measured and gave nothing; do not try them again without a new reason.
- `apollo/sha256.s` uses no E registers: only ApolloOS always saves them.
- ISO9660 names: Rock Ridge, else Joliet, else ISO9660. Characters outside
  Latin-1 become `_`; when that makes two names in a drawer the same, the next
  one gets `~2`, `~3` before the last dot. Dates stay as recorded, without a
  time-zone conversion.
- The Amiga field AS: four protection bytes as in dos.library, then a comment
  whose length byte counts itself (as CDVDFS in ApolloOS reads it).
- A client's GetInfo that ends early must say so: return the error, or set
  `XADAIF_FILECORRUPT` and `xai_LastError`. A list alone looks complete.
