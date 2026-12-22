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

## Tested on a V4 (2026-12-22, core 12900, ApolloOS R9.9.10-beta)

| What | Result |
|---|---|
| 37 good zip archives | all contents right; a wrong checksum and a file over 4 GB give an error |
| wrong or no password, 4 archives | an error, no file left except the empty one |
| 186 damaged zip archives | no crash, no hang |
| 12 good images | all read; a name of 204 characters can't be made in RAM: |
| old ISO9660 module, same images | same contents; no raw images, UTF-8 names not converted, times 5 or 6 hours off, never ends on an image with a directory loop |

This was before the UTF-8 names and the two repairs above.

The V4 crashed or hung four times during that half hour, once before the new
library was loaded. The three reports on the serial port are inside the ROM's
CIA and timer interrupt code. A read-through of the library, the clients used
and xadUnFile found nothing that touches interrupts or timers, no unbalanced
Forbid(), no use of registers that the system does not save, and no write past
a buffer that these tests could reach. So there is no sign against xadmaster,
but reading alone does not rule it out: the LIBS:xad modules without source and
some rare decoders were not read.

## Still to be tested on a V4

- The build with UTF-8 names: `names-flag.zip`, `names-7075.zip`,
  `names-old.zip` (the last one also with 12.1), `names-guess.zip`, the
  `mac-names` archives made with zip, ditto and 7zz, and the 37 archives again.
- The 112 damaged images as one run (two runs were cut short by crashes after
  78 and 105).
- All of these with the guard library, which reports writes past allocations.
- The earlier sets with this build: 226 good and 1270 damaged archives.
- Times of 12.1, 13.2 and this build in one session.
