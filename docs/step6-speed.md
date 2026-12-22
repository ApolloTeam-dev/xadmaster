# Step 6: speed

Goal: 30% less time than 12.1 for zip, lha and lzx, with the same output.

| One session | 12.1 | 13.1 | now | Less than 12.1 |
|---|---|---|---|---|
| Zip | 30.1 s | 28.3 s | 13.2 s | 56% |
| LhA | 39.7 s | 35.0 s | 14.5 s | 63% |
| LZX | 14.4 s | 14.1 s | 11.2 s | 22% |

| Password archives | 13.1 | now | 7zz 26.06 (68040 build) |
|---|---|---|---|
| Encrypted 7z, 0.6 MB | 9.1 s | 4.9 s | 7.1 s |
| Encrypted RAR 5, 4 files | 2.2 s | 1.9 s | not measured |

These times are from before the last change (0.3 s less for each). With it,
in another session: LZX 14.5 s with 12.1, 11.2 s now, 23% less.

DEV's speed differs per session, so compare only times of one session. Library
13.2 on 22 December, 19:37 to 19:43, with the xadUnFile of 12.1:

| One session | 12.1 | 13.1 | 13.2 | Less than 12.1 |
|---|---|---|---|---|
| Zip | 20.6 s | 17.6 s | 11.8 s | 43% |
| LhA | 36.8 s | 32.0 s | 12.9 s | 65% |
| LZX | 13.1 s | 12.7 s | 10.7 s | 19% |

LZX does not reach the goal: about 7 of its 11 seconds go to creating,
writing and closing 2033 files. PPMd in 7z (0.6 MB, largely noise and sound)
takes 9.3 s, 7zz 10.8 s; it was left as it is.

## How it was measured

- Apollo V4 (UniCorn, core 12900), 2033 files, 17.1 MB, from RAM: to RAM:,
  output to NIL:. After every first run the contents were compared with the
  originals by checksum.
- Only times from one session can be compared. On 22 December 2026 the same
  12.1 library took between 18.2 and 24.3 s for the same zip in different
  sessions, and 30.1 s in the last one; the cause is not known.
- `C:Copy` of the 2033 files from RAM: to RAM: takes 7.4 s. That is about the
  floor for any program that writes them one by one.
- A build with E-clock counters showed where the time goes. Before this step,
  of the 11 s for a zip that is only stored: 1.8 s for the list, 2.5 s for
  opening the output files, 1.1 s for writing, 1.1 s for closing and the
  progress call, 1.5 s for dates and protection bits.

## What paid

| Change | Saves |
|---|---|
| Zip: input 32 bits at a time | 1.2 s |
| LhA: input 32 bits at a time, the window is the output buffer | 17 s |
| Zip: tables from one pool, entries of 8 bytes read as one long | 3 s |
| LZX: input in words, one look-up for a literal and its length | 0.9 s |
| CRC16 and CRC32: four bytes at a time with four tables | 0.6 s zip, 1.1 s lzx |
| The next file is looked for from the last one, not from the first | 1.6 s zip, 0.7 s others |
| With OVERWRITE the output file is opened at once, without looking first | 0.6 s |
| `xadUnFile` sets date and protection from the file's own drawer | 0.5 s |
| `xadUnFile` writes the line of a file in one go | 0.3 s |
| Encrypted 7z and RAR: the rounds of SHA-256 in assembler | see above |

## What did not pay, and was left out

- Copying matches in longs (zip, lha, lzx): most matches are short.
- LZX: making the tables from codes sorted by length.
- `xadCopyMem` in longs at any address: no difference, also for stored files.

## Checks

- 101 good archives, 28 more 7z and 97 more RAR archives: the same result as
  13.1 for each; the 101 also with the guard build.
- 790 damaged archives with the guard build, 240 damaged 7z and
  240 damaged RAR archives: no
  crash, no endless loop and no new overwrite. The one overwrite, in
  `LIBS:xad/ASCII`, was there before (see ROADMAP.md).

## File times in 7z archives

A 7z archive made on the Amiga with 7zz (26.06) shows times that are 5 hours
early after unpacking with xadmaster, or with any other program that follows the
format. Two causes, neither in our modules:

- The format stores UTC. 7zz on AmigaOS writes the local time as if it were
  UTC, and reads it back the same way. `ENV:TZ` changes nothing (tried with
  none, `UTC0` and `CET-1CEST`).
- xadmaster turns UTC into local time with the time zone of the Locale
  preferences. The test V4 still has the default: United States, 5 hours
  behind UTC.

An archive made on a Mac at 12:00 UTC comes out at 07:00 with that setting,
in 7z as well as in RAR 5, which is right for that zone. Zip stores local time
and is not affected.
