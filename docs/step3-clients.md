# Step 3: clients and tools

State of 22 December 2026: built, checked by reading and by comparing the test
archives with other tools. **Nothing on this page has run on a V4 yet.**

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
