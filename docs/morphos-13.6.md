# MorphOS 13.6 compared with this source

Compared: the core of the MorphOS xadmaster.library 13.6 source with
`libxad/portable/` here, without the clients. Differences that only serve
MorphOS (ELF clients, MOSSYS:, PosixDateStamp) are left out.

| Change in MorphOS | File | Status here |
|---|---|---|
| An external client replaces a built-in one only when its version is newer. Without it any file in LIBS:xad wins, however old | clientfunc.c | taken |
| The scan for clients checks the segment size; a segment under 16 bytes made it read far past the end | amiga/libinit.c | taken |
| Slashes at the start of a file name and double slashes are removed, and `:` becomes `_`, so an archive cannot write outside the chosen drawer (SYS:, parent drawer, APIPE:) | clientfunc.c | worth taking; needs a decision, because it changes the names programs see |
| The clients xfd-xad 1.0 and Tar 1.10 are refused as known faulty | clientfunc.c | worth taking |
| Clients load at the first OpenLibrary, under a semaphore, instead of in the library's init | amiga/libinit.c | look at in the speed step |
| Zstd client | clients/ | later, with the clients |

MorphOS 13.6 still has the `& 3` mask fault in `xadGetFilename` that is
fixed here.
