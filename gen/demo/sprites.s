; build_sprites(struct game *g): builds the hardware sprite table in RAM at $FF1000 (DMA'd to VRAM by push() in VBlank).
; Struct offsets come from offsets.inc, generated from game.h by gen_offsets.py (never hand-count them).
; Draw order = sprite order: earlier sprites are on top.
        include "gdata.inc"
        include "offsets.inc"
SPRBUF   equ $FF1000
PRI      equ $2000      ; palette line 1
S24      equ $0E00      ; 32x24
S16      equ $0D00      ; 32x16
S8       equ $0C00      ; 32x8
S1616    equ $0500      ; 16x16
MAXSPR   equ 79
MAXE     equ 19
MAXEB    equ 12
MAXET    equ 2

        section .text,code
        xdef    build_sprites

; emit one sprite: d0=y d1=size d2=tile d3=x (playfield coords); a0=out, d7=count, d6=last size. Clobbers d0,d3,d4.
emit:   cmp.w   #MAXSPR,d7
        bge.s   .full
        addq.w  #1,d7
        add.w   #128,d0
        move.w  d0,(a0)+
        move.w  d1,d4
        or.w    d7,d4
        move.w  d4,(a0)+
        eor.w   #PRI,d2                 ; EOR, not OR: red soldiers carry $6000 so they come out on palette line 2
        move.w  d2,(a0)+
        add.w   #128+56,d3              ; +56: playfield starts at screen x 56 (centred)
        move.w  d3,(a0)+
        move.w  d1,d6
.full:  rts

; half-step smoothing (drawing only): d4 = (old - now) / 2 when the object was already on before this tick and moved at most 8 px,
; else 0. In: a1 -> old value (word), d4 = now. Uses the flag word at a6 (was on before this tick). Clobbers d4 only.
hstep:  tst.w   GAME_HS_ON(a5)
        beq.s   .z
        tst.w   (a6)
        beq.s   .z
        neg.w   d4
        add.w   (a1),d4                 ; old - now
        cmp.w   #8,d4
        bgt.s   .z
        cmp.w   #-8,d4
        blt.s   .z
        asr.w   #1,d4
        rts
.z:     moveq   #0,d4
        rts

; smooth_save(struct game *g): positions before this tick (soldiers, enemy tanks, enemy shots); sets g->hs_on
        xdef    smooth_save
smooth_save:
        move.l  4(sp),a0
        movem.l d2/a2-a4,-(sp)
        lea     GAME_E(a0),a1
        lea     GAME_HX(a0),a2
        lea     GAME_HY(a0),a3
        lea     GAME_HON(a0),a4
        moveq   #MAXE-1,d0
.s1:    move.w  ENEMY_X(a1),(a2)+
        move.w  ENEMY_Y(a1),(a3)+
        move.w  ENEMY_ON(a1),(a4)+
        lea     ENEMY_SIZE(a1),a1
        dbra    d0,.s1
        lea     GAME_ET(a0),a1
        lea     GAME_HTX(a0),a2
        lea     GAME_HTY(a0),a3
        lea     GAME_HTON(a0),a4
        moveq   #MAXET-1,d0
.s2:    move.w  ETANK_X(a1),(a2)+
        move.w  ETANK_Y(a1),(a3)+
        move.w  ETANK_ON(a1),(a4)+
        lea     ETANK_SIZE(a1),a1
        dbra    d0,.s2
        lea     GAME_EB(a0),a1
        lea     GAME_HBX(a0),a2
        lea     GAME_HBY(a0),a3
        lea     GAME_HBON(a0),a4
        moveq   #MAXEB-1,d0
.s3:    move.w  EBUL_X(a1),(a2)+
        move.w  EBUL_Y(a1),(a3)+
        move.w  EBUL_ON(a1),(a4)+
        lea     EBUL_SIZE(a1),a1
        dbra    d0,.s3
        lea     GAME_P+PLAYER_B(a0),a1          ; player bullets, shells, grenade: 2 players x 4
        lea     GAME_PBX(a0),a2
        lea     GAME_PBY(a0),a3
        lea     GAME_PBON(a0),a4
        moveq   #2-1,d0
.s4:    moveq   #4-1,d1
.s4b:   move.w  BULLET_X(a1),(a2)+
        move.w  BULLET_Y(a1),(a3)+
        move.w  BULLET_ON(a1),(a4)+
        lea     BULLET_SIZE(a1),a1
        dbra    d1,.s4b
        lea     PLAYER_SIZE-4*BULLET_SIZE(a1),a1
        dbra    d0,.s4
        lea     GAME_WO(a0),a1                  ; helicopter / boss pieces
        lea     GAME_HWY(a0),a2
        lea     GAME_HWON(a0),a3
        moveq   #5-1,d0
.s5:    move.w  WO_Y(a1),(a2)+
        move.w  WO_ON(a1),(a3)+
        lea     WO_SIZE(a1),a1
        dbra    d0,.s5
        move.w  #1,GAME_HS_ON(a0)
        movem.l (sp)+,d2/a2-a4
        rts

; the same for a player bullet: a3 -> saved old x (old y at 16(a3), was-on flag at 32(a3)); in: d4 = now; out: d4 = offset
hspx:   tst.w   GAME_HS_ON(a5)
        beq.s   .z
        tst.w   32(a3)
        beq.s   .z
        neg.w   d4
        add.w   (a3),d4
        cmp.w   #8,d4
        bgt.s   .z
        cmp.w   #-8,d4
        blt.s   .z
        asr.w   #1,d4
        rts
.z:     moveq   #0,d4
        rts
hspy:   tst.w   GAME_HS_ON(a5)
        beq.s   .z
        tst.w   32(a3)
        beq.s   .z
        neg.w   d4
        add.w   16(a3),d4
        cmp.w   #8,d4
        bgt.s   .z
        cmp.w   #-8,d4
        blt.s   .z
        asr.w   #1,d4
        rts
.z:     moveq   #0,d4
        rts

build_sprites:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  48(sp),a5               ; g
        lea     SPRBUF,a0
        moveq   #0,d7
        moveq   #0,d6

; ---- both players: soldier or tank, then burning wreck, explosion ----
        lea     GAME_P(a5),a4           ; a4 = player
        lea     slots(pc),a6            ; a6 = this player's slot tiles
        moveq   #2-1,d5
.pl:    move.w  d5,-(sp)
        tst.w   PLAYER_ON(a4)
        beq     .plnext
        tst.w   PLAYER_DT(a4)           ; the death animation does not blink
        bne.s   .nob
        move.w  PLAYER_INV(a4),d0       ; blinks while invulnerable
        btst    #1,d0
        bne     .noplayer
.nob:
        tst.w   PLAYER_INTANK(a4)
        beq.s   .foot
        tst.w   PLAYER_BURN(a4)         ; burning: only the wreck is drawn (below)
        bne     .noplayer
        move.w  6(a6),d2                ; turret (record 25) on top
        move.w  PLAYER_Y(a4),d0
        move.w  #S24,d1
        move.w  PLAYER_X(a4),d3
        bsr     emit
        move.w  2(a6),d2                ; hull A
        move.w  PLAYER_Y(a4),d0
        move.w  #S24,d1
        move.w  PLAYER_X(a4),d3
        bsr     emit
        move.w  4(a6),d2                ; hull B at +4,+8
        move.w  PLAYER_Y(a4),d0
        addq.w  #8,d0
        move.w  #S24,d1
        move.w  PLAYER_X(a4),d3
        addq.w  #4,d3
        bsr     emit
        bra.s   .noplayer
.foot:
        move.w  (a6),d2                 ; torso (streamed)
        move.w  PLAYER_Y(a4),d0
        move.w  #S16,d1
        move.w  PLAYER_X(a4),d3
        bsr     emit
        move.w  14(a6),d2               ; legs (streamed, set by facing)
        move.w  PLAYER_Y(a4),d0
        add.w   #16,d0
        move.w  #S8,d1
        move.w  PLAYER_X(a4),d3
        bsr     emit
.noplayer:
        tst.w   PLAYER_BURN(a4)         ; burning tank: flames (streamed) over the grey wreck
        beq.s   .noburn
        move.w  12(a6),d2
        move.w  PLAYER_BY(a4),d0
        move.w  #S24,d1
        move.w  PLAYER_BX(a4),d3
        bsr     emit
        move.w  #S_TANK0,d2
        move.w  PLAYER_BY(a4),d0
        move.w  #S24,d1
        move.w  PLAYER_BX(a4),d3
        bsr     emit
.noburn:
        tst.w   PLAYER_EX+EXPL_ON(a4)   ; explosion: 2x2 pieces of 16x16 (streamed, 16 cells) at -8/+8
        beq.s   .noex
        lea     ex_tab(pc),a1
        moveq   #4-1,d5
.ex:    move.w  10(a6),d2
        add.w   (a1)+,d2
        move.w  PLAYER_EX+EXPL_Y(a4),d0
        add.w   (a1)+,d0
        move.w  #S1616,d1
        move.w  PLAYER_EX+EXPL_X(a4),d3
        add.w   (a1)+,d3
        bsr     emit
        dbra    d5,.ex
.noex:
.plnext:
        move.w  (sp)+,d5
        lea     PLAYER_SIZE(a4),a4
        lea     16(a6),a6
        dbra    d5,.pl

; ---- world sprites built by the tick (heli, boss, mines, explosions, big blast ...): y moves with the scroll ----
        move.w  GAME_NXS(a5),d5
        beq.s   .xdone
        subq.w  #1,d5
        lea     GAME_XS(a5),a4
.xl:    move.w  XS_Y(a4),d0
        tst.w   GAME_HS_ON(a5)
        beq.s   .xnh
        sub.w   XS_HY(a4),d0            ; the tick frame draws heli / boss pieces half way
.xnh:   move.w  XS_SZ(a4),d1
        move.w  XS_TILE(a4),d2
        move.w  XS_X(a4),d3
        bsr     emit
        lea     XS_SIZE(a4),a4
        dbra    d5,.xl
.xdone:

; ---- enemy tanks: gun overlay on top, then hull B (+4,+8), then hull A ----
        lea     GAME_ET(a5),a4
        lea     GAME_HTON(a5),a6
        lea     GAME_HTX(a5),a2
        moveq   #MAXET-1,d5
.et:    tst.w   ETANK_ON(a4)
        beq     .etn
        move.l  a2,a1
        move.w  ETANK_X(a4),d4
        bsr     hstep
        movea.w d4,a3                   ; a3 = x offset
        lea     MAXET*2(a2),a1
        move.w  ETANK_Y(a4),d4
        bsr     hstep
        move.w  d4,-(sp)                ; (sp) = y offset
        move.w  ETANK_FT(a4),d4
        add.w   d4,d4
        lea     t_gun(pc),a1
        move.w  (a1,d4.w),d2
        move.w  ETANK_Y(a4),d0
        add.w   (sp),d0
        move.w  #S24,d1
        move.w  ETANK_X(a4),d3
        add.w   a3,d3
        bsr     emit
        move.w  ETANK_VAR(a4),d4
        add.w   d4,d4
        lea     et_b(pc),a1
        move.w  (a1,d4.w),d2
        move.w  ETANK_Y(a4),d0
        add.w   (sp),d0
        addq.w  #8,d0
        move.w  #S24,d1
        move.w  ETANK_X(a4),d3
        add.w   a3,d3
        addq.w  #4,d3
        bsr     emit
        move.w  ETANK_VAR(a4),d4
        add.w   d4,d4
        lea     et_a(pc),a1
        move.w  (a1,d4.w),d2
        move.w  ETANK_Y(a4),d0
        add.w   (sp),d0
        move.w  #S24,d1
        move.w  ETANK_X(a4),d3
        add.w   a3,d3
        bsr     emit
        addq.l  #2,sp
.etn:   lea     ETANK_SIZE(a4),a4
        addq.l  #2,a2
        addq.l  #2,a6
        dbra    d5,.et

; ---- soldiers: one 32x16 figure each (torso), 32x8 legs below; the C tick stores the tile (walk / stand / death frame) in e->fr ----
; Drawn in two passes: ALL torsos first, then ALL legs. The big shadow patch is part of the legs tile (opaque), so with torso+legs per soldier one
; soldier's shadow was drawn over the body of the soldier listed after it; now no shadow can cover any torso.
        lea     GAME_E(a5),a4
        lea     GAME_HON(a5),a6
        lea     GAME_HX(a5),a2
        moveq   #MAXE-1,d5
.so:    tst.w   ENEMY_ON(a4)
        beq.s   .son
        move.l  a2,a1
        move.w  ENEMY_X(a4),d4
        bsr     hstep
        movea.w d4,a3                   ; a3 = x offset
        lea     MAXE*2(a2),a1           ; hy[k]
        move.w  ENEMY_Y(a4),d4
        bsr     hstep
        move.w  ENEMY_FR(a4),d2
        move.w  ENEMY_Y(a4),d0
        add.w   d4,d0
        move.w  #S16,d1
        move.w  ENEMY_X(a4),d3
        add.w   a3,d3
        bsr     emit
.son:   lea     ENEMY_SIZE(a4),a4
        addq.l  #2,a2
        addq.l  #2,a6
        dbra    d5,.so
        lea     GAME_E(a5),a4           ; pass 2: legs, 32x8, 16 rows below the torso
        lea     GAME_HON(a5),a6
        lea     GAME_HX(a5),a2
        moveq   #MAXE-1,d5
.sl:    tst.w   ENEMY_ON(a4)
        beq.s   .sln
        move.l  a2,a1
        move.w  ENEMY_X(a4),d4
        bsr     hstep
        movea.w d4,a3
        lea     MAXE*2(a2),a1
        move.w  ENEMY_Y(a4),d4
        bsr     hstep
        move.w  ENEMY_LG(a4),d2
        move.w  ENEMY_Y(a4),d0
        add.w   d4,d0
        add.w   #16,d0
        move.w  #S8,d1
        move.w  ENEMY_X(a4),d3
        add.w   a3,d3
        bsr     emit
.sln:   lea     ENEMY_SIZE(a4),a4
        addq.l  #2,a2
        addq.l  #2,a6
        dbra    d5,.sl

; ---- parked tanks (flashing IN marker, frame changes every 2 ticks) ----
        move.w  #S_TANK0,d1
        move.w  GAME_TICK(a5),d0
        btst    #1,d0
        beq.s   .tk0
        move.w  #S_TANK1,d1
.tk0:   movea.w d1,a3
        lea     GAME_TK(a5),a4
        moveq   #3-1,d5
.tk:    tst.w   TANK_ON(a4)
        beq.s   .tkn
        move.w  a3,d2
        move.w  TANK_Y(a4),d0
        move.w  #S24,d1
        move.w  TANK_X(a4),d3
        bsr     emit
.tkn:   lea     TANK_SIZE(a4),a4
        dbra    d5,.tk

; ---- enemy bullets (tile per shot from g->ebt) ----
        lea     GAME_EB(a5),a4
        lea     GAME_EBT(a5),a3         ; tile per shot
        lea     GAME_HBON(a5),a6
        lea     GAME_HBX(a5),a2
        moveq   #MAXEB-1,d5
.eb:    tst.w   EBUL_ON(a4)
        beq.s   .ebn
        move.l  a2,a1
        move.w  EBUL_X(a4),d4
        bsr     hstep
        move.w  EBUL_X(a4),d3
        add.w   d4,d3
        cmp.w   #200,d3
        bge.s   .ebn
        cmp.w   #-16,d3
        blt.s   .ebn
        lea     MAXEB*2(a2),a1
        move.w  EBUL_Y(a4),d4
        bsr     hstep
        move.w  (a3),d2
        move.w  EBUL_Y(a4),d0
        add.w   d4,d0
        move.w  #S1616,d1
        bsr     emit
.ebn:   lea     EBUL_SIZE(a4),a4
        addq.l  #2,a3
        addq.l  #2,a2
        addq.l  #2,a6
        dbra    d5,.eb

; ---- both players' bullets, shells, grenade (16x16 by kind; the grenade uses the player's streamed slot) ----
        lea     GAME_P(a5),a2
        lea     slots(pc),a6
        lea     GAME_PBX(a5),a3                 ; a3 = saved old x of this bullet (y +16, on +32)
        moveq   #2-1,d5
