# Step 7: more zip methods, ISO9660

## What is new

- Zip: LZMA (14), bzip2 (12), Deflate64 (9); WinZip AES (AE-1 and AE-2, 128,
  192 and 256 bits) with the authentication code checked; ZIP64 headers, with
  "not supported" for a file of 4 GB or more.
- Zip: names in UTF-8, by flag bit 11 or Info-ZIP's field 0x7075 (only when its
  CRC fits the normal name), converted as in the 7z and RAR clients.
- Zip: the Mac's own programs write UTF-8 without saying so. A name without the
  flag counts as UTF-8 when it has bytes from 0x80 up, all of it is valid UTF-8
  and every character is one of Latin-1. All other names are handled as in 12.1.
- Accents that are characters of their own (`a` + U+0308, as the Mac writes
  them) are joined to the letter, in `xadConvertName()` and so for zip, 7z, RAR
  and all other clients that use it (`portable/compose.h`).
- ISO9660: new module with source, in place of the one without: Rock Ridge with
  the Amiga field AS, Joliet, raw images with 2352 bytes per sector.
- Two old writes past a buffer repaired, found by reading: `xadUnFile` with a
  destination over 511 characters or `NOABS` and a long path, and the Amiga
  file system client with images that do not start at cylinder 0.

## Tested on a V4

2026-12-23, core 12900, ROM of ApolloOS 9.9.6-dev, everything in RAM:, the build
with all of the above.

| What | Result |
|---|---|
| 45 good archives: new methods, passwords, ZIP64, names | contents and names right; a wrong checksum and a file over 4 GB give an error, as they should |
| of these, names: marked, field 0x7075, made on a Mac (zip, ditto, Finder style, 7z) | right |
| 12 names in Latin-1, CP437 or beyond Latin-1, without the flag | as before |
| 186 damaged zip archives | no crash, no hang |
| 12 good images | all read; a name of 204 characters can't be made in RAM: |
| 112 damaged images, one run | no crash, no hang |
| all of these with the guard library | no write past an allocation, no memory lost |
| earlier sets, 226 good archives | as with 13.2, but `own-bzip2.zip` and `own-lzma.zip` now unpack |
| earlier sets, 1270 damaged archives, guard library | no crash, no hang; one write past an allocation, the known one below |

Times in seconds, middle one of three, all in one session, xadUnFile of the
same version:

| Archive | 12.1 | 13.2 | new |
|---|---|---|---|
| L3 set, zip | 22.5 | 11.1 | 11.2 |
| L3 set, lha | 36.4 | 12.4 | 12.5 |
| L3 set, lzx | 12.9 | 9.8 | 9.9 |
| L3 set, 7z | - | 22.6 | 22.9 |
| small zip, 8 files | 0.36 | 0.19 | 0.19 |
| ISO image, 161 files | 0.73 | 0.57 | 0.53 |

The first session (2026-12-22, ROM 9.9.10-beta) was cut short by four crashes in
the ROM's CIA and timer interrupt code. With the 9.9.6-dev ROM the same sets, and
all the others, ran for 50 minutes without one. A read-through of the library
had found nothing that touches interrupts or timers.

The known one: the damaged BinHex file `head-up-lzw.sit.hqx` makes a client write
253 bytes past a 9-byte block, most likely `ASCII`, which has no source. It was
the same with 13.2, and 12.1 stops the V4 on this file (`step3-clients.md`). It
is still open.

Not covered: a RAR archive with separate accents, and the clients without source.
