# xadmaster for ApolloOS

xadmaster.library 13 and its clients for ApolloOS on the Apollo V4 (68080).
Based on Hagbard Celine's m68k version of Dirk Stöcker's libxad.

- Read ApolloKnowledgeBase (AGENTS.md, `toolchain/pitfalls/`,
  `core/cpu-68080/coding-guidelines.md`) before writing code, and check the
  finished code against it before it runs on a V4.
- Build: `make -C apollo` (ApolloCrossDev GCC-6.50-Dev, `-m68080`). Output:
  `apollo/build/xadmaster.library`, with symbols in `xadmaster.library.sym`.
- Keep `-funsigned-char`: the sources were written for SAS/C with unsigned
  chars.
- The public structures keep the two-byte m68k alignment. `apollo/runtime.c`
  checks it at compile time.
- A library has no C startup code: do not use libnix functions that need
  stdio, malloc or an automatically opened library base.
- Upstream sources are Latin-1; do not convert them. New files are UTF-8.
- GPL clients (HA, MS-TNEF, TR-DOS, ar, bzip) and unRAR code stay in separate
  files in LIBS:xad, never inside the library.
- Tests run on a real V4, against the results of 12.1
  (`docs/baseline-12.1.md`). Test archives stay out of git unless they are
  freely distributable. Never commit a key file.
- Small commits on a branch, pull request, merge after Willem's approval.
- ROADMAP.md tracks progress, MEMORY.md holds decisions and facts.
