"""mkpackage.py OLD NEW OUT: makes the files of Tools/DOpusUltimate/1.6.3-beta
for ApolloUpdate. OLD: release 1.4, 1.6-beta, 1.6.1-beta or 1.6.2-beta of that entry, unpacked. NEW: a
source tree of DOpusUltimate 1.6.3, built. ApolloSoftware refuses a file that two entries
install, and DOpusUltimate has the xad files, so xadmaster can't be an entry of
its own. The way back is release 1.4. Never publishes anything."""
import os
import shutil
import sys
import textwrap

VERSION = '1.6.3-beta'
INSIDE = ('LZX', 'bzip2')       # inside the library now
HERE = os.path.dirname(os.path.abspath(__file__))
XAD = os.path.join(HERE, '..', 'libxad')

INFO = 'OS.%s=ApolloOS-R10' % VERSION     # line for the Info of the entry

README = '''xadmaster.library 13.4 beta for the Apollo V4, 23 December 2026

xadmaster.library unpacks archives and disk images for other programs, such
as DOpus Ultimate. This version is built with GCC for the 68080. It is a test
version.

New in 13.4: names in an archive that point outside the drawer you unpack to
("SYS:S/x", "/x", "../x") are refused, so that a bad archive can't overwrite
your files. The other files are unpacked. xadUnFile and xadUnTar show the
refused names and return 10. With NOABS and NOTREE they still unpack a file
when its name is good without the path.

New in 13.3:
- zip: LZMA, bzip2 and Deflate64, archives with a WinZip AES password, and
  names with accents from the Mac, Windows and Linux
- CD images (.iso, .bin with 2352 bytes per sector): long names, accents and
  Amiga protection bits and comments; times are right now

New in 13.2: unpacking takes less time than with 12.1: zip 40 to 55%% less,
LhA about 65%% less, LZX about 20%% less. 7z archives with a password open in
about half the time of 13.1.

New in 13.1: RAR 3 to 5 and 7z, solid, encrypted and in several parts.
Damaged archives give an error.

Restart the V4 after installing it, and after going back: the library in
memory stays in use until then.

Use from the Shell:
  xadUnFile archive drawer
  xadUnFileM part1 part2 part3 DEST=drawer    (archives in several parts)
  xadUnFile archive drawer PASSWORD "secret"
xadUnDisk writes disk images, xadList and xadLibInfo show what is there.

Known limits:
- packed RAR 1.5 and 2 archives are not tested
- no self-extracting .exe archives, no files over 4 GB
- XPK-packed data inside an archive is refused, also with xpkmaster.library
- a symbolic link comes out as a small file with the name it points at
- a damaged BinHex (.hqx) file can stop the V4, as with 12.1

Going back to 12.1: in ApolloUpdate choose release 1.4 of DOpusUltimate. It
puts the old library, modules and xadUnFile back. ApolloUpdate deletes nothing:
modules and tools that only 13 has stay on the disk.
S:xadmaster.key, if you have it, is for 12.1. Version 13 does not read it.

Licences, all in this drawer:
- the library, most clients and the tools: LGPL, see lgpl.txt
- the clients HA, MS-TNEF, TR-DOS, ar and bzip: GPL, see gpl.txt
- RAR: made from UnRAR by Alexander Roshal, see unRAR-license.txt. It may not
  be used to develop a RAR (WinRAR) compatible archiver.
- 7z, and zip with LZMA, bzip2, Deflate64 or AES: use the LZMA SDK by Igor
  Pavlov, public domain
- clients without source, unchanged from 12.1: %s
Source: https://github.com/ApolloTeam-dev/xadmaster
'''


def put(src, *dst):
    dst = os.path.join(*dst)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(src, dst)


def main(old, dopus, out):
    build = os.path.join(HERE, 'build')
    if os.path.exists(out):
        sys.exit(out + ' exists already')
    out = os.path.join(out, VERSION)
    shutil.copytree(old, out)
    for f in ('S/xadmaster.key', 'Tools/DOpusUltimate/xad_7z.readme', 'Tools/DOpusUltimate/xad_rar.readme'):
        if os.path.exists(os.path.join(out, f)):
            os.remove(os.path.join(out, f))     # of 12.1 and its modules
    if os.path.isdir(os.path.join(out, 'S')):
        os.rmdir(os.path.join(out, 'S'))
    put(os.path.join(dopus, 'build/DOpusUltimate'), out, 'Tools/DOpusUltimate/DOpusUltimate')
    for g in ('Manual.guide', 'Anleitung.guide'):
        with open(os.path.join(dopus, 'doc', g), encoding='utf-8') as f:
            text = f.read()
        with open(os.path.join(out, 'Tools/DOpusUltimate', g), 'w', encoding='latin1') as f:
            f.write(text)
    clients = os.listdir(os.path.join(old, 'Libs', 'xad'))
    new = sorted(os.listdir(os.path.join(build, 'xad')))
    kept = sorted(c for c in clients if c not in new and c not in INSIDE)
    for c in INSIDE:
        if c in clients:
            os.remove(os.path.join(out, 'Libs', 'xad', c))
    put(os.path.join(build, 'xadmaster.library'), out, 'Libs/xadmaster.library')
    for c in new:
        put(os.path.join(build, 'xad', c), out, 'Libs/xad', c)
    for t in sorted(os.listdir(os.path.join(build, 'C'))):
        put(os.path.join(build, 'C', t), out, 'C', t)
    docs = os.path.join(out, 'Tools/DOpusUltimate/xadmaster')
    put(os.path.join(XAD, 'lgpl.txt'), docs, 'lgpl.txt')
    put(os.path.join(XAD, 'gpl.txt'), docs, 'gpl.txt')
    put(os.path.join(XAD, 'amiga/source/unrar/license.txt'), docs, 'unRAR-license.txt')
    names = textwrap.fill(', '.join(kept), 74, initial_indent='  ', subsequent_indent='  ')
    with open(os.path.join(docs, 'ReadMe'), 'w', encoding='latin1') as f:
        f.write(README % ('\n' + names))
    print('Info line:', INFO)
    print(len(new), 'new clients,', len(kept), 'kept:', ', '.join(kept))


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
