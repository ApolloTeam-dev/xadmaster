# What xadmaster 12.1 does, and version 13 against it

Measured on 22 December 2026 on an Apollo V4 (core 12900, ApolloOS
R9.9.9-beta, exec 51.3). 12.1 is the shipped library with its files in
LIBS:xad. Version 13 is this repository at commit 181d406 (126,100 bytes, no
speed work yet), loaded from RAM: through the LIBS: assign, with the same
files in LIBS:xad. `xadUnFile` unpacked every archive to RAM:, and the
contents were compared by SHA-256 with files unpacked by other tools on a
Mac. Ten archives have no such reference; for those only 12.1 and 13 are
compared.

## 54 archives

| Kind | 12.1 | 13 |
|---|---|---|
| Zip: stored, Deflate, encrypted, odd names (9) | all right | same |
| Zip with bzip2 or LZMA inside (2) | 7 of 8 files fail with an error | same |
| Damaged Zip (1) | error for the damaged file, the other 7 right | same |
| gzip (2), bzip2 (4), bzip (2) | all right | same |
| tar.bz2 and tbz2 (2) | unpacks to the .tar | same |
| tar (5) | contents all right; a long name in pax format is cut at 100 characters and gets the file mode stuck to it | same |
| cpio (2) | all right, names start with `./` | same |
| LZX (1) | right | same |
| LhA (2) | spaces in names become `_`; files that then have the same name overwrite each other (3 of 5 and 41 of 43 files left) | all files, names right |
| RAR 3/4 and RAR 5 (9) | none opens | same |
| 7z (3) | not recognised | same |
| rpm, umx, wad, PackDir (2), hqx, MakeSFX, TNEF (2), Wrapster (no reference) | unpack; Wrapster gives one error | same |

Same means: the same files, contents, dates, protection bits, return code and
messages. That holds for 52 of the 54; the other two are the LhA archives.

## Speed

2033 files, 17 MB, unpacked from RAM: to RAM:, three runs, median.

| Format | 12.1 | 13 | Difference |
|---|---|---|---|
| Zip | 18.18 s | 20.22 s | 11% more |
| LhA | 33.80 s | 29.93 s | 11% less |
| LZX | 10.81 s | 10.47 s | 3% less |

The runs differ by about 1% at most. First OpenLibrary with the library not
in memory, median of three: 64 ms with 12.1, 50 ms with 13. With the library
in memory: 0.08 ms for both.

## Programs

| Program | 12.1 | 13 |
|---|---|---|
| ArcOpen, Zip | unpacks, DOpusUltimate opens | same, and shows the drawer |
| DOpusUltimate 1.2: open an archive, unpack it all (LhA, LZX, Zip, tar) | right, except LhA names with spaces | all right |

## Not tested

- Disk archives (DMS and the like) and the disk functions.
- XPK-packed data: version 13 refuses it (no XPK developer headers).
- Adding files to archives in DOpusUltimate.
