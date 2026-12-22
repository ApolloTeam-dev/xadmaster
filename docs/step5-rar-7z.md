# Step 5: new RAR and 7z clients

State of 22 December 2026: tested on a V4 (UniCorn, ApolloOS R10), from RAM:.
Both are separate files for `LIBS:xad`.

| Client | Source | Licence | Replaces |
|---|---|---|---|
| `7z`, 75 KB | LZMA SDK 26.06, client in `clients/7z.c` | SDK public domain | `7z` 2.8 of DOpus Ultimate 1.4; 12.1 itself has none |
| `RAR`, 297 KB | UnRAR 7.3.3, client in `unrar/xad/` | UnRAR licence, `unrar/license.txt` | `RAR` 1.7 of 12.1, 2.5 of DOpus Ultimate 1.4 |

The UnRAR source may not be used to develop a RAR (WinRAR) compatible
archiver. Its folder has its own client header and runtime, and nothing under
GPL or LGPL is linked into `RAR`.

## Result on the V4

| | 7z | RAR |
|---|---|---|
| Good archives | 28 of 28 right | all right, checked against 7-Zip on a Mac or the checksums in the archive |
| Damaged archives | 240, no crash or hang | 240, no crash or hang |
| Solid, encrypted, encrypted names, several volumes | yes | yes |

- RAR was tested with packed RAR 3, 4 and 5 archives, and with stored files in
  the RAR 2 format. The code for packed RAR 1.4 to 2.x is in, but not tested:
  there was no such archive.
- `RAR` 1.7 of 12.1 opened none of the RAR 3 and 5 archives tried.
- The modules in DOpus Ultimate 1.4, with library 12.1: `RAR` 2.5 opens RAR 3
  and 4, but no encrypted ones and no RAR 5 ("Processed nothing", without an
  error). `7z` 2.8 opens no encrypted archives and gave 2 errors in the PPMd
  archive that the new one unpacks.
- A RAR 5 dictionary is never made larger than the files that use it need. An
  archive that asks for 4 GB and holds 16 KB unpacks. When memory is short
  there is an error.
- Both have a stack of their own, so a caller with 4 KB is enough.

| Time in seconds | old: `7z` 2.8, `RAR` 2.5 | 13 | 7zz 26.06 (68040 build) |
|---|---|---|---|
| 7z, 2033 files, 22 MB | 44.3 | 22.5 to 24.8 | 23.1 |
| RAR 3, LZ, 19 MB | 6.0 | 2.6 | 2.9 |
| RAR 3, PPMd, 230 MB | 93.1 | 50.1 | 52.3 |

Slow: PPMd in 7z (9 s for 0.6 MB), and opening an encrypted 7z (about 8 s,
because the format derives the key with 524288 rounds of SHA-256). An
encrypted RAR takes 2 to 5 s for the same reason.

## How it behaves

- Archives in several parts: `xadUnFileM part1 part2 ... DEST=drawer`. The
  normal `xadUnFile` takes one file.
- A symbolic link comes out as a small file with the name it points at. A
  hard link in a RAR comes out as a full copy.
- Characters that the Amiga character set does not have become `_`.
- An archive that is cut off gives the files that are still whole.
- Not supported: self-extracting archives (.exe), files over 4 GB.