.pp:    lea     PLAYER_B(a2),a4
        moveq   #4-1,d4
.pb:    move.w  d4,-(sp)
        move.w  BULLET_ON(a4),d4        ; kind 1-6
        beq.s   .pbn
        move.w  BULLET_X(a4),d3
        cmp.w   #200,d3
        bge.s   .pbn
        move.w  8(a6),d2                ; grenade slot
        cmp.w   #6,d4
        beq.s   .pbg
        add.w   d4,d4
        lea     t_shot(pc),a1
        move.w  (a1,d4.w),d2
.pbg:   move.w  BULLET_X(a4),d4
        bsr     hspx
        add.w   d4,d3
        move.w  BULLET_Y(a4),d4
        bsr     hspy
        move.w  BULLET_Y(a4),d0
        add.w   d4,d0
        move.w  #S1616,d1
        bsr     emit
.pbn:   move.w  (sp)+,d4
        addq.l  #2,a3
        lea     BULLET_SIZE(a4),a4
        dbra    d4,.pb
        lea     PLAYER_SIZE(a2),a2
        lea     16(a6),a6
        dbra    d5,.pp

; ---- pickups (under everything else) ----
        lea     GAME_IT(a5),a4
        lea     t_it(pc),a2
        moveq   #8-1,d5
