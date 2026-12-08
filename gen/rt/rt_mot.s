	section .text,code
; 68000 integer helpers (hand-written; clang 18 m68k miscompiles the C versions).
; ABI (clang m68k): args on stack 4(sp),8(sp); result d0; preserve d2-d7,a2-a6.
	xdef	___mulsi3
	xdef	__mulsi3
__mulsi3:
___mulsi3:
	movem.l	d2-d3,-(sp)
	move.l	12(sp),d0
	move.l	16(sp),d1
	move.l	d0,d2
	mulu.w	d1,d2
	move.l	d0,d3
	swap	d3
	mulu.w	d1,d3
	swap	d1
	mulu.w	d1,d0
	add.w	d0,d3
	swap	d3
	clr.w	d3
	add.l	d3,d2
	move.l	d2,d0
	movem.l	(sp)+,d2-d3
	rts

; internal: d0=n d1=d -> d0=quotient d1=remainder ; clobbers d2-d4
udivmod:
	tst.l	d1
	beq	.zero
	cmp.l	#65536,d1
	bcc	.big
	move.l	d0,d2
	clr.w	d0
	swap	d0
	divu.w	d1,d0
	moveq	#0,d3
	move.w	d0,d3
	move.w	d2,d0
	divu.w	d1,d0
	swap	d3
	move.w	d0,d3
	swap	d0
	moveq	#0,d1
	move.w	d0,d1
	move.l	d3,d0
	rts
.big:
	moveq	#0,d2
	moveq	#31,d4
.loop:
	add.l	d0,d0
	addx.l	d2,d2
	bcs	.sub
	cmp.l	d1,d2
	bcs	.skip
.sub:
	sub.l	d1,d2
	addq.l	#1,d0
.skip:
	dbra	d4,.loop
	move.l	d2,d1
	rts
.zero:
	moveq	#-1,d0
	moveq	#0,d1
	rts

	xdef	__udivsi3
__udivsi3:
	movem.l	d2-d4,-(sp)
	move.l	16(sp),d0
	move.l	20(sp),d1
	bsr	udivmod
	movem.l	(sp)+,d2-d4
	rts

	xdef	__umodsi3
__umodsi3:
	movem.l	d2-d4,-(sp)
	move.l	16(sp),d0
	move.l	20(sp),d1
	bsr	udivmod
	move.l	d1,d0
	movem.l	(sp)+,d2-d4
	rts

	xdef	__divsi3
__divsi3:
	movem.l	d2-d5,-(sp)
	move.l	20(sp),d0
	move.l	24(sp),d1
	moveq	#0,d5
	tst.l	d0
	bpl	.p1
	neg.l	d0
	eori.w	#1,d5
.p1:
	tst.l	d1
	bpl	.p2
	neg.l	d1
	eori.w	#1,d5
.p2:
	bsr	udivmod
	tst.w	d5
	beq	.p3
	neg.l	d0
.p3:
	movem.l	(sp)+,d2-d5
	rts

	xdef	__modsi3
__modsi3:
	movem.l	d2-d5,-(sp)
	move.l	20(sp),d0
	move.l	24(sp),d1
	moveq	#0,d5
	tst.l	d0
	bpl	.q1
	neg.l	d0
	moveq	#1,d5
.q1:
	tst.l	d1
	bpl	.q2
	neg.l	d1
.q2:
	bsr	udivmod
	move.l	d1,d0
	tst.w	d5
	beq	.q3
	neg.l	d0
.q3:
	movem.l	(sp)+,d2-d5
	rts
