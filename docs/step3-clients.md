# Step 3: clients and tools

State of 22 December 2026: tested on a V4 (UniCorn, ApolloOS R10), from RAM:.

## Result on the V4

101 good archives. Compared with 12.1 nothing is worse.

| Result | Archives |
|---|---|
| Better than 12.1 | Compactor (`rle.cpt`) and COP run length unpack right; DDAR opens; Wrapster gives all 5 files instead of 1; LhA keeps spaces in names; RPM gives the right name |
| Different | TR-DOS: right files, but also a warning that the archive has corrupt data. Repaired in step 5 |
| Refused, as in 12.1 | xpk.mdc, xpk.msh, xpk.pdsk (no XPK), 7z, RAR 5, Zip with bzip2 or LZMA |
| Same | all others |

`xadUnFile`, `xadUnDisk`, `xadList`, `xadLibInfo` and `xadUnTar` work.
`xadUnFile` needs `DISKIMAGE` for disk images and `DISKARCHIVE` for files in
disk archives, as with 12.1.

| Time in seconds | 12.1 | 13 |
|---|---|---|
| zip (three runs each, in turn) | 19.4 | 17.0 |
| lha (12.1 measured in step 1) | 33.8 | 29.6 |
| lzx (12.1 measured in step 1) | 10.8 | 10.3 |

## Damaged archives

290 made by hand (cut short, a size changed, data or header changed) and 500
with random changes, on a build that checks for writes outside every memory
block (`apollo/guard.h`).

| Found | Cause | Now |
|---|---|---|
| V4 crashed on a damaged MSZIP cabinet | CAB wrote past its output buffer | repaired |
| A damaged bzip2 file never ended | a counter could jump past its end value | repaired |
| Memory lost with every GZip, bzip2, CAB and RPM file, also good ones | file names not given back | repaired |
| `head-up-lzw.sit.hqx` hangs, and then the RAM disk too | 253 bytes written past a 9-byte block, most likely by `LIBS:xad/ASCII`, the only client that reads BinHex: shipped without source, not part of this build. 12.1 stops the V4 on the same file | open |

No other write outside a block was seen. After that a review of the clients
gave more faults of the same kind, all repaired: code tables that are not
complete, sizes that are not checked, positions that go backwards and so never
end. Those repairs are tested with the archives above only.

## Not tested

- Zoom; every method in the last column below.
- XPK data (needs `xpkmaster.library`, which R10 does not have).
- LhA method -lh3-, repaired from reading only.
- DDAR with several files: the place of the next header is a guess.
- StuffIt method 14: the limit on the depth is a guess.

## Test archives

`apollo/tests/mktests.py` writes them from the format descriptions in the
sources. macOS and libarchive read the FAT, CAB and ar samples back correctly.
The other formats have no second reader here: 12.1 is the reference on the V4.

| Client | Tested parts | No sample for |
|---|---|---|
| AMPK | ARC stored, packed, LZW; compress; CompDisk stored, LZW; Warp stored, RLE, LZW | AMPK's own formats, the other ARC methods |
| CAB | stored, MSZIP | LZX, Quantum |
| COP | stored, run length | the other packers |
| DImp, ZAP | stored | packed |
| DMS | stored, simple | quick, medium, deep, heavy, encrypted |
| DiskDoubler | DDAR stored and run length; Compactor run length | the other methods, DiskDoubler 2 |
| StuffIt | stored, RLE, LZW; MacBinary; PackIt | StuffIt 5, Huffman, Arsenic |
| MSA, TR-DOS, id, ar, MXM-SimpleArc, PackDev | complete | |
| PackDisk, MDC, xMash | stored (PackDisk); with XPK only that they give an error | XPK data unpacked, needs `xpkmaster.library` |
| HA, LhF, IFF-CDAF | stored | packed |
| RPM, bzip, MS-TNEF, MakeSFX, PackDir, UnrealUMX, Wrapster | real files, from the set of step 1 | |
| Zoom | none | everything |

## Repaired

| Where | What was wrong |
|---|---|
| Library, for all clients | a size near 4 GB from a damaged file wrapped round in the checks for reads and memory |
| AMPK | borrowed tables that are empty in a separate file; counted on the order of variables in memory; a test that was never true (`!x == 12`) |
| Zip | the same borrowed table; slow byte reader |
| RPM | file name without end, buffer not given back |
| DiskDoubler | file names not given back; wrong tables in damaged files were used |
| Wrapster | position used before it was set |
| COP | read from the wrong memory from the second packed block on |
| PackDev, DImp, ZAP, Warp, CompDisk, StuffIt | sizes from the file used unchecked |
| HA | no end on damaged data, division by zero |
| bzip | start position from the file used unchecked, no end of input |
| XPK reader | sizes unchecked, out of memory not reported |

DiskDoubler stays: its faults were small and are repaired.

## RPM crash

Another trial (Linux, m68k) crashed in `NextTagItem`, called from
`xadHookTagAccessA`. That crash was not reproduced and its cause is not proven.
The faults found on the same path are repaired.

## Tar

A long pax name is still cut at 100 characters, as in 12.1.
