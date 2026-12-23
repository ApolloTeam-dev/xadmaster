# Roadmap

Every step ends with a test on a V4 and a short report.

| Step | Contents | Status |
|---|---|---|
| 1 | Repository and test set: source with history, archives with checksums, what 12.1 does with each and how fast | done, `docs/baseline-12.1.md`; disk archives and more modules added in step 3 |
| 2 | Library with GCC-6.50-Dev, no optimisation yet; known faults fixed; DOpusUltimate, ArcOpen and xadUnFile work as with 12.1 | works on a V4: 52 of 54 archives as 12.1, 2 better. |
| 3 | All clients with source, and the tools; damaged archives give an error, not a crash | done on a V4: 101 good archives as 12.1 or better, 790 damaged ones without a crash in our code; `docs/step3-clients.md` |
| 5 | New RAR and 7z clients, before the first beta | works on a V4: RAR 3 to 5 and 7z, solid, encrypted, several parts; `docs/step5-rar-7z.md` |
| 4 | First beta, 13.1, in ApolloSoftware as part of DOpusUltimate | tested on a V4 as DOpusUltimate 1.5-beta, which was withdrawn on 22 December 2026; out with DOpusUltimate 1.6-beta. 13.2, with step 6, is in 1.6.1-beta; 13.3, with step 7, is in 1.6.2-beta, published on 23 December 2026; hand test open. The way back is DOpusUltimate 1.4 and a restart |
| 6 | Speed: 30% less time than 12.1 for zip, lha and lzx | zip 43 to 56% less, lha 63 to 65%, lzx 19 to 23%; encrypted 7z opens in half the time; `docs/step6-speed.md` |
| 7 | ISO9660 rewrite; LZMA, bzip2, Deflate64 and AES in Zip | tested on a V4 (`docs/step7-zip-iso.md`) |
| 8 | Release | open |

Notes for later steps:

- Open, in DOpusUltimate: it can't ask for an archive password and opens no
  CD images yet. Both work from the Shell with xadUnFile.
- Archive names that point outside the chosen drawer are refused since 13.4,
  for DOpusUltimate 1.6.3-beta (Willem, 23 December 2026): `docs/names.md`.
- The cpio reader took only small letters in the hexadecimal header fields
  and stopped with "corrupt data" at `0000000A`; 12.1 has the same fault.
  Repaired after 13.4. Tested on a V4 (core 12900, ROM
  R9.9.11-beta, 2026-12-23): cpio and RPM archives with capitals and with
  small letters unpack in full; 283 other archives and the bad-name archives
  in nine formats give the same results as before.
- Open, in ApolloOS: ArcOpen (double-click on an archive icon) takes return code
  10 of xadUnFile as a failure. With one refused name it says it could not
  unpack, though the good files are in the new drawer in RAM:.
- Later: tar cuts a long pax name at 100 characters, as in 12.1.
- Open, outside xadmaster: 7zz on AmigaOS stores local time as UTC when it
  packs, so a .7z made on the V4 shows other times elsewhere, and here with a
  time zone set in Locale. Our 7z client reads the times as the format says.
  The fault is in the 7zz port (`docs/step6-speed.md`).
- Later: test packed RAR 1.5 and 2 archives; there was none at hand.
- Later: self-extracting RAR and 7z archives.
- Open: `LIBS:xad/ASCII` (BinHex) most likely writes past a buffer on damaged
  files, also with 13.3. No source: replace it, or keep it as it is with 12.1,
  which stops the V4 on the same file.
- Later: run the overwrite check with more methods (`apollo/guard.h`).
- Repaired in step 5 and tested: the TR-DOS warning. The
  Compactor client looked at the image first and left its error mark behind.
- Open: once, on 22 December 2026 at 16:25, the V4 (UniCorn, core 12900) did
  not start after a power cycle: a plain dark purple screen for 90 seconds.
  The next power cycle started normally, as did all others that day. Before
  it, a test program hung in RAM:. The cause is not known. At that moment SYS:
  had no file of version 13, and the files of 12.1 were unchanged by checksum.
  Two cold boots with the beta and with 12.1 on the disk were normal.
