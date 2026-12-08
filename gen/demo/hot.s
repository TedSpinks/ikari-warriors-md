; Hot game code in assembly (the C compiler only works at -O0 here). Struct offsets from offsets.inc (generated from game.h).
; C calling convention (clang m68k): arguments on the stack (4 bytes each, pushed right to left), result in d0,
; d0/d1/a0/a1 scratch, d2-d7/a2-a6 preserved.
        include "gdata.inc"
        include "offsets.inc"
SCROLL_LINE equ 110
SET2_ROW    equ 651
BOTTOM      equ 190
BOTTOM_F    equ 199             ; OVERSCAN FULL (PS->ovs): the figure may walk down to the very bottom of the 224-line screen
BACK_MAX    equ 48              ; scroll back at most 48 px behind the furthest point (the arcade's ~55 of 256 px, scaled to 224)
TOP_Y       equ 6               ; highest player position: 7 px above the figure, like the 7 px below it at BOTTOM

        section .text,code
        xdef    terrain_a
        xdef    ai_line_a
        xdef    ai_scan_a
        xdef    ai_enemies_a
        xdef    vint_a
        xdef    move_player_a
        xref    arr_raw
        xref    arr_attr
        xref    arr_walls
        xref    destroy_wall
        xref    destroy_fort

; ---------------------------------------------------------------------------------------------------------------
; terr: terrain attribute under a screen point, like the original's probe $10c2c
;   in:  d0.w = playfield x, d1.w = screen line, a5 = game
;   out: d0.l = attribute bits (1 blocked, 2 no tank, 4 shallow water, 8 wall object), d1.l = cell (row<<4|col) or -1
;   clobbers a0, d2, d3
terr:   tst.w   d0
        bmi.s   .zero
        cmp.w   #202,d0
        bgt.s   .zero
        move.l  GAME_W(a5),d2
        add.l   #223,d2
        ext.l   d1
        sub.l   d1,d2                   ; h = W + 223 - sy
        bmi.s   .zero
        lsr.l   #4,d2                   ; R
        cmp.l   #951,d2
        bge.s   .zero
        moveq   #0,d3
        cmp.w   #SET2_ROW,d2
        blt.s   .s1
        move.l  #$01000000,d3           ; high word of d3 = 256: the second tile set's attribute table
.s1:    lsr.w   #4,d0                   ; c
        move.w  d2,d3
        lsl.w   #4,d3
        or.w    d0,d3                   ; cell = R<<4 | c
        mulu.w  #13,d2
        add.w   d0,d2                   ; R*13 + c
        lea     $FF4000,a0                  ; collision map in RAM (main: RAWRAM)
        moveq   #0,d1
        move.b  (a0,d2.w),d1            ; raw map byte
        cmp.b   #$ec,d1
        bhi.s   .wall
.attr:  lea     arr_attr,a0
        move.l  d3,d2
        swap    d2
        add.w   d1,d2
        moveq   #0,d0
        move.b  (a0,d2.w),d0
        moveq   #0,d1
        move.w  d3,d1
        rts
.zero:  moveq   #0,d0
        moveq   #-1,d1
        rts
; a wall byte: if its wall object has been blown up the cell is plain ground
.wall:  move.w  d1,-(sp)
        bsr.s   wallidx                 ; d0 = wall index or -1 (in: d3 = cell)
        tst.w   d0
        bmi.s   .keep
        move.w  d0,d2
        lsr.w   #4,d2
        add.w   d2,d2                   ; word offset in wdes
        and.w   #15,d0                  ; bit
        move.w  GAME_WDES(a5,d2.w),d2
        btst    d0,d2
        bne.s   .gone
.keep:  move.w  (sp)+,d1
        bra.s   .attr
.gone:  addq.l  #2,sp
        bra.s   .zero

; wallidx: in d3.w = cell (R<<4|c); out d0.w = index of the wall object containing it, or -1. clobbers a0, d1, d2
; (arr_walls: bottom row, left col, rows, cols)
wallidx:
        move.l  d4,-(sp)
        move.w  d3,d1
        lsr.w   #4,d1                   ; R
        move.w  d3,d2
        and.w   #15,d2                  ; c
        lea     arr_walls,a0
        moveq   #0,d0
.wl:    cmp.w   #N_WALLS,d0
        bge.s   .none
        cmp.w   (a0),d1                 ; R >= bottom ?
        blt.s   .nx
        cmp.w   2(a0),d2                ; c >= left ?
        blt.s   .nx
        move.w  (a0),d4
        add.w   4(a0),d4
        cmp.w   d4,d1                   ; R < bottom + rows ?
        bge.s   .nx
        move.w  2(a0),d4
        add.w   6(a0),d4
        cmp.w   d4,d2                   ; c < left + cols ?
        blt.s   .found
.nx:    addq.l  #8,a0
        addq.w  #1,d0
        bra.s   .wl
.none:  moveq   #-1,d0
.found: move.l  (sp)+,d4
        rts

; C: int terrain_a(struct game *g,int sx,int sy,int *cell)
terrain_a:
        movem.l d2-d3/a5,-(sp)
        move.l  16(sp),a5
        move.w  22(sp),d0
        move.w  26(sp),d1
        bsr     terr
        move.l  28(sp),a0
        move.l  d1,(a0)
        movem.l (sp)+,d2-d3/a5
        rts

; ---------------------------------------------------------------------------------------------------------------
; attract demo AI (demoai.c): probes without the C call overhead
; C: int ai_line_a(struct game *g,int x,int y,int dx,int dy,int n,int mask) - 1 if no attr & mask at (x+k*dx, y+k*dy)
;   for k = 1, 2, ... while 6*(k-1) < n (a bullet's own probe points; n > 0)
ai_line_a:
        movem.l d2-d7/a2/a5-a6,-(sp)    ; 9 registers: arguments from 40(sp)
        move.l  40(sp),a5
        move.w  46(sp),d4
        move.w  50(sp),d5
        move.w  54(sp),d6
        move.w  58(sp),d7
        move.w  62(sp),a2
        move.w  66(sp),a6
.all:   add.w   d6,d4
        add.w   d7,d5
        move.w  d4,d0
        move.w  d5,d1
        bsr     terr
        move.w  a6,d1
        and.w   d1,d0
        bne.s   .alb
        suba.w  #6,a2
        move.w  a2,d0
        bgt.s   .all
        moveq   #1,d0
        bra.s   .ale
.alb:   moveq   #0,d0
.ale:   movem.l (sp)+,d2-d7/a2/a5-a6
        rts

; ---------------------------------------------------------------------------------------------------------------
; stepok: one probe for a player's step. in: d0.w x, d1.w y (screen point), a5 game, a4 player
;   out: d0.w 0 blocked, 1 free, 2 free but shallow water. Touching a wall object blows it up (+1000, destroy_wall in C)
;   and kills the player or sets the tank on fire. clobbers d1-d3, a0, a1
stepok: bsr     terr
        btst    #3,d0
        bne.s   .wall
        btst    #0,d0
        bne.s   .blk
        tst.w   PLAYER_INTANK(a4)
        beq.s   .foot
        btst    #1,d0
        bne.s   .blk                    ; tanks cannot enter water
.foot:  clr.w   PLAYER_WET(a4)
        btst    #2,d0
        bne.s   .wet
        moveq   #1,d0
        rts
.wet:   move.w  #1,PLAYER_WET(a4)
        moveq   #2,d0
        rts
.blk:   moveq   #0,d0
        rts
.wall:  move.l  a4,-(sp)                ; destroy_wall(g,cell,p)
        move.l  d1,-(sp)
        move.l  a5,-(sp)
        jsr     destroy_wall
        lea     12(sp),sp
        tst.w   PLAYER_INTANK(a4)
        beq.s   .die
        tst.w   PLAYER_BURN(a4)
        bne.s   .blk
        move.w  #70,PLAYER_BURN(a4)     ; the tank catches fire
        move.w  PLAYER_X(a4),PLAYER_BX(a4)
        move.w  PLAYER_Y(a4),PLAYER_BY(a4)
        bra.s   .blk
.die:   tst.w   PLAYER_INV(a4)
        bne.s   .blk
        move.w  #-1,PLAYER_INV(a4)
        bra.s   .blk

; ---------------------------------------------------------------------------------------------------------------
; C: void move_player_a(struct game *g,struct player *p,struct player *o,int i,int *scroll)
; Player movement: input -> 1-px steps with terrain probes (left (12,23), right (24,23),
; up (16,15), down (16,27); shallow water = half speed), scroll requests, facing, streamed frame numbers.
; registers: a5 game, a4 player, a3 other player, d7 up, d6 dn, d5 lf, d4 rt, a2 = odd frame flag
move_player_a:
        movem.l d2-d7/a2-a5,-(sp)
        move.l  44(sp),a5
        move.l  48(sp),a4
        move.l  52(sp),a3
        ; inputs as 0/1 (read_pads stores C's !x, which clang -O0 leaves as $00FF)
        moveq   #0,d7
        tst.w   PLAYER_UP(a4)
        beq.s   .i1
        moveq   #1,d7
.i1:    moveq   #0,d6
        tst.w   PLAYER_DN(a4)
        beq.s   .i2
        moveq   #1,d6
.i2:    moveq   #0,d5
        tst.w   PLAYER_LF(a4)
        beq.s   .i3
        moveq   #1,d5
.i3:    moveq   #0,d4
        tst.w   PLAYER_RT(a4)
        beq.s   .i4
        moveq   #1,d4
.i4:
        clr.w   PLAYER_MOVING(a4)
        tst.w   PLAYER_INTANK(a4)
        beq.s   .nb
        tst.w   PLAYER_BURN(a4)
        beq.s   .nb
        moveq   #0,d7                   ; a burning tank does not move
        moveq   #0,d6
        moveq   #0,d5
        moveq   #0,d4
.nb:    move.w  GAME_FR(a5),d0
        and.w   #1,d0
        move.w  d0,a2                   ; odd
; ---- horizontal
        tst.w   d5
        beq.s   .tr
        move.w  #1,PLAYER_MOVING(a4)
        move.w  PLAYER_X(a4),d0
        add.w   #12,d0
        move.w  PLAYER_Y(a4),d1
        add.w   #23,d1
        bsr     stepok
        cmp.w   #1,d0
        beq.s   .l1
        cmp.w   #2,d0
        bne.s   .hc
        move.w  a2,d0
        beq.s   .hc
.l1:    subq.w  #1,PLAYER_X(a4)
        bra.s   .hc
.tr:    tst.w   d4
        beq.s   .hc
        move.w  #1,PLAYER_MOVING(a4)
        move.w  PLAYER_X(a4),d0
        add.w   #24,d0
        move.w  PLAYER_Y(a4),d1
        add.w   #23,d1
        bsr     stepok
        cmp.w   #1,d0
        beq.s   .r1
        cmp.w   #2,d0
        bne.s   .hc
        move.w  a2,d0
        beq.s   .hc
.r1:    addq.w  #1,PLAYER_X(a4)
.hc:    tst.w   PLAYER_X(a4)
        bpl.s   .hc1
        clr.w   PLAYER_X(a4)
.hc1:   cmp.w   #176,PLAYER_X(a4)
        ble.s   .vu
        move.w  #176,PLAYER_X(a4)
; ---- up
.vu:    tst.w   d7
        beq.s   .vd
        move.w  #1,PLAYER_MOVING(a4)
        move.w  PLAYER_X(a4),d0
        add.w   #16,d0
        move.w  PLAYER_Y(a4),d1
        add.w   #15,d1
        bsr     stepok
        cmp.w   #2,d0
        bne.s   .u1
        move.w  a2,d1
        bne.s   .u1
        moveq   #0,d0                   ; water: only every other frame
.u1:    tst.w   d0
        beq.s   .vd
        cmp.w   #SCROLL_LINE,PLAYER_Y(a4)
        ble.s   .usc
        subq.w  #1,PLAYER_Y(a4)
        bra.s   .vd
.usc:   cmp.w   #TOP_Y,PLAYER_Y(a4)     ; at the top limit UP does nothing (arcade $36ad: the top edge masks UP, so no scroll either)
        ble.s   .vd
        cmp.l   #14976,GAME_W(a5)
        bge.s   .vd
        tst.w   PLAYER_ON(a3)           ; the scroll stops while the other player is at the bottom edge (arcade $3773)
        beq.s   .usc1
        tst.w   PLAYER_WI(a3)           ; port: a player waiting below the screen or walking in does not hold the scroll back
        bne.s   .usc1
        tst.w   $FFB000+PERSIST_OVS
        beq.s   .bt1
        cmp.w   #BOTTOM_F,PLAYER_Y(a3)
        bra.s   .bt2
.bt1:   cmp.w   #BOTTOM,PLAYER_Y(a3)
.bt2:   blt.s   .usc1
        subq.w  #1,PLAYER_Y(a4)         ; scroll held by the partner: walk on up the screen (arcade; the Amiga stopped here)
        bra.s   .vd
.usc1:  move.l  60(sp),a0
        move.l  #1,(a0)
; ---- down
.vd:    tst.w   d6
        beq     .anim
        move.w  #1,PLAYER_MOVING(a4)
        move.w  PLAYER_X(a4),d0
        add.w   #16,d0
        move.w  PLAYER_Y(a4),d1
        add.w   #27,d1
        bsr     stepok
        cmp.w   #2,d0
        bne.s   .d1
        move.w  a2,d1
        bne.s   .d1
        moveq   #0,d0
.d1:    tst.w   d0
        beq     .anim
        cmp.w   #SCROLL_LINE,PLAYER_Y(a4)   ; arcade ($3749): DOWN at or below the scroll line backs the screen up, the player stays put
        blt.s   .dwk
        tst.w   PLAYER_ON(a3)
        beq.s   .db1
        tst.w   PLAYER_WI(a3)
        bne.s   .db1
        cmp.w   #TOP_Y,PLAYER_Y(a3)     ; not while the other player is at the top: the scroll would carry him off it
        ble.s   .dwk
.db1:   move.l  GAME_MAXW(a5),d0        ; at most BACK_MAX px behind the furthest point reached
        sub.l   #BACK_MAX,d0
        cmp.l   GAME_W(a5),d0
        bge.s   .dwk
        move.l  60(sp),a0
        move.l  #-1,(a0)
        bra.s   .anim
.dwk:   tst.w   $FFB000+PERSIST_OVS      ; otherwise walk down the screen (FULL: to the bottom edge)
        beq.s   .dw1
        cmp.w   #BOTTOM_F,PLAYER_Y(a4)
        bra.s   .dw2
.dw1:   cmp.w   #BOTTOM,PLAYER_Y(a4)
.dw2:   bge.s   .anim
        addq.w  #1,PLAYER_Y(a4)
        bra.s   .anim
; ---- animation counters and facing
.anim:  tst.w   PLAYER_MOVING(a4)
        beq.s   .fac
        addq.w  #1,PLAYER_MV(a4)
        move.w  PLAYER_MV(a4),d0
        and.w   #3,d0
        bne.s   .fac
        addq.w  #1,PLAYER_LJ(a4)
        cmp.w   #6,PLAYER_LJ(a4)
        blt.s   .fac
        clr.w   PLAYER_LJ(a4)
.fac:   move.w  PLAYER_MV(a4),d0
        lsr.w   #1,d0
        and.w   #$3fff,d0
        move.w  d0,PLAYER_WALK(a4)
        move.w  d4,d0
        sub.w   d5,d0                   ; ax = rt - lf
        move.w  d6,d1
        sub.w   d7,d1                   ; ay = dn - up
        move.w  d0,d2
        or.w    d1,d2
        beq.s   .frames                 ; stick released: keep facing
        addq.w  #1,d0
        addq.w  #1,d1
        move.w  d1,d2
        add.w   d1,d1
        add.w   d2,d1                   ; (ay+1)*3
        add.w   d0,d1                   ; + ax+1
        lea     t_dir(pc),a0
        moveq   #0,d0
        move.b  (a0,d1.w),d0
        move.w  d0,PLAYER_GDIR(a4)
; ---- streamed frame numbers
.frames:
        move.w  PLAYER_GDIR(a4),d3      ; d3 = gdir
        lea     t_leg6(pc),a0
        moveq   #0,d0
        move.b  (a0,d3.w),d0
        add.w   PLAYER_LJ(a4),d0
        tst.w   PLAYER_WET(a4)
        beq.s   .lw
        move.w  PLAYER_LJ(a4),d0        ; in water: splash frames 42/43 ($fb70)
        and.w   #1,d0
        add.w   #42,d0
.lw:    move.w  d0,PLAYER_LWANT(a4)
        moveq   #0,d0                   ; torso k: walk cycle 1,2,1,0 every 4 frames
        tst.w   PLAYER_MOVING(a4)
        beq.s   .tk
        move.w  PLAYER_MV(a4),d1
        lsr.w   #2,d1
        and.w   #3,d1
        lea     t_k(pc),a0
        move.b  (a0,d1.w),d0
.tk:    move.w  58(sp),d1               ; i
        mulu.w  #24,d1
        add.w   d1,d0
        move.w  d3,d1
        add.w   d1,d1
        add.w   d3,d1                   ; gdir*3
        add.w   d1,d0
        move.w  d0,PLAYER_TWANT(a4)
        tst.w   PLAYER_INTANK(a4)
        beq.s   .done
        lea     t_hs(pc),a0
        moveq   #0,d1
        move.b  (a0,d3.w),d1            ; hull set
        move.w  PLAYER_WALK(a4),d0
        lsr.w   #1,d0
        and.w   #3,d0
        cmp.w   #1,d1
        beq.s   .h2
        cmp.w   #2,d1
        bne.s   .h4
.h2:    and.w   #1,d0                   ; diagonal sets have 2 tread phases
.h4:    lsl.w   #2,d1
        add.w   d1,d0
        move.w  58(sp),d1
        lsl.w   #4,d1
        add.w   d1,d0
        move.w  d0,PLAYER_HWANT(a4)
        move.w  58(sp),d0
        lsl.w   #3,d0
        add.w   d3,d0
        move.w  d0,PLAYER_UWANT(a4)
.done:  movem.l (sp)+,d2-d7/a2-a5
        rts

t_dir:  dc.b    1,0,7, 2,0,6, 3,4,5     ; facing by (ay+1)*3+(ax+1): 0 up, 1 up-left, 2 left .. 7 up-right
t_leg6: dc.b    12,36,0,18,12,24,6,30   ; first legs frame of the set for each facing
t_k:    dc.b    1,2,1,0
t_hs:   dc.b    0,2,3,1,0,2,3,1         ; tank hull set by facing
        even

; ---------------------------------------------------------------------------------------------------------------
MAXE    equ 19
MAXEB   equ 12
MAXT    equ 3
MAXET   equ 2
MAXB    equ 4
NWO     equ 33
RED     equ $6000               ; tile word bits that select palette line 2 (sprites.s EORs line 1 in)
        xdef    world_shift_a
        xdef    soldiers_a
        xdef    hit_a
        xdef    kt_e_a
        xdef    items_a
        xref    drop

; rnd16: the game's 16-bit xorshift (same as C rnd()): d0.w = new value & $7fff. clobbers d1
rnd16:  move.w  $FF0040,d0
        bne.s   .r1
        move.w  #$ACE1,d0
.r1:    move.w  d0,d1
        lsl.w   #7,d1
        eor.w   d1,d0
        move.w  d0,d1
        lsr.w   #8,d1
        lsr.w   #1,d1
        eor.w   d1,d0
        move.w  d0,d1
        lsl.w   #8,d1
        eor.w   d1,d0
        move.w  d0,$FF0040
        and.w   #$7fff,d0
        rts

; C: void world_shift_a(struct game *g,int dy) - everything placed in the world moves with the scroll
world_shift_a:
        move.l  a2,-(sp)
        move.l  8(sp),a0
        move.w  14(sp),d0
        lea     GAME_TK+TANK_Y(a0),a1
        moveq   #MAXT-1,d1
.t:     add.w   d0,(a1)
        addq.l  #TANK_SIZE,a1
        dbra    d1,.t
        lea     GAME_ET+ETANK_Y(a0),a1
        moveq   #MAXET-1,d1
.et:    add.w   d0,(a1)
        lea     ETANK_SIZE(a1),a1
        dbra    d1,.et
        lea     GAME_E+ENEMY_Y(a0),a1
        moveq   #MAXE-1,d1
.e:     add.w   d0,(a1)
        lea     ENEMY_SIZE(a1),a1
        dbra    d1,.e
        lea     GAME_EB+EBUL_Y(a0),a1
        moveq   #MAXEB-1,d1
.eb:    add.w   d0,(a1)
        lea     EBUL_SIZE(a1),a1
        dbra    d1,.eb
        lea     GAME_IT+ITEM_Y(a0),a1
        moveq   #8-1,d1
.it:    add.w   d0,(a1)
        addq.l  #ITEM_SIZE,a1
        dbra    d1,.it
        lea     GAME_WO+WO_Y(a0),a1
        moveq   #NWO-1,d1
.wo:    add.w   d0,(a1)
        lea     WO_SIZE(a1),a1
        dbra    d1,.wo
        move.w  GAME_NXS(a0),d1
        beq.s   .noxs
        subq.w  #1,d1
        lea     GAME_XS+XS_Y(a0),a1
.xs:    add.w   d0,(a1)
        lea     XS_SIZE(a1),a1
        dbra    d1,.xs
.noxs:  lea     GAME_P(a0),a2
        moveq   #2-1,d1
.pl:    lea     PLAYER_B+BULLET_Y(a2),a1
        add.w   d0,(a1)
        add.w   d0,BULLET_SIZE(a1)
        add.w   d0,BULLET_SIZE*2(a1)
        add.w   d0,BULLET_SIZE*3(a1)
        add.w   d0,PLAYER_EX+EXPL_Y(a2)
        add.w   d0,PLAYER_BY(a2)
        lea     PLAYER_SIZE(a2),a2
        dbra    d1,.pl
        move.l  (sp)+,a2
        rts

; C: int hit_a(struct game *g,int k0,int bx8,int by8) - first soldier from index k0 hit by a shot at (bx8,by8):
; alive (on, not dying), |bx8 - x| < 14, y - 4 < by8 < y + 20. returns its index or -1
hit_a:  move.l  4(sp),a0
        move.w  10(sp),d0               ; k
        move.w  d0,d1
        mulu.w  #ENEMY_SIZE,d1
        lea     GAME_E(a0,d1.w),a0
        move.l  d2,-(sp)
.h:     cmp.w   #MAXE,d0
        bge.s   .no
        tst.w   ENEMY_ON(a0)
        beq.s   .n
        tst.w   ENEMY_SHOOT(a0)
        bne.s   .n
        move.w  18(sp),d1               ; bx8 (+4 for the saved d2)
        sub.w   ENEMY_X(a0),d1
        bpl.s   .a
        neg.w   d1
.a:     cmp.w   #14,d1
        bge.s   .n
        move.w  22(sp),d1               ; by8
        move.w  ENEMY_Y(a0),d2
        subq.w  #4,d2
        cmp.w   d2,d1
        ble.s   .n
        add.w   #24,d2
        cmp.w   d2,d1
        blt.s   .yes
.n:     lea     ENEMY_SIZE(a0),a0
        addq.w  #1,d0
        bra.s   .h
.no:    moveq   #-1,d0
.yes:   ext.l   d0
        move.l  (sp)+,d2
        rts

; C: int items_a(struct game *g,int px,int py) - bit k set for each pickup k the player at (px,py) touches:
; |ix + 8 - (px + 16)| < 16 and |iy + 8 - (py + 12)| < 16
items_a:
        move.l  4(sp),a0
        lea     GAME_IT(a0),a0
        move.l  d2,-(sp)
        moveq   #0,d0
        moveq   #0,d2                   ; k
.i:     tst.w   ITEM_ON(a0)
        beq.s   .in
        move.w  ITEM_X(a0),d1
        subq.w  #8,d1
        sub.w   14(sp),d1
        bpl.s   .ia
        neg.w   d1
.ia:    cmp.w   #16,d1
        bge.s   .in
        move.w  ITEM_Y(a0),d1
        subq.w  #4,d1
        sub.w   18(sp),d1
        bpl.s   .ib
        neg.w   d1
.ib:    cmp.w   #16,d1
        bge.s   .in
        bset    d2,d0
.in:    addq.l  #ITEM_SIZE,a0
        addq.w  #1,d2
        cmp.w   #8,d2
        blt.s   .i
        move.l  (sp)+,d2
        rts

; ---------------------------------------------------------------------------------------------------------------
; C: void soldiers_a(struct game *g) - the 30 Hz soldier loop (death animation, AI $a7d6 at 2 px per tick,
; terrain at the feet, frames, scroll-off, contact with either player).
; a5 game, a4 soldier, d7 count, d6 red palette bits (0 or RED), d5 walking
soldiers_a:
        movem.l d2-d7/a2-a5,-(sp)
        move.l  44(sp),a5
        lea     GAME_E(a5),a4
        moveq   #MAXE-1,d7
.loop:  tst.w   ENEMY_ON(a4)
        beq     .next
        addq.w  #1,ENEMY_T(a4)
        moveq   #0,d6
        move.w  ENEMY_ON(a4),d0
        cmp.w   #2,d0
        blt.s   .nr
        cmp.w   #5,d0
        bgt.s   .nr
        move.w  #RED,d6                 ; slots 2-5 are red soldiers
.nr:    move.w  ENEMY_SHOOT(a4),d0
        bne.s   .dying
        cmp.w   #9,ENEMY_ON(a4)         ; gunners / bazooka soldiers: AI in C (b3.c), but the contact test ($b63e, records 0-18) still applies
        bge     .bounds
        bra.s   .alive
.dying:
; dying: 8 frames, 2 ticks each; blue ones drift up; red ones drop an item at the end
        subq.w  #1,d0
        asr.w   #1,d0
        cmp.w   #7,d0
        ble.s   .d7
        moveq   #7,d0
.d7:    add.w   d0,d0
        lea     t_bd(pc),a0
        move.w  (a0,d0.w),d1
        or.w    d6,d1
        move.w  d1,ENEMY_FR(a4)
        lea     t_bld(pc),a0
        move.w  (a0,d0.w),d1
        or.w    d6,d1
        tst.w   ENEMY_WET(a4)
        beq.s   .dlg
        move.w  #S_WL0,d1               ; dying in water: the legs stay covered by the splash (as for the player, $fb70)
        btst    #1,d0
        beq.s   .dwl
        move.w  #S_WL1,d1
.dwl:   or.w    d6,d1
.dlg:   move.w  d1,ENEMY_LG(a4)
        tst.w   d6
        bne.s   .dr
        subq.w  #1,ENEMY_Y(a4)
.dr:    addq.w  #1,ENEMY_SHOOT(a4)
        cmp.w   #16,ENEMY_SHOOT(a4)
        ble     .next
        tst.w   d6
        beq.s   .off
        move.w  ENEMY_Y(a4),d0          ; drop(g,x+8,y)
        ext.l   d0
        move.l  d0,-(sp)
        move.w  ENEMY_X(a4),d0
        addq.w  #8,d0
        ext.l   d0
        move.l  d0,-(sp)
        move.l  a5,-(sp)
        jsr     drop
        lea     12(sp),sp
.off:   clr.w   ENEMY_ON(a4)
        bra     .next
; alive ($a7d6): advance while steps last (30); then, with ammo, stand and shoot; with none, keep walking until blocked (re-arm 3 shots and
; turn around: advancing <-> retreating up the screen, $ae98)
; d5 = 0 standing, 1 walking with steps left (a blocked step is undone), 2 walking on without steps
.alive: clr.w   ENEMY_SP(a4)
        moveq   #1,d5
        tst.w   ENEMY_STEPS(a4)
        ble.s   .nost
        subq.w  #1,ENEMY_STEPS(a4)
        bra     .walk
.nost:  moveq   #2,d5
        tst.w   ENEMY_AMMO(a4)
        ble     .walk
        moveq   #0,d5
        bsr     rnd16                   ; 1/32 per tick
        and.w   #31,d0
        bne     .stand
        bsr     rnd16                   ; shot kind: left 4/16, right 3/16, down 9/16 (two draws of &3 in the original)
        and.w   #15,d0
        moveq   #3,d4
        cmp.w   #7,d0
        bge.s   .cls
        moveq   #2,d4
        cmp.w   #4,d0
        bge.s   .cls
        moveq   #1,d4
.cls:   lea     GAME_EB(a5),a0
        moveq   #0,d1
.ebl:   cmp.w   #MAXEB,d1
        bge     .stand                  ; no free bullet slot: no shot, no ammo used
        tst.w   EBUL_ON(a0)
        beq.s   .ebf
        lea     EBUL_SIZE(a0),a0
        addq.w  #1,d1
        bra.s   .ebl
.ebf:   move.w  #1,EBUL_ON(a0)
        move.w  #1,$FF0078                ; sound: a soldier shot this tick (played once by C)
        move.w  ENEMY_X(a4),d0
        addq.w  #8,d0
        move.w  d0,EBUL_X(a0)
        move.w  ENEMY_Y(a4),d0
        addq.w  #8,d0
        move.w  d0,EBUL_Y(a0)
        move.w  #60,EBUL_RG(a0)
        moveq   #0,d0                   ; dx: left -4, right +4, down 0
        cmp.w   #1,d4
        bne.s   .dx1
        moveq   #-4,d0
.dx1:   cmp.w   #2,d4
        bne.s   .dx2
        moveq   #4,d0
.dx2:   move.w  d0,EBUL_DX(a0)
        add.w   d1,d1
        lea     GAME_EBDY(a5),a0
        move.w  #4,(a0,d1.w)
        lea     GAME_EBT(a5),a0
        move.w  #S_PB0,(a0,d1.w)        ; tile of this shot
        tst.w   d6                      ; blue soldiers throw a grenade 1/16 of the time (type 1: explodes at the end of its range)
        bne.s   .nog0
        move.l  d1,-(sp)
        bsr     rnd16
        move.l  (sp)+,d1
        and.w   #15,d0
        bne.s   .nog0
        move.w  d1,d3
        lsr.w   #1,d3
        mulu.w  #EBUL_SIZE,d3
        lea     GAME_EB(a5),a0
        adda.w  d3,a0
        move.w  #7,EBUL_ON(a0)
        lea     GAME_EBT(a5),a0
        move.w  #S_EG0,(a0,d1.w)
        bra.s   .nogr
.nog0:  tst.w   GAME_DEMO(a5)           ; attract demo (arcade): the plain bullet is off, the soldier still shoots (pose, round used), grenades below stay
        beq.s   .nogr
        tst.w   GAME_REC(a5)            ; recording or playing back a recorded demo: the bullets stay on
        bne.s   .nogr
        move.w  d1,d3
        lsr.w   #1,d3
        mulu.w  #EBUL_SIZE,d3
        lea     GAME_EB(a5),a0
        adda.w  d3,a0
        clr.w   EBUL_ON(a0)
        clr.w   $FF0078                 ; no gun sound either
.nogr:  move.w  d4,ENEMY_SP(a4)         ; shot pose, this tick only
        subq.w  #1,ENEMY_AMMO(a4)
        bra     .stand
.walk:  suba.l   a2,a2                  ; a2 = effective mode: 0 advancing, 1 retreating
        cmp.w   #1,d5
        bne.s   .wm1
        bra.s   .wm0                    ; steps phase: always advancing (original $a7fe-$a95c never reads the mode byte, only the ammo-0 phase $ae98 does)
.wm1:   tst.w   ENEMY_MD(a4)
        beq.s   .wm0
        addq.w  #1,a2
.wm0:   moveq   #2,d0                   ; dy: +2 advancing, -2 retreating
        move.w  a2,d1
        tst.w   d1
        beq.s   .wfw
        moveq   #-2,d0
.wfw:   add.w   d0,ENEMY_Y(a4)
        moveq   #0,d2                   ; dx: dir 1 -2, dir 2 +2 (mirrored when retreating)
        move.w  ENEMY_DIR(a4),d1
        cmp.w   #1,d1
        bne.s   .wx2
        moveq   #-2,d2
.wx2:   cmp.w   #2,d1
        bne.s   .wx3
        moveq   #2,d2
.wx3:   move.w  a2,d3
        tst.w   d3
        beq.s   .wx4
        neg.w   d2
.wx4:   add.w   d2,ENEMY_X(a4)
; terrain at the feet ($a838/$a840)
        move.w  ENEMY_X(a4),d0
        add.w   #16,d0
        move.w  ENEMY_Y(a4),d1
        add.w   #23,d1
        bsr     terr
        move.w  d0,d4
        btst    #0,d4
        beq.s   .nblk
        cmp.w   #2,d5
        beq.s   .cblk
        subq.w  #2,ENEMY_Y(a4)          ; step back and stop (steps phase: always advancing)
        move.w  ENEMY_DIR(a4),d0
        cmp.w   #1,d0
        bne.s   .b2
        addq.w  #2,ENEMY_X(a4)
.b2:    cmp.w   #2,d0
        bne.s   .b3
        subq.w  #2,ENEMY_X(a4)
.b3:    clr.w   ENEMY_STEPS(a4)
        bra.s   .nblk
.cblk:  move.w  #3,ENEMY_AMMO(a4)       ; blocked while out of ammo: 3 more shots, then walk the other way (no step back)
        eori.w  #1,ENEMY_MD(a4)
        movea.w ENEMY_MD(a4),a2         ; (the walking frame below uses the new mode)
.nblk:  clr.w   ENEMY_WET(a4)
        btst    #2,d4
        beq.s   .nwet
        move.w  #1,ENEMY_WET(a4)
; walking frames: torso k = 1,2,1,0 by (t>>1)&3, legs j = q+1; set = dir (+3 when retreating)
.nwet:  move.w  ENEMY_T(a4),d0
        asr.w   #1,d0
        and.w   #3,d0                   ; q
        lea     t_ks(pc),a0
        moveq   #0,d1
        move.b  (a0,d0.w),d1            ; k
        move.w  ENEMY_DIR(a4),d2
        move.w  a2,d3
        tst.w   d3
        beq.s   .s1
        addq.w  #3,d2
.s1:    move.w  d2,d3
        add.w   d2,d2
        add.w   d3,d2
        add.w   d1,d2
        add.w   d2,d2
        lea     t_bw(pc),a0
        move.w  (a0,d2.w),d1
        or.w    d6,d1
        move.w  d1,ENEMY_FR(a4)
        addq.w  #1,d0
        and.w   #3,d0                   ; lj
        move.w  ENEMY_DIR(a4),d2
        move.w  a2,d3
        tst.w   d3
        beq.s   .s2
        addq.w  #3,d2
.s2:    lsl.w   #2,d2
        add.w   d0,d2
        add.w   d2,d2
        lea     t_bl(pc),a0
        move.w  (a0,d2.w),d1
        or.w    d6,d1
        move.w  d1,ENEMY_LG(a4)
        tst.w   ENEMY_WET(a4)
        beq.s   .bounds
        move.w  #S_WL0,d1               ; wading
        btst    #0,d0
        beq.s   .wl0
        move.w  #S_WL1,d1
.wl0:   or.w    d6,d1
        move.w  d1,ENEMY_LG(a4)
        bra.s   .bounds
; standing: pose 0 down, 1 left, 2 right = the shot just fired, else the walking direction ($a9b2..$aafe)
.stand: move.w  ENEMY_SP(a4),d0
        beq.s   .sdir
        cmp.w   #3,d0
        bne.s   .spc
        moveq   #0,d0
        bra.s   .spc
.sdir:  move.w  ENEMY_DIR(a4),d0
.spc:   add.w   d0,d0                   ; word index
        tst.w   d6
        bne.s   .sred
        lea     t_stb(pc),a0
        move.w  (a0,d0.w),ENEMY_FR(a4)
        lea     t_stl(pc),a0
        move.w  (a0,d0.w),d1
        bra.s   .slg
.sred:  move.w  d0,d2
        move.w  d0,d3
        add.w   d0,d0
        add.w   d3,d0
        addq.w  #2,d0                   ; (pose*3+1)*2: the middle frame of the walking set
        lea     t_bw(pc),a0
        move.w  (a0,d0.w),d1
        or.w    d6,d1
        move.w  d1,ENEMY_FR(a4)
        lea     t_rls(pc),a0
        tst.w   ENEMY_SP(a4)
        bne.s   .sr2
        lea     t_rld(pc),a0
.sr2:   move.w  (a0,d2.w),d1
        or.w    d6,d1
.slg:   tst.w   ENEMY_WET(a4)
        bne.s   .bounds                 ; standing in water keeps the splash
        move.w  d1,ENEMY_LG(a4)
.bounds:
        cmp.w   #232,ENEMY_Y(a4)
        bgt     .off
        move.w  #-88,d0                 ; top limit: 48 px more than before so scrolling back (at most 48 px) finds them again
        cmp.w   ENEMY_Y(a4),d0
        bgt     .off
        cmp.w   #-8,ENEMY_X(a4)
        blt     .off
        cmp.w   #208,ENEMY_X(a4)
        bgt     .off
; contact: a tank runs the soldier over, a soldier on foot costs a life
        lea     GAME_P(a5),a3
        moveq   #2-1,d4
.pc:    tst.w   PLAYER_ON(a3)
        beq.s   .pn
        tst.w   PLAYER_INV(a3)
        bne.s   .pn
        move.w  ENEMY_X(a4),d0
        sub.w   PLAYER_X(a3),d0
        bpl.s   .c1
        neg.w   d0
.c1:    cmp.w   #12,d0
        bge.s   .pn
        move.w  ENEMY_Y(a4),d0
        subq.w  #4,d0
        sub.w   PLAYER_Y(a3),d0
        bpl.s   .c2
        neg.w   d0
.c2:    cmp.w   #16,d0
        bge.s   .pn
        tst.w   PLAYER_INTANK(a3)
        beq.s   .pk
        tst.w   ENEMY_SHOOT(a4)         ; kill_enemy
        bne.s   .next
        move.w  #1,ENEMY_SHOOT(a4)
        add.l   #100,PLAYER_SCORE(a3)
        bra.s   .next
.pk:    clr.w   ENEMY_ON(a4)
        move.w  #-1,PLAYER_INV(a3)
        bra.s   .next
.pn:    lea     PLAYER_SIZE(a3),a3
        dbra    d4,.pc
.next:  lea     ENEMY_SIZE(a4),a4
        dbra    d7,.loop
        movem.l (sp)+,d2-d7/a2-a5
        rts

t_bw:   dc.w    S_BW0,S_BW1,S_BW2,S_BW3,S_BW4,S_BW5,S_BW6,S_BW7,S_BW8,S_BW9,S_BW10,S_BW11,S_BW12,S_BW13,S_BW14,S_BW15,S_BW16,S_BW17
t_bl:   dc.w    S_BL0,S_BL1,S_BL2,S_BL3,S_BL4,S_BL5,S_BL6,S_BL7,S_BL8,S_BL9,S_BL10,S_BL11,S_BL12,S_BL13,S_BL14,S_BL15,S_BL16,S_BL17,S_BL18,S_BL19,S_BL20,S_BL21,S_BL22,S_BL23
t_stb:  dc.w    S_BST,S_BSL,S_BSR
t_stl:  dc.w    S_BLS,S_BLSL,S_BLSR
t_rls:  dc.w    S_BL0,S_BL5,S_BL9
t_rld:  dc.w    S_BL0,S_BL4,S_BL9
t_bd:   dc.w    S_BD0,S_BD1,S_BD2,S_BD3,S_BD4,S_BD5,S_BD6,S_BD7
t_bld:  dc.w    S_BLD0,S_BLD1,S_BLD2,S_BLD3,S_BLD4,S_BLD5,S_BLD6,S_BLD7
t_ks:   dc.b    1,2,1,0
        even

; ---------------------------------------------------------------------------------------------------------------
; C: void mem_copy(void *dst,const void *src,int nbytes)   byte copy
        xdef    mem_copy
mem_copy:
        move.l  4(sp),a0
        move.l  8(sp),a1
        move.l  12(sp),d0
        subq.l  #1,d0
        bmi.s   .e
.l:     move.b  (a1)+,(a0)+
        subq.l  #1,d0
        bpl.s   .l
.e:     rts
; C: void mem_zero(void *dst,int nwords)   word clear
        xdef    mem_zero
mem_zero:
        move.l  4(sp),a0
        move.l  8(sp),d0
        subq.l  #1,d0
        bmi.s   .e
.l:     clr.w   (a0)+
        subq.l  #1,d0
        bpl.s   .l
.e:     rts

; ---------------------------------------------------------------------------------------------------------------
; Terrain pool bookkeeping for plane B's 16-row ring (main28.c "terrain streaming"): TREF = reference count per cell id, TSLOT = pool slot
; per resident id, TFREE = stack of free slots (GAME_TFTOP), TLBUF = the 13 tiles of the row.
TREF    equ $FF7200
TSLOT   equ $FF8200
TFREE   equ $FF9200
TLBUF   equ $FF9800
NT      equ 464                 ; tiles per set in arr_t2c (gdata.h NT)
        xdef    row_in_a
        xdef    row_out_a
        xref    arr_map
        xref    arr_t2c
        xref    arr_terrain
        xref    row_tiles

; fill_tl: a5 = game, d7.w = row -> TLBUF = the 13 tiles drawn there now. clobbers d0,d1,a0,a1
fill_tl:
        lea     arr_map,a0
        move.w  d7,d0
        mulu.w  #26,d0
        adda.l  d0,a0
        lea     TLBUF,a1
        moveq   #12,d1
.c:     move.w  (a0)+,(a1)+
        dbra    d1,.c
        lea     arr_raw,a0
        move.w  d7,d0
        mulu.w  #13,d0
        adda.l  d0,a0
        moveq   #12,d1
.w:     cmp.b   #$ec,(a0)+              ; a wall token in this row: the C path knows which walls are gone
        bhi.s   .slow
        dbra    d1,.w
        tst.w   GAME_FDES(a5)
        beq.s   .ok
        cmp.w   #805,d7
        blt.s   .ok
.slow:  pea     TLBUF
        moveq   #0,d0
        move.w  d7,d0
        move.l  d0,-(sp)
        move.l  a5,-(sp)
        jsr     row_tiles
        lea     12(sp),sp
.ok:    rts

; C: void row_out_a(struct game *g,int r): the row leaves the plane: cells whose count reaches 0 free their slot
row_out_a:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  48(sp),a5
        move.l  52(sp),d7
        tst.l   d7
        bmi     .done
        cmp.l   #951,d7
        blt.s   .rok
        move.l  #950,d7                 ; rows above the map repeat the last row (the end screen shows buildings and carpet to the top)
.rok:   bsr     fill_tl
        lea     arr_t2c,a2
        cmp.w   #SET2_ROW,d7
        blt.s   .s1
        lea     NT*8(a2),a2
.s1:    lea     TLBUF,a3
        lea     TREF,a4
        moveq   #12,d6
.t:     move.w  (a3)+,d0
        lsl.w   #3,d0
        lea     (a2,d0.w),a0
        moveq   #3,d5
.k:     move.w  (a0)+,d0
        and.w   #$7ff,d0
        beq.s   .nk
        add.w   d0,d0
        move.w  (a4,d0.w),d1
        subq.w  #1,d1
        move.w  d1,(a4,d0.w)
        bne.s   .nk
        lea     TSLOT,a1
        move.w  (a1,d0.w),d2
        tst.w   GAME_XP(a5)             ; start picture gone: the gate slots lent to the pool are not given back
        beq.s   .push
        cmp.w   #S_GC,d2
        blo.s   .push
        cmp.w   #S_GC+168,d2
        blo.s   .nk
.push:  move.w  GAME_TFTOP(a5),d3
        add.w   d3,d3
        lea     TFREE,a1
        move.w  d2,(a1,d3.w)
        addq.w  #1,GAME_TFTOP(a5)
.nk:    dbra    d5,.k
        dbra    d6,.t
.done:  movem.l (sp)+,d2-d7/a2-a6
        rts

; C: void row_in_a(struct game *g,int r): the row enters the plane: new cells are copied into free slots, then the 2 name rows are written
row_in_a:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  48(sp),a5
        move.l  52(sp),d7
        lea     $C00000,a6
        move.w  d7,d4
        and.w   #15,d4
        moveq   #15,d0
        sub.w   d4,d0
        move.w  d0,d4                   ; d4 = ring row (15 - r&15)
        tst.l   d7
        bmi     .blank
        cmp.l   #951,d7
        blt.s   .rok
        move.l  #950,d7
.rok:   bsr     fill_tl
        lea     arr_t2c,a2
        cmp.w   #SET2_ROW,d7
        blt.s   .s1
        lea     NT*8(a2),a2
.s1:    lea     TLBUF,a3
        lea     TREF,a4
        moveq   #12,d6
.t:     move.w  (a3)+,d0
        lsl.w   #3,d0
        lea     (a2,d0.w),a0
        moveq   #3,d5
.k:     move.w  (a0)+,d0
        and.w   #$7ff,d0
        beq     .nk
        add.w   d0,d0
        move.w  (a4,d0.w),d1
        addq.w  #1,d1
        move.w  d1,(a4,d0.w)
        cmp.w   #1,d1
        bne     .nk
        subq.w  #1,GAME_TFTOP(a5)       ; new cell: pop a free slot, record it, copy the 8 longs
        move.w  GAME_TFTOP(a5),d3
        add.w   d3,d3
        lea     TFREE,a1
        move.w  (a1,d3.w),d2
        lea     TSLOT,a1
        move.w  d2,(a1,d0.w)
        lsl.w   #5,d2                   ; VRAM byte address (slots above 511 reach past 16 KB: address bits 14-15 go into the low word of the command)
        moveq   #0,d1
        move.w  d2,d1
        and.w   #$3FFF,d1
        swap    d1
        lsr.w   #7,d2
        lsr.w   #7,d2
        or.w    d2,d1
        or.l    #$40000000,d1
        move.l  d1,4(a6)
        lsr.w   #1,d0
        moveq   #0,d1
        move.w  d0,d1
        lsl.l   #5,d1
        lea     arr_terrain,a1
        adda.l  d1,a1
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
        move.l  (a1)+,(a6)
.nk:    dbra    d5,.k
        dbra    d6,.t
        moveq   #0,d5                   ; pass 2: name rows cy = 0, 1
.cy:    move.w  d4,d0
        add.w   d0,d0
        add.w   d5,d0
        lsl.w   #7,d0
        add.w   #$E000,d0               ; plane B
        and.w   #$3fff,d0
        moveq   #0,d1
        move.w  d0,d1
        swap    d1
        or.l    #$40000003,d1
        move.l  d1,4(a6)
        lea     TLBUF,a3
        lea     TSLOT,a1
        moveq   #12,d6
.nt:    move.w  (a3)+,d0
        lsl.w   #3,d0
        lea     (a2,d0.w),a0
        move.w  d5,d0
        lsl.w   #2,d0                   ; cy*2 entries = cy*4 bytes
        adda.w  d0,a0
        moveq   #1,d3
.nw:    move.w  (a0)+,d0
        move.w  d0,d1
        and.w   #$f800,d1
        and.w   #$7ff,d0
        beq.s   .nz
        add.w   d0,d0
        or.w    (a1,d0.w),d1
.nz:    move.w  d1,(a6)
        dbra    d3,.nw
        dbra    d6,.nt
        addq.w  #1,d5
        cmp.w   #2,d5
        blt     .cy
        bra.s   .done
.blank: moveq   #0,d5
.bl:    move.w  d4,d0
        add.w   d0,d0
        add.w   d5,d0
        lsl.w   #7,d0
        add.w   #$E000,d0
        and.w   #$3fff,d0
        moveq   #0,d1
        move.w  d0,d1
        swap    d1
        or.l    #$40000003,d1
        move.l  d1,4(a6)
        moveq   #25,d3
.bz:    move.w  #0,(a6)
        dbra    d3,.bz
        addq.w  #1,d5
        cmp.w   #2,d5
        blt.s   .bl
.done:  movem.l (sp)+,d2-d7/a2-a6
        rts


; C: int kt_e_a(struct game *g,int px,int py) - every live soldier (not dying) whose 24x20 box overlaps the 16x16 explosion piece at (px,py)
; starts its death (shoot=1); returns how many. Box rule of $a6bc: -12 <= px-x <= 23, -12 <= py-y <= 19.
kt_e_a: move.l  4(sp),a0
        lea     GAME_E(a0),a0
        movem.l d2-d4,-(sp)
        move.w  22(sp),d0               ; px (4+12 saved, word of a long)
        move.w  26(sp),d1               ; py
        moveq   #0,d3
        moveq   #MAXE-1,d2
.l:     tst.w   ENEMY_ON(a0)
        beq.s   .n
        tst.w   ENEMY_SHOOT(a0)
        bne.s   .n
        move.w  d0,d4
        sub.w   ENEMY_X(a0),d4
        cmp.w   #-12,d4
        blt.s   .n
        cmp.w   #23,d4
        bgt.s   .n
        move.w  d1,d4
        sub.w   ENEMY_Y(a0),d4
        cmp.w   #-12,d4
        blt.s   .n
        cmp.w   #19,d4
        bgt.s   .n
        move.w  #1,ENEMY_SHOOT(a0)
        addq.w  #1,d3
.n:     lea     ENEMY_SIZE(a0),a0
        dbra    d2,.l
        moveq   #0,d0
        move.w  d3,d0
        movem.l (sp)+,d2-d4
        rts

; ---------------------------------------------------------------------------------------------------------------
; C: void ai_scan_a(struct game *g,int y,int blk,short *out) - attract demo AI (demoai.c ai_scan): per map column c (x = 16c+8) the bits
;   1 / 2 / 4 = attr & blk at lines y+15 / y-1 / y-17 (the up probe and 1, 2 cells ahead), 8 = attr & blk at the feet line y+23,
;   16 = water (attr & 6) at y+15 or y-1. Reads the collision map directly (terr only for wall bytes, which may be blown up).
ai_scan_a:
        movem.l d2-d7/a2-a6,-(sp)       ; 11 registers: arguments from 48(sp)
        move.l  48(sp),a5
        move.w  54(sp),d4
        move.w  58(sp),a6               ; blk
        move.l  60(sp),a2
        move.l  a2,a1
        moveq   #12,d0
.scl:   clr.w   (a1)+
        dbra    d0,.scl
        add.w   #15,d4
        moveq   #1,d5
        moveq   #16,d6
        bsr.s   .srow
        sub.w   #16,d4
        moveq   #2,d5
        bsr.s   .srow
        sub.w   #16,d4
        moveq   #4,d5
        moveq   #0,d6
        bsr.s   .srow
        add.w   #40,d4
        moveq   #8,d5
        bsr.s   .srow
        movem.l (sp)+,d2-d7/a2-a6
        rts
; one line: d4 = screen y, d5 = blocked bit, d6 = water bit (0 none); a2 = out, a6 = blk
.srow:  move.l  GAME_W(a5),d2
        add.l   #223,d2
        move.w  d4,d1
        ext.l   d1
        sub.l   d1,d2
        bmi.s   .srz
        lsr.l   #4,d2
        cmp.l   #951,d2
        bge.s   .srz
        lea     arr_attr,a4
        cmp.w   #SET2_ROW,d2
        blt.s   .ss1
        lea     256(a4),a4
.ss1:   mulu.w  #13,d2
        lea     $FF4000,a3
        adda.l  d2,a3
        move.l  a2,a1
        moveq   #0,d7
.src:   moveq   #0,d1
        move.b  (a3)+,d1
        moveq   #0,d0
        cmp.b   #$ec,d1
        bhi.s   .srw
        move.b  (a4,d1.w),d0
        bra.s   .sra
.srw:   move.w  d7,d0                   ; wall byte: terr knows whether it was blown up
        lsl.w   #4,d0
        addq.w  #8,d0
        move.w  d4,d1
        bsr     terr
.sra:   move.w  a6,d1
        and.w   d0,d1
        beq.s   .srb
        or.w    d5,(a1)
.srb:   and.w   #6,d0
        beq.s   .srn
        or.w    d6,(a1)
.srn:   addq.l  #2,a1
        addq.w  #1,d7
        cmp.w   #13,d7
        blt.s   .src
.srz:   rts

; C: void ai_enemies_a(struct game *g,int px,int py,short *q) - attract demo AI (demoai.c ai_think_enemies): target and too-close soldier.
;   q in: 0 current target, 1 target given up on, 2 mode (0 player 1, 1 player 2), 3 the other player's target, 4 the other player's x, 5 side;
;   out: 6 best target (-1 none), 7 its score, 8 the nearest soldier inside |dx| < 22, -32 < dy < 28 (-1 none).
ai_enemies_a:
        movem.l d2-d7/a2-a4,-(sp)       ; 9 registers: arguments from 40(sp)
        move.l  40(sp),a0
        lea     GAME_E(a0),a4
        move.w  46(sp),d4
        move.w  50(sp),d5
        move.l  52(sp),a2
        move.w  #-1,12(a2)
        move.w  #30000,14(a2)
        move.w  #-1,16(a2)
        move.w  #30000,a3               ; nearest too-close distance
        moveq   #0,d7
.ael:   tst.w   ENEMY_ON(a4)
        beq     .aen
        tst.w   ENEMY_SHOOT(a4)
        bne     .aen
        move.w  ENEMY_Y(a4),d1
        cmp.w   #-14,d1
        blt     .aen
        cmp.w   #204,d1
        bgt     .aen
        move.w  ENEMY_X(a4),d0
        cmp.w   #-8,d0
        blt     .aen
        cmp.w   #196,d0
        bgt     .aen
        sub.w   d4,d0                   ; dx
        sub.w   d5,d1                   ; dy
        move.w  d0,d2
        bpl.s   .aa1
        neg.w   d2                      ; adx
.aa1:   move.w  d1,d3
        bpl.s   .aa2
        neg.w   d3                      ; ady
.aa2:   move.w  d2,d6
        add.w   d3,d6                   ; s = adx + ady
        cmp.w   #22,d2
        bge.s   .and
        cmp.w   #-32,d1
        ble.s   .and
        cmp.w   #28,d1
        bge.s   .and
        cmpa.w  d6,a3
        ble.s   .and
        movea.w d6,a3
        move.w  d7,16(a2)
.and:   cmp.w   #72,d1
        bgt.s   .aen
        cmp.w   #-104,d1
        blt.s   .aen
        cmp.w   #112,d2
        bgt.s   .aen
        cmp.w   2(a2),d7
        beq.s   .aen
        tst.w   d1
        ble.s   .ab1
        add.w   #24,d6
.ab1:   cmp.w   (a2),d7
        bne.s   .ab2
        sub.w   #12,d6
.ab2:   tst.w   4(a2)
        bne.s   .ap2
        cmp.w   #-8,d1                  ; player 1: soldiers ahead in his lane first
        bge.s   .ab3
        cmp.w   #40,d2
        bge.s   .ab3
        sub.w   #10,d6
        bra.s   .ab3
.ap2:   cmp.w   6(a2),d7                ; player 2: not the other player's target, his own side first
        bne.s   .ap3
        add.w   #40,d6
.ap3:   move.w  ENEMY_X(a4),d0
        tst.w   10(a2)
        bmi.s   .ap4
        cmp.w   8(a2),d0
        ble.s   .ab3
        sub.w   #20,d6
        bra.s   .ab3
.ap4:   cmp.w   8(a2),d0
        bge.s   .ab3
        sub.w   #20,d6
.ab3:   cmp.w   14(a2),d6
        bge.s   .aen
        move.w  d6,14(a2)
        move.w  d7,12(a2)
.aen:   lea     ENEMY_SIZE(a4),a4
        addq.w  #1,d7
        cmp.w   #MAXE,d7
        blt     .ael
        movem.l (sp)+,d2-d7/a2-a4
        rts

; level-6 vertical interrupt: count frames at $FF0060 (the main loop compares the count before and after its work)
vint_a: addq.w  #1,$FF0060
        rte
