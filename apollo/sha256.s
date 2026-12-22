| sha256.s: the 64 rounds of SHA-256 for the 68080
|
| void Sha256_Rounds(ULONG *state, const ULONG *sum);
| sum[] holds the 64 message words with their constants added. An encrypted 7z
| archive needs some 230000 blocks for one password, a RAR 5 archive some
| 66000.
|
| The variables that take part in logic are in data registers (a b e f g, and
| x = a^b of the round before), c d h are in address registers. S0 and S1 are
| nested rotations: ror 9, 11, 2 and ror 14, 5, 6. Two chains run side by side
| (AKB core/best-practices/interleave-dependency-chains.md). Every round the
| names move on; after six rounds they are back in the same registers.
| No E registers: only ApolloOS always saves those across task switches.

	.text
	.even
	.globl	_Sha256_Rounds

	.macro	ROUND a,b,e,f,g,x,t,c,d,h,s1,s2
	move.l	\f,\t
	move.l	\e,d7
	eor.l	\g,\t
	swap	d7
	and.l	\e,\t
	rol.l	#2,d7
	eor.l	\g,\t			| Ch(e,f,g)
	eor.l	\e,d7
	add.l	(a0)+,\t
	ror.l	#5,d7
	add.l	\h,\t
	eor.l	\e,d7
	movea.l	\g,\s2			| the next h
	ror.l	#6,d7			| S1(e)
	move.l	\d,\g
	add.l	\t,d7			| T1
	move.l	\a,\t
	add.l	d7,\g			| the next e
	eor.l	\b,\t			| a^b
	movea.l	\b,\s1			| the next c
	and.l	\t,\x
	eor.l	\b,\x			| Maj(a,b,c)
	move.l	\a,\b
	add.l	\x,d7
	swap	\b
	rol.l	#7,\b
	eor.l	\a,\b
	ror.l	#8,\b
	ror.l	#3,\b
	eor.l	\a,\b
	ror.l	#2,\b			| S0(a)
	add.l	d7,\b			| the next a
	.endm

|	       a  b  e  f  g  x  t  c  d  h  s1 s2
	.macro	ONE
	ROUND	d0,d1,d2,d3,d4,d5,d6,a1,a2,a3,a4,a5
	.endm
	.macro	TWO
	ROUND	d1,d0,d4,d2,d3,d6,d5,a4,a1,a5,a2,a3
	.endm
	.macro	THREE
	ROUND	d0,d1,d3,d4,d2,d5,d6,a2,a4,a3,a1,a5
	.endm
	.macro	FOUR
	ROUND	d1,d0,d2,d3,d4,d6,d5,a1,a2,a5,a4,a3
	.endm
	.macro	FIVE
	ROUND	d0,d1,d4,d2,d3,d5,d6,a4,a1,a3,a2,a5
	.endm
	.macro	SIX
	ROUND	d1,d0,d3,d4,d2,d6,d5,a2,a4,a5,a1,a3
	.endm

_Sha256_Rounds:
	movem.l	d2-d7/a2-a6,-(sp)
	movea.l	48(sp),a6
	movea.l	52(sp),a0
	movem.l	(a6),d0-d1/a1-a2	| a b c d
	move.l	d1,d5
	move.l	a1,d6
	eor.l	d6,d5			| b^c
	movem.l	16(a6),d2-d4/a3		| e f g h
	.rept	10
	ONE
	TWO
	THREE
	FOUR
	FIVE
	SIX
	.endr
	ONE
	TWO
	THREE
	FOUR
|	the names are now those of FIVE: a d0, b d1, e d4, f d2, g d3, c a4,
|	d a1, h a3
	add.l	d0,(a6)+
	add.l	d1,(a6)+
	move.l	a4,d0
	add.l	d0,(a6)+
	move.l	a1,d0
	add.l	d0,(a6)+
	add.l	d4,(a6)+
	add.l	d2,(a6)+
	add.l	d3,(a6)+
	move.l	a3,d0
	add.l	d0,(a6)
	movem.l	(sp)+,d2-d7/a2-a6
	rts