.it:    move.w  (a2)+,d2
        tst.w   ITEM_ON(a4)
        beq.s   .itn
        move.w  ITEM_Y(a4),d0
        move.w  #S1616,d1
        move.w  ITEM_X(a4),d3
        bsr     emit
.itn:   lea     ITEM_SIZE(a4),a4
        dbra    d5,.it

; ---- terminate the link list, store count and last size ----
        tst.w   d7
        beq.s   .done
        move.w  d6,-6(a0)
.done:  move.w  d7,GAME_NSPR(a5)
        move.w  d6,GAME_LASTSIZE(a5)
        movem.l (sp)+,d2-d7/a2-a6
        rts

; per player: torso, hull A, hull B, turret, grenade, explosion, burn flames, legs (8 words)
slots:  dc.w    S_TORSO,S_HULLA,S_HULLB,S_TURRET,S_GREN,S_EXPL,S_BURN,S_LEGS
        dc.w    S_TORSO2,S_HULLA2,S_HULLB2,S_TURRET2,S_GREN2,S_EXPL2,S_BURN2,S_LEGS2
t_gun:  dc.w    S_GUN0,S_GUN1,S_GUN2,S_GUN3,S_GUN4,S_GUN5,S_GUN6,S_GUN7
et_a:   dc.w    S_TA0_0,S_TA1_0,S_TA2_0,S_TA3_0
et_b:   dc.w    S_TB0_0,S_TB1_0,S_TB2_0,S_TB3_0
t_shot: dc.w    0,S_PB0,S_PB1,S_TS0,S_TS1,S_TS2,0,0,S_PB2,S_PB3,S_PB4   ; by kind 1-5 (6 = grenade slot), 8-10 = the bullet's end splash
t_it:   dc.w    S_IT0,S_IT1,S_IT2,S_IT3,S_IT4,S_IT5,S_IT6,S_IT7
ex_tab: dc.w    0,-8,-8, 4,-8,8, 8,8,-8, 12,8,8          ; tile offset, dy, dx
