# Names that point outside the drawer

An archive can hold a name such as `SYS:S/startup-sequence`, `/x` (the parent
drawer) or `../x`. Up to 13.3 xadmaster wrote such a file where the name
pointed, as 12.1 does. Since 13.4 it is refused; the rest is unpacked.

## The rule

`libxad/portable/safename.h`, on the final name (after all conversion):

- a `:` anywhere: refused. It names a volume, an assign or the root.
- every `/` without a name before it goes one drawer up, `..` too, also
  though most Amiga file systems take `..` as an ordinary name.
- refused when the path is above the chosen drawer at any point.
- a `\` is an ordinary character on the Amiga and a separator in Windows
  names. The name has to be good both ways.

Not touched: `a..b`, `...`, `..a`, `./x`, `a/../b`, `a//b`.
A Unix or Mac name with a `:` in it ("12:30.txt") is refused too: AmigaDOS
can't store it, and would look for a volume "12".

## Where it is checked

- **The library**, for all programs. After `xadGetInfo()` and
  `xadGetDiskInfo()` such an entry has a plain name without separators
  (`SYS:S/x` is `SYS_S_x`), is no drawer, and has the flag `XADFIF_BADNAME`.
  A program that makes the drawers of a path itself, as DOpusUltimate does,
  gets nothing to make outside. `xadFileUnArc()` to a file name answers
  `XADERR_BADNAME`, "name points outside the drawer". To memory, a hook or a
  file handle the entry can still be read.
- **xadUnFile and xadUnFileM** ask for the names as they are
  (`XAD_RAWNAMES`), check what they add to the drawer, and show the name.
  So `NOABS` and `NOTREE` work as before when the rest of the name is good.
- **xadUnTar** reads tar itself and has the same check.

A refused name counts as an error: return code 10.

Links are never made: xadUnFile and xadUnTar skip them, and RAR and 7z links
come out as small files. So a link can't lead a later file outside.
