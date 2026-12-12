#include "gdata.h"
#include "font.h"
#include "game.h"
#define VDP_DATA (*(volatile u16*)0xC00000)
#define VDP_DATA32 (*(volatile u32*)0xC00000)
#define VDP_CTRL (*(volatile u16*)0xC00004)
#define VDP_CTRL32 (*(volatile u32*)0xC00004)
#define VDP_HV (*(volatile u16*)0xC00008)
#define VRAM_W(a) (0x40000000u | (((a)&0x3FFFu)<<16) | (((a)>>14)&3u))
#define VRAM_R(a) ((((a)&0x3FFFu)<<16) | (((a)>>14)&3u))
#define CRAM_W(a) (0xC0000000u | (((a)&0x3FFFu)<<16))
#define VSRAM_W(a) (0x40000010u | (((a)&0x3FFFu)<<16))
#define PAD1_DATA (*(volatile u8*)0xA10003)
#define PAD2_DATA (*(volatile u8*)0xA10005)
#define PAD1_CTRL (*(volatile u8*)0xA10009)
#define PAD2_CTRL (*(volatile u8*)0xA1000B)
#define PLANE_B 0xE000
#define SPR_TAB 0xD000
#define HBR(r) (((r)<<4)-((r)<<1))   /* row * 14 (no multiplication: the 68000 has no 32-bit multiply) */
#define HB ((volatile u16*)0xFF2000)   /* level start: the side bands' plane A cells while the grey cover sits there (14 words per row, see put_char) */
#define HSCR    0xD400
#define SCROLL_LINE 110   /* a player walking up past this line scrolls the screen */
#define BOTTOM 190        /* lowest player position */
#define BOTTOM_F 199      /* lowest player position with OVERSCAN FULL (hot.s has the same number): the figure reaches the bottom edge */
#define BOTTOMX (PS->ovs ? BOTTOM_F : BOTTOM)
#define TOP_Y 6           /* highest player position (7 px above the figure, matching the 7 px below it at BOTTOM) */
static void reset(void);
extern void mem_copy(void *dst,const void *src,int nbytes); extern void mem_zero(void *dst,int nwords);
static void halt(void){ for(;;); }
/* level 6 (vertical interrupt): only counts frames at $FF0060, so the main loop can tell exactly when its work ran past VBlank */
#define VBCOUNT (*(volatile u16*)0xFF0060)
extern void vint_a(void);   /* hot.s */
__attribute__((section(".vectors"))) const u32 vectors[64] = { 0x01000000u, (u32)reset, [2 ... 29] = (u32)halt, (u32)vint_a, [31 ... 63] = (u32)halt };
__attribute__((section(".header"))) const char header[256] =
  "SEGA MEGA DRIVE "                                   /* 100 console (16) */
  "(C)IKARI 2026NOV"                                   /* 110 copyright (16) */
  "IKARI WARRIORS PORT GAMEPLAY DEMO               "   /* 120 domestic name (48) */
  "IKARI WARRIORS PORT GAMEPLAY DEMO               "   /* 150 overseas name (48) */
  "GM 00000000-00"                                     /* 180 serial (14) */
  "\0\0"                                               /* 18E checksum (2) */
  "J6              "                                   /* 190 device support: 3-button + 6-button pad (16) */
  "\0\0\0\0" "\0\x0f\xff\xff"                         /* 1A0 ROM start / end */
  "\0\xff\0\0" "\0\xff\xff\xff"                       /* 1A8 RAM start / end */
  "RA\xf8\x20" "\0\x20\0\x01" "\0\x20\x3f\xff";       /* 1B0 battery SRAM, odd bytes $200001-$203FFF (8 KB: high-score table and speed setting from byte 0, the recorded demo from byte 128) */
static const u16 regs[] = {0x8004,0x8114,0x8230,0x833C,0x8407,0x8568,0x8600,0x8700,0x8AFF,0x8B00,0x8C81,0x8D35,0x8E00,0x8F02,0x9001,0x9100,0x9200};
/* enemy soldier frames (single 32x16 figures): walk sets by AI direction (0 down, 1 down-left, 2 down-right) x 3, standing, 8 death frames */
static const u16 t_bw[9]={S_BW0,S_BW1,S_BW2,S_BW3,S_BW4,S_BW5,S_BW6,S_BW7,S_BW8};
/* red soldiers = blue frames on palette line 2; sprites.s EORs line 1 into the tile word, so 0x6000 (line 3) comes out as line 2 */
#define RED 0x6000
static const u16 t_rw[9]={S_BW0|RED,S_BW1|RED,S_BW2|RED,S_BW3|RED,S_BW4|RED,S_BW5|RED,S_BW6|RED,S_BW7|RED,S_BW8|RED};
static const u16 t_bd[8]={S_BD0,S_BD1,S_BD2,S_BD3,S_BD4,S_BD5,S_BD6,S_BD7};
static const u16 t_rd[8]={S_BD0|RED,S_BD1|RED,S_BD2|RED,S_BD3|RED,S_BD4|RED,S_BD5|RED,S_BD6|RED,S_BD7|RED};
/* soldier legs: walk 4 per direction, death 8 (red = same frames on palette line 2) */
static const u16 t_bl[12]={S_BL0,S_BL1,S_BL2,S_BL3,S_BL4,S_BL5,S_BL6,S_BL7,S_BL8,S_BL9,S_BL10,S_BL11};
static const u16 t_rl[12]={S_BL0|RED,S_BL1|RED,S_BL2|RED,S_BL3|RED,S_BL4|RED,S_BL5|RED,S_BL6|RED,S_BL7|RED,S_BL8|RED,S_BL9|RED,S_BL10|RED,S_BL11|RED};
static const u16 t_bld[8]={S_BLD0,S_BLD1,S_BLD2,S_BLD3,S_BLD4,S_BLD5,S_BLD6,S_BLD7};
static const u16 t_rld[8]={S_BLD0|RED,S_BLD1|RED,S_BLD2|RED,S_BLD3|RED,S_BLD4|RED,S_BLD5|RED,S_BLD6|RED,S_BLD7|RED};
/* per-player streamed VRAM slots (cell numbers) */
static const u16 sl_torso[2]={S_TORSO,S_TORSO2};
static const u16 sl_hull[2]={S_HULLA,S_HULLA2};
static const u16 sl_tur[2]={S_TURRET,S_TURRET2};
static const u16 sl_gren[2]={S_GREN,S_GREN2};
static const u16 sl_expl[2]={S_EXPL,S_EXPL2};
static const u16 sl_burn[2]={S_BURN,S_BURN2};
static const u16 sl_legs[2]={S_LEGS,S_LEGS2};
/* first leg frame of the set for each facing (set*6): up/down $46a08, up-left $47908, left $46288, down-left $46dc8, down-right $47188, right $46648, up-right $47548 */
static const u16 leg_set6[8]={12,36,0,18,12,24,6,30};
/* player's tank hull by direction: set 0 vertical, 1 '/', 2 '\', 3 horizontal */
static const u16 hl_set[8]={0,2,3,1,0,2,3,1};
static int iabs(int v){ return v<0?-v:v; }
/* 16-bit xorshift (no multiply: the LCG's 32-bit multiply is a slow library call on the 68000 at -O0) */
static int rnd(void){ volatile u16 *p=(volatile u16*)0xFF0040; u16 v=*p; if(v==0) v=0xACE1; v^=v<<7; v^=v>>9; v^=v<<8; *p=v; return (int)(v&0x7fff); }
/* direction numbers: 0 up, 1 up-left, 2 left, 3 down-left, 4 down, 5 down-right, 6 right, 7 up-right (order of the original gun frames) */
static int dir_dx(int d){ if(d>=1){ if(d<=3) return -1; } if(d>=5){ if(d<=7) return 1; } return 0; }
static int dir_dy(int d){ if(d==0) return -1; if(d==1) return -1; if(d==7) return -1; if(d>=3){ if(d<=5) return 1; } return 0; }
static int dir_of(int dx,int dy){
  if(dy<0){ if(dx<0) return 1; if(dx>0) return 7; return 0; }
  if(dy>0){ if(dx<0) return 3; if(dx>0) return 5; return 4; }
  if(dx<0) return 2;
  return 6;
}

#include "snd.c"
/* ---------- VDP helpers ---------- */
/* 68000 -> VRAM DMA (VDP register 1 bit 4 must be set); words = length in words, dst = VRAM byte address */
static void dma1(u32 dst,u32 src,int words){
  u32 sa=src>>1;
  VDP_CTRL32=((0x9300u|(words&255))<<16)|(0x9400u|((words>>8)&255));
  VDP_CTRL32=((0x9500u|(sa&255))<<16)|(0x9600u|((sa>>8)&255));
  VDP_CTRL=0x9700|((sa>>16)&0x7F);
  VDP_CTRL32=0x40000080u|((dst&0x3FFFu)<<16)|((dst>>14)&3u);
}
/* the VDP's DMA source address cannot cross a 128 KB boundary: split such a transfer in two */
static void dma_vram(u32 dst,u32 src,int words){
  u32 lim=((src|0x1FFFFu)+1u)-src;          /* bytes up to the next 128 KB boundary */
  if((u32)words*2u > lim){ int w1=(int)(lim>>1); dma1(dst,src,w1); dst+=lim; src+=lim; words-=w1; }
  dma1(dst,src,words);
}
/* enemy tank treads: one resident frame per variant, phase changes overwrite only the differing cells (DMA runs from gen_data.py) */
static void tread_set(struct game *g,int grp,int fr){
  if(g->rph[grp]==fr) return;
  g->rph[grp]=fr;
  const u16 *h=&pt_hdr[(grp*4+fr)*2];
  int n=h[1];
  const u16 *r=&pt_run[h[0]];
  const u8 *base=(const u8*)pt_data;
  for(int i=0;i<n;i++){ dma_vram(r[0],(u32)(base+r[1]),r[2]); r+=3; }
}
/* streamed single-slot frames of one player */
static void push_player(struct player *p,int i){
  if(p->lwant!=p->lhave){ p->lhave=p->lwant; dma_vram((u32)sl_legs[i]*32,(u32)&legs_cells[p->lwant*32],64); }
  if(p->twant!=p->thave){ p->thave=p->twant; dma_vram((u32)sl_torso[i]*32,(u32)&torso_cells[p->twant*64],128); }
  if(p->gwant!=p->ghave){ p->ghave=p->gwant; dma_vram((u32)sl_gren[i]*32,(u32)&gren_cells[p->gwant*32],64); }
  if(p->ewant!=p->ehave){ p->ehave=p->ewant; dma_vram((u32)sl_expl[i]*32,(u32)&expl_cells[p->ewant*128],256); }
  if(p->burn){ int f=p->rwant; if(f!=p->rhave){ p->rhave=f; dma_vram((u32)sl_burn[i]*32,(u32)&burn_cells[f*96],192); } }
  if(p->intank){
    if(p->hwant!=p->hhave){ p->hhave=p->hwant; dma_vram((u32)sl_hull[i]*32,(u32)&hull_cells[p->hwant*192],384); }
    if(p->uwant!=p->uhave){ p->uhave=p->uwant; dma_vram((u32)sl_tur[i]*32,(u32)&tur_cells[p->uwant*96],192); }
  }
}
/* everything the VDP shows that must change atomically is written here, right after VBlank starts; the logic only fills RAM buffers */
static void push(struct game *g){
  snd_dma(1);
  if(g->nspr==0){ u16 *q=(u16*)0xFF1000; q[0]=0; q[1]=0; q[2]=0; q[3]=0; g->nspr=1; }
  dma_vram(SPR_TAB,0xFF1000,g->nspr*4);
  VDP_CTRL32=VSRAM_W(0); VDP_DATA=0; VDP_DATA=g->vs;
  if(g->cvs<g->cvn){   /* level start wipe: uncover plane A rows from the bottom up (the cover is drawn by start_game) */
    while(g->cvs<g->cvn){ int r=27-g->cvs; VDP_CTRL32=VRAM_W(0xC000+(u32)(r*64)*2); { int hr=HBR(r); for(int k=0;k<7;k++) VDP_DATA=HB[hr+k]; for(int k=0;k<26;k++) VDP_DATA=0; for(int k=7;k<14;k++) VDP_DATA=HB[hr+k]; } g->cvs++; }   /* the playfield cells go clear, the side bands get their border / HUD cells back */
    if(g->cvs>=28) if(g->cvp==1){ g->cvp=2; VDP_CTRL32=CRAM_W(2*32+15*2); VDP_DATA=pal2[15]; }
  }
  push_player(&g->p[0],0);
  push_player(&g->p[1],1);
  { /* enemy explosion frame, heli / boss pieces (at most 3 pieces per VBlank) */
    struct wo *w=&g->wo[WO_EX];
    if(w->on) if(w->a>=0) if(w->a!=w->b){ w->b=w->a; dma_vram((u32)S_EEXP*32,(u32)&expl_cells[w->a*128],256); }
    { struct wo *q=0; for(int i=0;i<3;i++) if(g->wx[i].on) if(g->wx[i].a>=0){ q=&g->wx[i]; break; }
      if(q){ int f=q->a>>1; if(f>3) f=3; if(f!=g->wxf){ g->wxf=f; dma_vram((u32)S_WEXP*32,(u32)&expl_cells[f*128],256); } } }
    if(g->hbk){ int bud=3; w=g->wo;
      for(int i=0;i<5;i++,w++) if(w->on) if(w->a!=w->b) if(bud>0){ w->b=w->a; bud--; dma_vram((u32)(S_HB+i*12)*32,(u32)&hb_cells[w->a*96],192); } }
  }
  if(g->gck){ int bud=3; struct wo *w=&g->wo[WO_GATE];
    for(int i=0;i<14;i++,w++) if(w->on) if(w->a!=w->b) if(bud>0){ w->b=w->a; bud--; dma_vram((u32)(S_GC+i*12)*32,(u32)&gc_cells[w->a*96],192); } }
  /* at most 2 enemy tread groups per VBlank; a group left over is served next tick */
  int budget=2;
  for(int k=0;k<MAXET;k++) if(g->et[k].on){
    int gv=g->et[k].var; int want=(g->tick>>1)&(pt_nfr[gv]-1);
    if(budget>0){ if(g->rph[gv]!=want){ tread_set(g,gv,want); budget--; } }
  }
  snd_dma(0);
}
extern void build_sprites(struct game *g);   /* sprites.s */
/* ---------- terrain (decoded) ---------- */
/* ---------- terrain streaming ----------
   Terrain cells live in ROM; a pool of POOL VRAM cells (1..POOL) holds the cells of the 16 map rows in plane B. Every cell id has a
   reference count over those rows; a cell is copied into a free pool slot when its count goes 0 -> 1 and the slot is freed at 1 -> 0. */
extern void row_in_a(struct game *g,int r); extern void row_out_a(struct game *g,int r);
#define row_in row_in_a
#define row_out row_out_a
#define RAWRAM ((u8*)0xFF4000)    /* collision map (RAM copy of raw_map: blown fortress objects become tile $0d) */
#define TREF   ((u16*)0xFF7200)   /* reference count per cell id */
#define TSLOT  ((u16*)0xFF8200)   /* pool slot per resident cell id */
#define TFREE  ((u16*)0xFF9200)   /* stack of free pool slots */
#define TLBUF  ((u16*)0xFF9800)   /* scratch: the 13 tiles of a row (clang -O0 miscompiles variable indexing of a local u16 array) */
/* wall object (arr_walls: bottom row, left col, rows, cols) containing a map cell, -1 if none */
static int wall_at(int R,int c){
  const u16 *w=wall_tab;
  for(int k=0;k<N_WALLS;k++){ if(R>=w[0]) if(R<w[0]+w[2]) if(c>=w[1]) if(c<w[1]+w[3]) return k; w+=4; }
  return -1;
}
static int wall_gone(struct game *g,int k){ return (g->wdes[k>>4]>>(k&15))&1; }
/* destroyable fortress object (fort_tab: bottom row, left col, rows, cols, 6 tiles bottom row first) containing a map cell, -1 if none */
/* bit k of a mask (clang -O0 turns (m>>k)&1 and m&(1<<k) into a btst with the branch sense inverted: build the mask in a loop) */
static int bit_is(unsigned m,int k){ unsigned b=1; for(int i=0;i<k;i++) b+=b; unsigned r=m&b; if(r) return 1; return 0; }
static int fort_at(int R,int c){
  const u16 *w=fort_tab;
  for(int k=0;k<N_FORT;k++){ if(R>=w[0]) if(R<w[0]+w[2]) if(c>=w[1]) if(c<w[1]+w[3]) return k; w+=10; }
  return -1;
}
/* the 13 tiles drawn in map row r now: map, minus blown walls, with the "after" tiles of destroyed fortress objects */
void row_tiles(struct game *g,int r,u16 *tl){
  const u16 *lm=&levelmap[r*13]; const u8 *rw=&raw_map[r*13];
  for(int c=0;c<13;c++){
    int t=lm[c];
    if(rw[c]>0xec){ int k=wall_at(r,c); if(k>=0) if(wall_gone(g,k)) t=0; }
    tl[c]=t;
  }
  if(g->fdes) if(r>=805){
    for(int c=0;c<13;c++){ int k=fort_at(r,c); if(k>=0) if(bit_is(g->fdes,k)){ const u16 *w=&fort_tab[k*10]; tl[c]=w[4+(r-w[0])*2+(c-w[1])]; } }
  }
}
/* the pool bookkeeping for a map row is in assembly (hot.s: row_in_a / row_out_a); it calls row_tiles for rows with blown walls */
/* rows of a map object that are in the plane right now are taken out, the object changes, and they are drawn again */
static void rows_out(struct game *g,int r0,int n){ for(int r=r0;r<r0+n;r++){ if(r<=g->hi) if(r>=g->hi-15) row_out(g,r); } }
static void rows_in(struct game *g,int r0,int n){ for(int r=r0;r<r0+n;r++){ if(r<=g->hi) if(r>=g->hi-15) row_in(g,r); } }
/* attribute bits of the map cell under screen point: hot.s terr */
extern int terrain_a(struct game *g,int sx,int sy,int *cell);   /* hot.s */
#define terrain terrain_a
/* a wall object is blown up ($11764): +1000 for the player who did it, its cells become plain ground (tile 0) */
static void wexp_start(struct game *g,const u16 *w);
void destroy_wall(struct game *g,int cell,struct player *p){   /* also called from hot.s */
  if(cell<0) return;
  int k=wall_at(cell>>4,cell&15);
  if(k<0) return;
  if(wall_gone(g,k)) return;
  const u16 *w=&wall_tab[k<<2];
  /* redraw order: draw the new rows first (their cells go into free slots), then release the old rows' cells. Releasing first let the new cells reuse
     those slots at once (the free stack is last-in first-out) while the plane still showed the old names: one frame of junk tiles where the wall was */
  g->wdes[k>>4]|=(u16)(1<<(k&15));
  rows_in(g,w[0],w[2]);
  g->wdes[k>>4]&=(u16)~(1<<(k&15)); rows_out(g,w[0],w[2]); g->wdes[k>>4]|=(u16)(1<<(k&15));   /* the old rows' references */
  p->score+=1000;
  wexp_start(g,w);   /* the explosion: 8 pieces with kill tests, two pickups, a big blast */
}
/* a fortress object ($11724/$11764): only a player's explosion; +1000, its cells block like tile $0d, the "after" tiles are drawn */
void destroy_fort(struct game *g,int cell,struct player *p){
  if(cell<0) return;
  int k=fort_at(cell>>4,cell&15);
  if(k<0) return;
  if(bit_is(g->fdes,k)) return;
  const u16 *w=&fort_tab[k*10];
  { unsigned old=g->fdes; g->fdes|=(u16)(1<<k);   /* same order as destroy_wall: new rows first, then release the old ones */
    rows_in(g,w[0],w[2]);
    unsigned nw=g->fdes; g->fdes=(u16)old; rows_out(g,w[0],w[2]); g->fdes=(u16)nw; }
  for(int r=w[0];r<w[0]+w[2];r++) for(int c=w[1];c<w[1]+w[3];c++) RAWRAM[r*13+c]=0x0d;
  p->score+=1000;
}
/* ---------- HUD (plane A) ---------- */
/* glyph index in the Amiga font (cell order of gen_data.py: space 0, then char - 0x2f up to 'Z'); '-' is the font's dash (';') */
static int glyph(int ch){   /* font cells: 0 blank, 1-10 digits, 11 ':', 12 '-', 13 life icon, 14-39 A-Z, 40-48 / 49-57 fuel gauge, 58-61 F E labels, 62-69 grenade and gun icons */
  if(ch=='-') return 12;
  if(ch<'0') return 0;
  if(ch>'Z') return 0;
  if(ch>'@') return ch-0x33;
  if(ch>':') return 0;
  return ch-0x2f;
}
#define HUD_ATTR 0xE000   /* priority + palette line 3: the HUD band is drawn above sprites */
/* level start: the wipe covers the whole screen, the side bands too. Their plane A cells (border + HUD) are held in this RAM table, 14 words per row (cols 0-6 then 33-39),
   while the grey cover sits there; the wipe puts a row back when it reaches it (push). HUD writes to a row the wipe has not reached yet go into the table */
static int hb_slot(int vc,int row){
  if(G->cvp!=1) return -1;
  if(row>=28-G->cvs) return -1;   /* the wipe has already uncovered this row: write the screen */
  if(vc<7) return HBR(row)+vc;
  if(vc>32) return HBR(row)+vc-26;
  return -1;
}
static void put_char(int col,int row,int ch){
  int gi=glyph(ch);
  if(G->cvp==1){ int sl=hb_slot(col+1,row); if(sl>=0){ HB[sl]=HUD_ATTR | (FONT_BASE + gi); return; } }   /* (the test first: this runs for every HUD character) */
  VDP_CTRL32 = VRAM_W(0xC000 + (u32)(row*64+col+1)*2);   /* +1: the whole game screen sits one column right (centred: 7 + 26 + 7 columns) */
  if(ch==' ') if(col>=6) if(col<32){ VDP_DATA=0; return; }   /* a space inside the playfield is clear (see-through), not a black cell */
  VDP_DATA = HUD_ATTR | (FONT_BASE + gi);
}
static void put_text(int col,int row,const char *t){ while(*t){ put_char(col++,row,*t); t++; } }
extern void smooth_save(struct game *g);   /* sprites.s: positions before this tick; build_sprites draws soldiers, enemy tanks and enemy shots half way on the tick frame (drawing only) */
static void put_num(int col,int row,long v,int digits){
  static const long pw[6]={100000,10000,1000,100,10,1};
  for(int i=6-digits;i<6;i++){ int d=0; while(v>=pw[i]){ v-=pw[i]; d++; } put_char(col++,row,'0'+d); }
}
/* black border outside the 208-px playfield: high-priority opaque tiles on plane A hide sprites that walk off the edge.
   The playfield uses the full 224 px height; the HUD lives in the side bands (P1 left cols 0-5, P2 right cols 32-39). */
#define BORDER_CELL 2047
static void put_border(void){
  VDP_CTRL32=VRAM_W((u32)BORDER_CELL*32); for(int i=0;i<8;i++) VDP_DATA32=0xFFFFFFFFu;
  for(int r=0;r<28;r++){
    VDP_CTRL32=VRAM_W(0xC000+(u32)(r*64)*2); for(int k=0;k<7;k++) VDP_DATA=0xA000|BORDER_CELL;
    VDP_CTRL32=VRAM_W(0xC000+(u32)(r*64+33)*2); for(int k=0;k<7;k++) VDP_DATA=0xA000|BORDER_CELL;
  }
}
static void clear_hud_rows(void){ }
static void put_cell(int col,int row,int gi){
  if(G->cvp==1){ int sl=hb_slot(col+1,row); if(sl>=0){ HB[sl]=HUD_ATTR | (FONT_BASE + gi); return; } }
  VDP_CTRL32 = VRAM_W(0xC000 + (u32)(row*64+col+1)*2);
  VDP_DATA = HUD_ATTR | (FONT_BASE + gi);
}
/* side HUD, per band (c = first column; P1 content is flush right = next to the playfield, P2 flush left): row 1 "1UP", row 2 score, rows 4-5 grenade and gun icons (16x16 each, side by side),
   row 6 their counts, row 8 lives (one icon each), row 10 F, rows 12-19 fuel gauge (16x64, only in a tank: the used part is red, one pixel row per fuel unit), row 21 E,
   row 25 the word CREDIT, row 26 the player's credits (continues left), row 27 blank */
#define HC(b) (c+(b))
static void hud_player(struct game *g,int i){
  struct player *p=&g->p[i]; int c=0; if(i) c=32;
  if(g->demo) p->score=0;   /* attract demo / recording: the scores stay at 0 */
  /* only fields that changed are redrawn (put_char is slow at -O0; firing changes the bullet count every few ticks) */
  int mode=1; if(p->on==0) mode=2; if(i){ if(g->twop==0){ mode=3; if(g->gov) mode=2; } }   /* gov: the final GAME OVER is on the playfield: the idle P2 band says GAME OVER instead of PRESS START */
  int full=0; if(p->hudg!=1) full=1; if(mode!=p->hmode) full=1;
  /* band column offsets: P1 (i=0) inner edge is col 5, P2 (i=1) col 0 */
  int ic0=1, ic1=4, gc=2, lc=0, uc=2, cc=5;   /* gc: the gauge is centred in its band (P1 band 48 px: cols 2-3; P2 band 64 px: cols 35-36) */   /* grenade icon / gun icon / gauge / (unused) / 1UP tag / credit digit columns for P1 */
  if(i){ ic0=0; ic1=3; gc=3; uc=1; cc=0; }
  if(full){
    p->hudg=1; p->hmode=mode; p->hscore=-1; p->hlives=-1; p->hnb=-1; p->hng=-1; p->hudf=-2; p->hcred=-1;
    for(int r=1;r<28;r++) for(int k=0;k<6;k++) put_cell(c+k,r,0);
    if(i) put_text(HC(uc),1,"2UP"); else put_text(HC(uc),1,"1UP");
    put_text(c,25,"CREDIT");
    if(mode==3){ put_text(c,4,"PRESS"); put_text(c,5,"START"); }   /* P2 band, flush left (playfield side) */
    else if(mode==2){ put_text(c+1,4,"GAME"); put_text(c+1,5,"OVER"); }
    else {
      put_cell(HC(ic0),4,62); put_cell(HC(ic0+1),4,63); put_cell(HC(ic0),5,64); put_cell(HC(ic0+1),5,65);   /* grenade icon (pick-up art without its box) */
      put_cell(HC(ic1),4,66); put_cell(HC(ic1+1),4,67); put_cell(HC(ic1),5,68); put_cell(HC(ic1+1),5,69);   /* gun icon */
    }
  }
  if(p->cred!=p->hcred){ p->hcred=p->cred; put_char(HC(cc),26,'0'+(p->cred>9?9:p->cred)); }
  if(mode!=1) return;
  if(p->score!=p->hscore){ p->hscore=p->score; put_num(c,2,p->score,6); }
  if(p->lives!=p->hlives){
    p->hlives=p->lives;
    for(int k=0;k<6;k++){ int gi=0; if(k<p->lives-1) gi=13; if(i) put_cell(c+k,8,gi); else put_cell(c+5-k,8,gi); }   /* one icon per spare life (lives counts the one being played): 3 lives = 2 icons; P1 icons grow leftwards from the playfield side, P2 rightwards */
  }
  if(p->ng!=p->hng){ p->hng=p->ng; put_num(HC(ic0),6,p->ng,2); }
  if(p->nb!=p->hnb){ p->hnb=p->nb; put_num(HC(ic1),6,p->nb,2); }
  int f=-1; if(p->intank) f=p->thp;
  if(f!=p->hudf){
    p->hudf=f;
    if(f<0){ for(int r=10;r<22;r++){ put_cell(HC(gc),r,0); put_cell(HC(gc+1),r,0); } }
    else {
      put_cell(HC(gc),10,58); put_cell(HC(gc+1),10,59); put_cell(HC(gc),21,60); put_cell(HC(gc+1),21,61);   /* F (full) above and E (empty) below the gauge, one clear row between the labels and the gauge (rows 12-19) */
      int n=66-f; if(n<0) n=0; if(n>64) n=64;
      for(int k=0;k<8;k++){ int m=n-8*k; if(m<0) m=0; if(m>8) m=8; put_cell(HC(gc),12+k,40+m); put_cell(HC(gc+1),12+k,49+m); }
    }
  }
}
static void hud(struct game *g){ hud_player(g,0); hud_player(g,1); }

/* ---------- game setup ---------- */
#define CRED_START 2   /* credits per player = continues: START after losing all lives uses one (not in the -DUNLIM build) */
static void init_player(struct player *p,int x){
  u8 *z=(u8*)p; for(int i=0;i<(int)sizeof(struct player);i++) z[i]=0;
  p->on=1; p->x=x; p->y=150; p->lives=3; p->nb=99; p->ng=50; p->range=40;
  p->cred=CRED_START;
  p->thave=-1; p->lhave=-1; p->ghave=-1; p->ehave=-1; p->hhave=-1; p->uhave=-1; p->rhave=-1;
}
static void pool_init(struct game *g);
/* arcade level start: the players appear during the grey screen (hidden until frame SF_PL), at fixed screen spots (world-aligned with the plane: P1 43, P2 123, y 60), and stay there while the scroll carries the wreck past them */
#define SF_PL 6          /* game frame (1 = first) the players appear and the forced scroll starts: arcade 5 frames after the grey screen */
#define SF_WIPE 10       /* first wipe frame: the bottom 2 plane-A rows (of 28) go every frame, 14 frames */
#define START_Y 100
#define LOCK_W 135       /* the arcade scrolls 135 px */
static void start_pl(struct player *p,int x){ init_player(p,x); p->y=232; p->wi=1; p->wnp=99; }
static void init_game(struct game *g){
  u8 *z=(u8*)g; for(int i=0;i<(int)sizeof(struct game);i++) z[i]=0;
  g->vs=32; for(int k=0;k<5;k++) g->gt[k]=1; g->W=0; g->hi=15;
  start_pl(&g->p[0],43);   /* arcade: P1 at x 43, P2 at 123 (playfield coordinates) */
  g->p[1].on=0;   /* player 2 joins with START on pad 2 */
  g->cvn=0; g->cvs=0; g->cvp=0;
  /* VRAM keeps whatever was streamed before a restart: force every streamed slot to be uploaded again */
  for(int i=0;i<4;i++) g->rph[i]=-1;
  /* terrain pool: nothing resident, all POOL slots free; collision map = ROM map */
  mem_zero(TREF,N_TCELLS); mem_zero(TSLOT,N_TCELLS);
  pool_init(g);   /* the 168 gate/colonel slots are extra pool cells while the start picture (412 cells) is in the plane; purge_extras() takes them back */
  mem_copy(RAWRAM,raw_map,951*13);
  g->p[1].thave=-1; g->p[1].lhave=-1; g->p[1].ghave=-1; g->p[1].ehave=-1; g->p[1].hhave=-1; g->p[1].uhave=-1; g->p[1].rhave=-1;
}

/* ---------- weapons, kills, pickups (decoded) ---------- */
/* bullet start offset from the player by facing ($b908, on foot) */
static int ofs_x(int d){ if(d==0) return 14; if(d==1) return 3; if(d==2) return -2; if(d==3) return -1; if(d==4) return 3; if(d==5) return 3; if(d==6) return 14; return 12; }
static int ofs_y(int d){ if(d==0) return 0; if(d==1) return 2; if(d==2) return 6; if(d==3) return 4; if(d==4) return 10; if(d==5) return 4; if(d==6) return 6; return 6; }
/* item drop when a red soldier's death animation ends ($a566) */
void drop(struct game *g,int x,int y){   /* also called from hot.s */
  int r=rnd()&255; int k;
  if(r<=150) k=rnd()&3;
  else if(r<=200){ k=4; if(rnd()&1) k=5; }
  else { k=7; if(rnd()&1) k=6; }
  if(g->it[k].on) return;
  g->it[k].on=1; g->it[k].x=x; g->it[k].y=y;
}
/* a killed soldier plays its 8 death frames; the score goes to the player who killed it */
static void kill_enemy(struct game *g,struct enemy *e,struct player *by){
  if(e->shoot) return;
  e->shoot=1; by->score+=100;
}
/* one shot per press ($bbd2): on foot up to 3 bullets (slots 1,0,2), in a tank 1 shell; 6 px per tick per axis */
static void fire_shot(struct player *p,int d){
  if(p->nb<=0) return;
  if(p->intank) if(p->burn) return;
  int i=-1; int kind=1;
  if(p->intank){
    if(p->b[0].on==0) i=0;
    kind=3; if(p->fb) kind=4; if(p->ff) kind=5;
  } else {
    if(p->b[1].on==0) i=1; else if(p->b[0].on==0) i=0; else if(p->b[2].on==0) i=2;
    if(p->ff) kind=2;
  }
  if(i<0) return;
  struct bullet *b=&p->b[i];
  b->on=kind; b->age=p->range; if(p->intank) if(p->fb) b->age=60;   /* Amiga $bc2e: with B a tank shell has range 60, also together with F */
  if(p->intank){ b->x=p->x+8+dir_dx(d)*14; b->y=p->y+4+dir_dy(d)*12; }
  else { b->x=p->x+ofs_x(d); b->y=p->y+ofs_y(d); }
  p->bdx[i]=dir_dx(d)*6; p->bdy[i]=dir_dy(d)*6;
  b->pyo=0;   /* port fix: the terrain is probed at the shot's own centre (b->x+8, b->y+8); the old probe at the shooter's feet line, 8 px right of the shot, made scenery beside the shooter block shots that had a clear path */
  p->nb--;
  if(p->intank) SND2(1); else SND2(0);   /* cannon / gun shot (the player's own copies, a little lower than the enemies') */
}
/* grenade ($ca16): 4 px per tick per axis, range 72 (18 ticks), explodes at the end. Port change: it has its own bullet slot (3, never used by shots), because in the original it shared slot 0 and a bullet still in flight swallowed the button press */
static void throw_grenade(struct player *p){
  if(p->ng<=0) return;
  if(p->b[3].on) return;
  int d=p->fdir; struct bullet *b=&p->b[3];
  b->on=6; b->age=72; b->x=p->x+8; b->y=p->y; b->pyo=23;
  p->bdx[3]=dir_dx(d)*4; p->bdy[3]=dir_dy(d)*4;
  p->ng--;
  SND(4);   /* grenade throw */
}
static int gren_frame(int r){
  if(r<=12) return 0; if(r<=20) return 1; if(r<=28) return 5; if(r<=36) return 4; if(r<=44) return 3; if(r<=52) return 2; if(r<=64) return 1; return 0;
}
/* pickup effects ($c0f4 / $c278): +100 each */
static void pick(struct game *g,struct player *p,int k){
  if(k==0) p->ng=99;
  if(k==1) p->nb=99;
  if(k==2){ if(p->intank) p->thp=64; }
  if(k==3) p->range=40;
  if(k==4) p->range=60;
  if(k==5){ struct enemy *e=g->e; for(int i=0;i<MAXE;i++,e++) if(e->on){ if(e->y>-16) kill_enemy(g,e,p); } }
  if(k==6) p->ff=1;
  if(k==7) p->fb=1;
  p->score+=100;
  SND(2);   /* pickup */
}
/* nearest active player (enemy tanks aim at it) */
static struct player *nearest(struct game *g,int x,int y){
  struct player *best=g->p; int bd=30000; struct player *p=g->p;
  for(int i=0;i<2;i++,p++){ if(p->on){ int d=iabs(p->x-x)+iabs(p->y-y); if(d<bd){ bd=d; best=p; } } }
  return best;
}
/* a hit on a player: on foot loses a life; enemy bullets pass through a tank ($b618) */
static void hurt(struct player *p){
  if(p->intank) return;
  p->inv=-1;
}

#include "b3.c"
/* ---------- scrolling (decoded for 2 players) ---------- */
/* shift everything placed in the world by dy (scroll forward: +1, scroll back: -1) */
/* (loops walk pointers: indexing an 18- or 144-byte struct costs a 32-bit software multiply at -O0) */
/* free pool slots: the 168 gate/colonel slots are extra pool cells while the start picture (412 cells) is in the plane; purge_extras() takes them back */
static void pool_init(struct game *g){
  u16 *f=TFREE; for(int i=0;i<168;i++) f[i]=S_GC+i; for(int i=0;i<POOL;i++) f[168+i]=POOL-i; g->tftop=POOL+168; g->xp=0;
}
/* the 168 gate/colonel VRAM slots serve as extra pool cells for the start picture; once it has scrolled away (it can never come back: scrolling back is limited to 32 px) they are taken out of the free stack and never given back */
static void purge_extras(struct game *g){
  if(g->xp) return;
  g->xp=1;
  u16 *f=TFREE; int n=0;
  for(int i=0;i<g->tftop;i++){ int s=f[i]; int ex=0; if(s>=S_GC) if(s<S_GC+168) ex=1; if(ex==0){ f[n]=s; n++; } }
  g->tftop=n;
}
/* keep the 16 map rows from the bottom of the screen upwards in plane B (works in both scroll directions) */
static void stream_rows(struct game *g){
  int lo=0; if(g->W>0) lo=(int)((g->W-1)>>4);   /* one pixel behind: the plane is rewritten now, but the vertical scroll of this W only reaches the VDP at the next vblank; the old bottom line must still find its row (a junk line at the bottom every 16 px otherwise) */
  while(g->hi < lo+15){ row_out(g,g->hi-15); g->hi++; row_in(g,g->hi); }
  while(g->hi-15 > lo){ row_out(g,g->hi); g->hi--; row_in(g,g->hi-15); }
}

/* ---------- per-player input and movement (every frame, 1 px) ---------- */
/* One pad, read with the 6-button sequence (TH high, low, high, low, high, low, high). A 6-button pad answers the third low phase with
   up/down/left/right all 0 and puts Mode X Y Z on the fourth high phase. Returns 1 while START is down.
   3-button: A fire up, B fire the way you face, C bomb / enter tank. 6-button: C fire facing, Z bomb / enter tank,
   X left, Y up, A down, B right only AIM (two buttons = diagonal), independent of the stick; C fires in the aim direction. */
static int btn_on(int bm,int v){   /* button v (0 A 1 B 2 C 3 X 4 Y 5 Z) pressed in the mask */
  if(v==0) return bm&1;
  if(v==1) return (bm>>1)&1;
  if(v==2) return (bm>>2)&1;
  if(v==3) return (bm>>3)&1;
  if(v==4) return (bm>>4)&1;
  if(v==5) return (bm>>5)&1;
  return (bm>>6)&1;
}
static int read_one(volatile u8 *d,struct player *p){
  *d=0x40; (void)*d; u8 a=*d; *d=0x00; (void)*d; u8 b=*d; *d=0x40; (void)*d; *d=0x00; (void)*d; *d=0x40; (void)*d; *d=0x00; (void)*d; u8 c=*d; *d=0x40; (void)*d; u8 e=*d; *d=0x00; (void)*d; *d=0x40; (void)*d;   /* 3 rising edges, signature on the 3rd low, Mode X Y Z on the 4th high */
  p->up=0; if((a&1)==0) p->up=1;
  p->dn=0; if((a&2)==0) p->dn=1;
  p->lf=0; if((a&4)==0) p->lf=1;
  p->rt=0; if((a&8)==0) p->rt=1;
  int six=0; if((c&15)==0) six=1;
  struct pctl *cp=CTL(p!=&G->p[0]);   /* this player's button assignment (OPTIONS) */
  if(cp->six==0) six=0;
  p->six=six;
  int bA=0; if((b&16)==0) bA=1;
  int bB=0; if((a&16)==0) bB=1;
  int bC=0; if((a&32)==0) bC=1;
  int bm=bA|(bB<<1)|(bC<<2);   /* pressed buttons as a mask: bit 0 A, 1 B, 2 C, 3 X, 4 Y, 5 Z (an array indexed by a short is miscompiled here) */
  p->ffire=0; p->ufire=0; p->bkey=0;
  int am=0;
  if(six){
    if((e&4)==0) bm|=8;
    if((e&2)==0) bm|=16;
    if((e&1)==0) bm|=32;
    if((e&8)==0) bm|=64;                   /* MODE */
    if(btn_on(bm,cp->c6[0])) p->ffire=1;   /* fire (C, Z or MODE) */
    if(btn_on(bm,cp->c6[1])) p->bkey=1;    /* grenade / enter tank (C, Z or MODE) */
    if(bm&8) am|=1;                        /* X aims left */
    if(bm&16) am|=2;                       /* Y aims up */
    if(bm&1) am|=4;                        /* A aims down */
    if(bm&2) am|=8;                        /* B aims right */
    if(am) if(cp->aut&1) p->ffire=1;      /* auto fire: aiming also fires while the button is held */
  } else {
    if(btn_on(bm,cp->c3[1])) p->ffire=1;   /* fire forward */
    if(btn_on(bm,cp->c3[0])) p->ufire=1;   /* fire up */
    if(btn_on(bm,cp->c3[2])) p->bkey=1;    /* grenade / enter tank */
  }
  p->hudb=0;   /* warp request (debug build): Mode on a 6-button pad, A+B+C together on a 3-button pad */
  if(six){ if((e&8)==0) p->hudb=1; } else { if(bA) if(bB) if(bC) p->hudb=1; }
  p->am=am;
  if(am&(am^p->amp)&am) p->anew=1;          /* a button newly down */
  if(am) p->alast=am;
  p->amp=am;
  p->fire=0; if(p->ffire) p->fire=1; if(p->ufire) p->fire=1;
  int st=0; if((b&32)==0) st=1;
  return st;
}
#ifdef UNLIM
/* debug build: P1 START warps to the next section (script positions in raw W), everything on screen is cleared */
static void warp(struct game *g){
  long raw=g->W; long t=0;
  if(raw<1500) t=1500; else if(raw<3000) t=3000; else if(raw<5500) t=5500; else if(raw<7900) t=7900;
  else if(raw<9900) t=9900; else if(raw<12400) t=12400; else if(raw<14400) t=14400; else if(raw<14760) t=14760;
  { for(int r=g->hi-15;r<=g->hi;r++) if(r>=0) row_out(g,r); }   /* take the old rows out of the plane and the terrain pool before jumping */
  g->W=t; g->maxW=g->W;
  if(t==0) pool_init(g); else purge_extras(g);
  { g->hi=(int)(g->W>>4)+15; for(int r=g->hi-15;r<=g->hi;r++) row_in(g,r); }   /* draw the new section's 16 rows */
  int k=0; while(k<N_SPAWN){ if(spawn_tab[k*5]>=t) break; k++; } g->sp=k;
  { struct enemy *e=g->e; for(int i=0;i<MAXE;i++,e++) e->on=0; }
  { struct ebul *b=g->eb; for(int i=0;i<MAXEB;i++,b++) b->on=0; }
  { struct wo *w=g->wo; for(int i=0;i<NWO;i++,w++) w->on=0; }
  for(int i=0;i<3;i++) g->wx[i].on=0;
  for(int i=0;i<MAXET;i++) g->et[i].on=0;
  g->hbk=0; g->gck=0; for(int k=0;k<5;k++) g->gt[k]=1; g->latch[0]=0; g->latch[1]=0; g->camp=0; g->endt=0; g->nxs=0; g->sgp=0; g->ebk=-1;
  for(int i=0;i<2;i++){ g->p[i].hudg=0; for(int j=0;j<MAXB;j++) g->p[i].b[j].on=0; }
  VDP_CTRL32=VRAM_W(0xC000); for(int i=0;i<64*28;i++) VDP_DATA=0;
  put_border(); hud(g);
}
#endif
static void respawn(struct game *g,struct player *p,int delay);
static void clear_text(int col,int row,int n){ VDP_CTRL32=VRAM_W(0xC000+(u32)(row*64+col+1)*2); for(int k=0;k<n;k++) VDP_DATA=0; }
/* a player (re)joins with START: new life stock, score kept (a continue), arcade-style walk-in from below the screen */
static void join_player(struct game *g,int i){
  struct player *p=&g->p[i]; long bs=p->best; if(p->score>bs) bs=p->score; int cr=p->cred;
  init_player(p,i?116:56); p->best=bs; p->cred=cr;   /* a continue starts again from 0; the best score of the run is kept for the high-score table */
#ifndef UNLIM
  p->cred=cr-1;
#endif
  if(g->cont){ g->cont=0; clear_text(15,12,8); clear_text(18,14,1); clear_text(13,16,11); }
  if(i) g->twop=1;
  respawn(g,p,30);
  hud(g);
}
static void read_pads(struct game *g){
  int s1=read_one((volatile u8*)0xA10003,&g->p[0]);
  int s2=read_one((volatile u8*)0xA10005,&g->p[1]);
  /* START on pad 2 lets player 2 join (the original chooses 1 or 2 players on the title screen) */
  /* START on pad 2: join (or continue); with player 1 out of the game it also pauses */
  if(s2){ if(g->spv2==0){
    if(g->over==0){
      int out=0; if(g->p[1].on==0) if(g->p[1].lives==0) if(g->p[1].cred>0) out=1;
      if(out) join_player(g,1);
      else { int o1=0; if(g->p[0].on==0) o1=1; if(o1){ if(g->paused){ g->paused=0; clear_text(14,13,5); } else { g->paused=1; put_text(14,13,"PAUSE"); } } }
    }
  } g->spv2=1; } else g->spv2=0;
#ifdef UNLIM
  if(g->p[0].hudb){ if(g->wpv==0) warp(g); g->wpv=1; } else g->wpv=0;
#endif
  /* START on pad 1 pauses / resumes (edge triggered) */
  if(s1){ if(g->spv==0){ if(g->over==0){
    int out=0; if(g->p[0].on==0) if(g->p[0].lives==0) if(g->p[0].cred>0) out=1;
    if(out) join_player(g,0);
    else { if(g->paused){ g->paused=0; clear_text(14,13,5); } else { g->paused=1; put_text(14,13,"PAUSE"); } }
  } } g->spv=1; } else g->spv=0;
}
/* aim direction for the torso, turret and shots (the legs and the tank hull keep following the stick) */
static void aim_set(struct player *p){
  int d=p->gdir;
  if(p->six){
    int m=p->am;
    if(m){ int ax=0, ay=0; if(m&8) ax++; if(m&1) ax--; if(m&4) ay++; if(m&2) ay--; if(ax|ay) d=dir_of(ax,ay); }
  } else { if(p->ufire) d=0; }
  int dd=d-p->gdir;
  p->twant += (dd<<1)+dd;
  if(p->intank) p->uwant += dd;
  p->fdir=d;
}
/* one probe for a player's step: 0 blocked, 1 free, 2 free but shallow water (half speed).
   Touching a wall object blows it up (+1000) and kills the player, or sets the tank on fire ($10e9c/$10eca). */
extern void soldiers_a(struct game *g); extern void world_shift_a(struct game *g,int dy);
extern int hit_a(struct game *g,int k0,int bx8,int by8); extern int items_a(struct game *g,int px,int py);
extern void move_player_a(struct game *g,struct player *p,struct player *o,int i,int *scroll);

/* ---------- per-player 30 Hz tick ---------- */
/* respawn ($10f68/$110be): screen position X 160 (port 96), Y 180; steps 16 px right while the spot is blocked; refills ammo, clears S/L/F/B, faces up */
static int spot_free(struct game *g,int x,int y){
  int cell; int b=0;
  b|=terrain(g,x+12,y+23,&cell); b|=terrain(g,x+24,y+23,&cell);
  b|=terrain(g,x+16,y+15,&cell); b|=terrain(g,x+16,y+27,&cell);
  if((b&9)==0) return 1;
  return 0;
}
#define WI_Y 125   /* end of the walk-in: the feet are one third up the 224-px playfield (the arcade stops at one third of its taller screen) */
/* arcade-style entry: the player appears below the screen after a delay, walks up by himself (steering and fire allowed), blinking. Needs a clear column from the bottom edge up to WI_Y. */
static void walkin_try(struct game *g,struct player *p,int delay){
  for(int k=0;k<11;k++){
    int d=((k+1)>>1)*16; int x=96-d; if(k&1) x=96+d;
    int ok=1;
    for(int y=WI_Y;y<=232;y+=8){ if(spot_free(g,x,y)==0){ ok=0; break; } }   /* the whole way from the start line y 232 (below the screen) */
    if(ok) if(spot_free(g,x,232)==0) ok=0;
    if(ok){ p->x=x; p->y=232; p->wi=1; p->wdl=delay; p->wnp=0; return; }
  }
}
static void respawn(struct game *g,struct player *p,int delay){
  /* the original steps 16 px right while blocked; the port also tries the left side and rows further up, so a respawn in jungle never traps the player */
  int found=0; int y=180;
  for(int row=0;row<4;row++){
    for(int x=96;x<=176;x+=16){ if(spot_free(g,x,y)){ p->x=x; p->y=y; found=1; break; } }
    if(found) break;
    for(int x=80;x>=0;x-=16){ if(spot_free(g,x,y)){ p->x=x; p->y=y; found=1; break; } }
    if(found) break;
    y-=24;
  }
  if(found==0){ p->x=96; p->y=180; }
  p->gdir=0; p->mv=0; p->lj=0; p->moving=0; p->wet=0; p->hold=0;
  p->nb=99; p->ng=50; p->range=40; p->ff=0; p->fb=0;
  p->wi=0; walkin_try(g,p,delay);
  if(p->wi==0) p->inv=60;   /* no clear column: placed directly, short invulnerability */
}
static void tick_player(struct game *g,struct player *p){
  if(p->wi==1){ p->ffire=0; p->ufire=0; p->bkey=0; p->am=0; p->anew=0; p->adly=0; }   /* still below the screen: no shooting yet */
  if(p->dt){ p->ffire=0; p->ufire=0; p->bkey=0; p->am=0; p->anew=0; p->adly=0; }   /* a dying player cannot shoot */
  /* one shot per press ($bbd2): fire facing (C on 6-button, B on 3-button) and fire up (A on 3-button); on a 6-button pad X/Y/A/B only aim (fdir), they never fire;
     the bomb button throws a grenade, enters or leaves a tank */
  int act=0;
  int per=0; int arate=CTL(p!=&g->p[0])->aut>>1; if(arate==1) per=15; if(arate==2) per=12;   /* AUTO FIRE (OPTIONS): a held fire button lets go of the trigger every 15 (4 / SECOND) or 12 (5 / SECOND) vblanks; real time, the game tick is not constant */
  int hh=0; if(p->hold) hh=1; if(p->uhold) hh=1;
  if(hh) if(per){ int dtf=(int)(u16)(VBCOUNT-(u16)p->adly); if(dtf>=per){ p->hold=0; p->uhold=0; } }
  if(p->ffire){ if(p->hold==0){ fire_shot(p,p->fdir); p->adly=(short)VBCOUNT; } p->hold=1; } else p->hold=0;
  if(p->ufire){ if(p->uhold==0){ fire_shot(p,0); p->adly=(short)VBCOUNT; } p->uhold=1; } else p->uhold=0;
  if(p->bkey){ if(p->bhold==0) act=1; p->bhold=1; } else p->bhold=0;
  if(act){
    if(p->intank){
      struct tank *t=&g->tk[p->intank-1];
      if(p->burn==0){ t->x=p->x; t->y=p->y; t->on=1; t->fl=p->thp; }
      p->intank=0;
    } else {
      for(int k=0;k<MAXT;k++){
        if(g->tk[k].on==0) continue;
        if(iabs(g->tk[k].x-p->x)>23) continue;
        if(iabs(g->tk[k].y-p->y)>19) continue;
        p->intank=k+1; g->tk[k].on=0; p->x=g->tk[k].x; p->y=g->tk[k].y; p->thp=g->tk[k].fl; p->fc=0; p->gdir=0; p->fdir=0; act=0; SND(13); break;   /* arcade boarding sound $B0 */
      }
      if(act) throw_grenade(p);
    }
  }
  /* tank fuel ($8b02): $40 at start, -1 every 16 ticks; at 1 the tank starts burning */
  if(p->intank) if(p->burn==0){
    p->fc++;
    if(p->fc>=16){ p->fc=0; p->thp--; if(p->thp<=1){ p->burn=70; p->bx=p->x; p->by=p->y; } }
  }
  /* bullets, shells and grenade: move, hit, run out of range (-4 per tick) */
  for(int j=0;j<MAXB;j++) if(p->b[j].on){
    struct bullet *b=&p->b[j]; int kind=b->on; int endf=0;
    b->x += p->bdx[j]; b->y += p->bdy[j];
    /* end animation of a player's bullet (Amiga $84c8, seen live): at the end of its range (or when it hits blocking ground) the bullet becomes a red splash of 3 frames ($4a4c8, $4a568, $4a608), one per tick,
       and keeps flying at 6 px per tick meanwhile; kinds 8-10 = splash frame 1-3, the slot stays busy; soldiers it touches are still killed. Shells and grenades have their explosion instead. */
    if(kind>=8){ endf=1; if(kind>=10){ b->on=0; continue; } b->on=kind+1; kind=1; }
    if(kind==6){ int f=gren_frame(b->age); if(p->fb) f+=6; p->gwant=f; }
    else {
      int bx8=b->x+8-16, by8=b->y+8;
      if(kind!=4){                                 /* B shell: no hit in flight, it explodes at the end */
        int k=hit_a(g,0,bx8,by8);                  /* hot.s: next soldier the shot touches */
        while(k>=0){
          kill_enemy(g,&g->e[k],p);
          if(kind<=2){ b->on=0; break; }  /* bullets stop (arcade bullet-end pop $98) */
          if(kind==3){ b->age=4; break; }          /* normal shell: stops and explodes */
          k=hit_a(g,k+1,bx8,by8);                  /* F shell: goes through */
        }
      }
      if(b->on==0) continue;
    }
    /* terrain ($10046..$10132): normal bullets stop at blocking ground, normal and B shells explode there; F shots and grenades fly over */
    if(endf==0) if(kind!=2) if(kind!=5) if(kind!=6){ int cell; if(terrain(g,b->x+8,b->y+8,&cell)&1){ if(b->age>4) b->age=4; } }   /* a bullet stopped by the ground ends (splash) like one at the end of its range */
    if(endf==0) b->age -= 4;
    if(endf==0) if(b->age<=0){ b->on=8; if(kind>=3) b->on=0;    /* every arcade bullet ends with sound $98 */
      if(kind>=3){ int cell; int at=terrain(g,b->x+8,b->y+8,&cell); if(at&8) destroy_wall(g,cell,p); if(at&16) destroy_fort(g,cell,p); explode(g,p,b->x,b->y); }   /* a blast on a wall blows it up ($10484); the big blast with B comes when the small explosion's 3 frames are over (see the explosion animation below) */
      if(kind>=3) continue; }
    if(b->y < -16) b->on=0;
    if(b->y > 230) b->on=0;
    if(b->x < -16) b->on=0;
    if(b->x > 208) b->on=0;
  }
  /* burning tank: flames cycle every 2 ticks; at the end it blows up, a player still inside dies */
  if(p->burn){
    p->rwant=(g->tick>>1)&3;
    p->burn--;
    if(p->burn==0){ blast_req(g,p->bx+8,p->by+3); if(p->intank){ p->intank=0; p->inv=-1; } }   /* $8968: at the end of the 70 ticks the tank blows up with the big blast ($1127e), a player still inside is thrown out and dies ($10eca) */
  }
  /* explosion animation: frames 0,1,2, one per tick */
  if(p->ex.on){ p->ex.t++; if(p->ex.t>=3){ p->ex.on=0; if(p->fb) blast_req(g,p->ex.x,p->ex.y); } }   /* Amiga $8650..$8692: after the 3 frames of the small explosion (grenade or tank shell), if B is on the big blast ($1127e) starts at its centre */
  p->ewant=p->ex.t; if(p->ewant>2) p->ewant=2;
  /* pickups */
  { int m=items_a(g,p->x,p->y);   /* hot.s: bit k = pickup k touched */
    if(m){ int bit=1; for(int k=0;k<8;k++){ if(m&bit){ g->it[k].on=0; pick(g,p,k); } bit<<=1; } } }   /* (m>>k)&1 is miscompiled at -O0 */
  /* hit: lose a life, respawn refills ammo and clears S/L/F/B ($10f68); out of lives = out of the game */
  /* a hit on a player on foot ($10eca): 24 ticks of death animation (12 frames, 2 ticks each), then the respawn ($10f68); invulnerable (and blinking
     once respawned) until 100 ticks after the hit ($13e54) */
  if(p->inv<0){ if(g->gck==3) p->inv=0; else { p->inv=100; p->dt=24; g->camp=0; SND(10); if(g->demo){ if(p==g->p) g->dai[0].dead++; else g->dai[1].dead++; } } }
  else if(p->inv>0){ if(p->wi>=2) p->inv=68+((g->tick>>1)&1)*2; else p->inv--; }   /* forced walk: no countdown, but toggle bit 1 so the sprite blinks (68/70, 4-tick period like the countdown); then a grace period */
  if(p->dt){
    int f=(24-p->dt)>>1; if(f>11) f=11;
    p->twant=48+(p==&g->p[1]?12:0)+f; p->lwant=44+f; p->moving=0;
    if(p->wet){ if(bit_is(3686,f)) p->lwant=42; else p->lwant=43; }   /* in water the legs of the fall are the splash frames ($fb70: bit 6 of the table offset picks $4a1a8 / $4a248) */
    p->dt--;
    if(p->dt==0){
#ifdef UNLIM
      if(g->rec!=0) p->lives--;   /* the debug build has infinite lives, except while recording a demo (the game over is recorded) */
#else
      if(g->demo==0) p->lives--; else if(g->rec!=0) p->lives--; else if(p->lives>1) p->lives--;   /* the demo never takes the last life (no GAME OVER in the attract demo) */
#endif
      respawn(g,p,80);
      if(p->lives<=0){ p->on=0; p->intank=0; p->burn=0; p->wi=0; }
    }
  }
}
/* tank engine and the burning-tank alarm.  Arcade engine ($36xx in the arcade main CPU: while the stick is held, a counter
   steps every frame and every 8th frame sends sound $A0, an 8-frame chug): here the arcade chug sample every 4 ticks (8 frames) while a
   driving player moves; silent when the tank stands still (the Amiga looped its engine all the time) */
static void snd_vehicle(struct game *g){
  int on=0, burn=0, turn=0;
  for(int i=0;i<2;i++){ struct player *p=&g->p[i]; if(p->on) if(p->intank){ if(p->burn) burn=1; else if(p->moving){ on=1; if(p->lf) turn=1; if(p->rt) turn=1; } } }
  if(burn) if((g->tick&7)==0) SND(8);
  /* Amiga engine (traced in the original): the game restarts the 36-frame engine effect every 2 frames while the tank drives straight
     (up/down) and every 4 frames while it steers left/right, so only the start of the effect is ever heard (a quick machine buzz) */
  if(on){
    int thr=1; if(turn) thr=2;
    if(SNDENG==0){ if(turn) SND2(2); else SND(3); }   /* steering left/right has its own 4-frame sound (effect 16) */
    SNDENG++; if(SNDENG>=thr) SNDENG=0;
  } else SNDENG=0;
}
/* one player's movement for this frame: normal pad control, or the forced walk (start lock: no input until W 130; walk-in: forced up, steering and fire allowed) */
static void move_one(struct game *g,struct player *p,struct player *o,int i,int *s){
  if(p->dt){ p->moving=0; return; }
  if(p->wi==1){   /* waiting below the screen */
    p->moving=0; p->y=232;
    if(p->wnp==99){ if(g->fr>=SF_PL){ p->wi=3; p->wnp=0; p->y=START_Y; p->gdir=0; p->inv=70; } return; }   /* level start: appear, then the forced scroll */
    if(p->wdl>0) p->wdl--;
    if(p->wdl==0){ p->wi=2; p->wnp=0; p->inv=70; p->gdir=0; }
    return;
  }
  if(p->wi==3){
    p->lf=0; p->rt=0; p->ffire=0; p->ufire=0; p->bkey=0; p->am=0; p->anew=0; p->adly=0; p->fire=0;
    if(g->W>=LOCK_W){ p->wi=0; p->inv=60; }   /* 2 s of grace: the first gunner is at the top edge */
  }
  if(p->wi>=2){
    int y0=p->y;
    p->up=1; p->dn=0;
    move_player_a(g,p,o,i,s); aim_set(p);
    if(p->wi==2){
      if(p->y<=WI_Y){ p->wi=0; p->inv=70; }
      else { int prog=0; if(p->y<y0) prog=1; if(*s) prog=1; if(prog) p->wnp=0; else p->wnp++; if(p->wnp>=4){ p->wi=0; p->inv=70; if(p->y>BOTTOMX) p->y=BOTTOMX; } }   /* blocked by scenery: stops short (never below the screen) */
    }
    return;
  }
  move_player_a(g,p,o,i,s); aim_set(p);
}
#define ARC_GREY 0x444   /* the arcade's grey on its title, high-score and level-start screens: RGB (82,80,82) measured from the arcade game = Genesis 0x444 (87); this and the high-score table / OPTIONS / CONTROLS backgrounds were 0x666, too light */
#define START_GREY ((PS->rk==0)?0x000:ARC_GREY)   /* the level-start background = the high score table's: black with the Amiga FONT COLOR, the arcade grey with ARCADE */
static void load_game_vram(int bg,int sgc){   /* bg 1: the backdrop shows palette line 2 colour 15 (the start grey) until start_game turns the display on, so the screen before (high score table, cutscene) stays its colour while the game loads */
  VDP_CTRL32=CRAM_W(0);
  for(int i=0;i<16;i++) VDP_DATA=pal0[i];
  for(int i=0;i<16;i++) VDP_DATA=pal1[i];
  for(int i=0;i<16;i++){ if(i==15 && bg) VDP_DATA=sgc; else VDP_DATA=pal2[i]; }
  for(int i=0;i<16;i++) VDP_DATA=pal3[i];   /* line 3: HUD (Amiga font and icons) */
  VDP_CTRL32=VRAM_W(0); for(int i=0;i<8;i++) VDP_DATA32=0;   /* cell 0: blank */
  for(int sg=0;sg<N_SEG;sg++){
    int sc=seg_tab[sg*3], sn=seg_tab[sg*3+1], so=seg_tab[sg*3+2];
    VDP_CTRL32=VRAM_W((u32)sc*32);
    for(int i=0;i<sn*8;i++) VDP_DATA32=spr_cells[so*8+i];
  }
  if(PS->rk==0){   /* FONT COLOR: AMIGA = the in-game font in the Amiga gradient (glyph cells with ink by row; four unused entries of palette line 3) */
    VDP_CTRL32=VRAM_W((u32)FONT_BASE*32); for(int i=0;i<N_FONTCELLS*8;i++) VDP_DATA32=font_cells_g[i];
    VDP_CTRL32=CRAM_W(3*32+1*2); VDP_DATA=0xEEE;
    VDP_CTRL32=CRAM_W(3*32+5*2); VDP_DATA=0xAAA;
    VDP_CTRL32=CRAM_W(3*32+8*2); VDP_DATA=0x777;
    VDP_CTRL32=CRAM_W(3*32+9*2); VDP_DATA=0x444;
  }
  VDP_CTRL32=VRAM_W(PLANE_B);
  for(int i=0;i<64*32;i++) VDP_DATA=0;
  PAD1_CTRL=0x40; PAD2_CTRL=0x40;
  VDP_CTRL32=VRAM_W(HSCR); VDP_DATA=0; VDP_DATA=56;
  VDP_CTRL32=VRAM_W(0xC000); for(int i=0;i<64*28;i++) VDP_DATA=0;
  put_border();
  VDP_CTRL32=VRAM_W(0xD000); for(int i=0;i<16;i++) VDP_DATA=0;   /* sprite table: no stale sprites (random at power-on, or left by the cutscene) */
  VDP_CTRL32=0x40000010; VDP_DATA=0; VDP_DATA=0;   /* VSRAM: no vertical scroll */
  if(bg) VDP_CTRL=0x872F; else VDP_CTRL=0x8700;   /* backdrop: palette 0 colour 0 (the screens change it), or the start grey */
}
#include "demoai.h"
/* attract demo start (screens.c start_game): AI state, fixed random state, player 2 (DEMO_2P) */
static void demo_init(struct game *g,int two){
  demo_ai_init(g);
  if(two){ start_pl(&g->p[1],123); g->twop=1; }
}
#include "screens.c"
static void rec_count(struct game *g){   /* recording: 30 s countdown next to REC (information only; the recording runs until the game over) */
  volatile short *ls=(volatile short*)0xFF0054;   /* last second shown (no static: RAM is out of PC-relative range) */
  if(g->cvp!=0) return;
  if(g->cvn<28) return;
  int el=(int)(u16)(VBCOUNT-(u16)g->dst); int t=1800-el+59; int sec=0; while(t>=60){ t-=60; sec++; } if(sec>30) sec=30;   /* no division: it calls a library routine out of branch range */
  if(g->fr<=SF_WIPE+30) *ls=-1;
  if(sec!=*ls){ *ls=sec; put_num(22,26,sec,2); }
}
static int game_loop(struct game *g){
  for(;;){
    /* Every frame (60 Hz): wait for scanline g->lt, read the pads, move the players and the scroll 1 px, build the sprite table,
       then push() at the very next VBlank. Every second frame also runs the 30 Hz game tick like the Amiga original. */
    while(VDP_CTRL&8);
    short *lp=&g->lt2; if((g->fr+1)&1) lp=&g->lt;
    for(;;){ int v=(int)(VDP_HV>>8); if(v>=*lp) if(v<224) break; }
    u16 vb0=VBCOUNT;
    if(*(volatile u16*)0xFF0044){   /* test hook: copy n words of VRAM from byte address ($FF0046) to $FFA000 */
      u32 a=*(volatile u16*)0xFF0046; int n=*(volatile u16*)0xFF0048; u16 *o=(u16*)0xFFA000;
      VDP_CTRL32=(((a)&0x3FFFu)<<16)|(((a)>>14)&3u);
      for(int i=0;i<n;i++) o[i]=VDP_DATA;
      *(volatile u16*)0xFF0044=0;
    }
    if(*(volatile u16*)0xFF004A){   /* test hook: terrain probe at (x $FF004C, y $FF004E) -> attr $FF0050, cell $FF0052 */
      int cell; int a=terrain(g,*(volatile short*)0xFF004C,*(volatile short*)0xFF004E,&cell);
      *(volatile u16*)0xFF0050=a; *(volatile short*)0xFF0052=cell; *(volatile u16*)0xFF004A=0;
    }
    if(g->demo){   /* attract demo: START on either pad starts a game (not while recording); the length is fixed so the cycle matches the song */
      if(g->rec!=1){ int k=demo_pads(); if(k) return k; }
      { u16 el=(u16)(VBCOUNT-(u16)g->dst); if((int)el>=g->dfr){ if(g->rec==1) rec_finish(g); return -1; } }   /* real time (vblanks), not loop passes: slow frames must not stretch the demo */
      if(g->rec==0) demo_ai(g);          /* demoai.c drives both players */
      if(g->rec>=2) demo_replay(g);      /* the recorded play (ROM or SRAM) */
    }
    snd_test_hook();
    if(g->demo==0) read_pads(g);
    if(g->rec==1){ read_one((volatile u8*)0xA10003,&g->p[0]); read_one((volatile u8*)0xA10005,&g->p[1]); rec_frame(g); }   /* recording: the pads as in a game (START ignored), every change goes to the SRAM */
    snd_pause(g->paused);   /* snd_pause keeps its own latch ($FF00A8); $FF007A is the title's test counter */
    if(g->paused){ g->fr++; int ev=(int)(VDP_HV>>8); (void)ev; while(!(VDP_CTRL&8)); push(g); continue; }
    if(g->cont>0){   /* continue prompt: the game stands still, one second per step; START (read_pads) brings the player back */
      g->fr++; g->cc++;
      if(g->cc>=60){ g->cc=0; g->cont--;
        if(g->cont>0) put_char(18,14,'0'+g->cont);
        else { clear_text(15,12,8); clear_text(18,14,1); clear_text(13,16,11); clear_text(13,13,11); g->over=150; g->gov=1; hud_player(g,0); hud_player(g,1); put_text(14,13,"GAME OVER"); snd_music(2); } }
      while(!(VDP_CTRL&8)); push(g); continue;
    }
    g->fr++; int istick=g->fr&1;
    if(g->fr>=SF_WIPE) if(g->cvn<28){ int n=(g->fr-SF_WIPE+1)*2; if(n>28) n=28; g->cvn=n; }   /* arcade: 9 frames of grey, then 14 frames of wipe (2 rows of 8 px per frame) */
    if(g->cvp==2){ g->cvp=0; g->cvf=-1; if(g->demo) if(g->rec==1) put_text(18,26,"REC "); }   /* the wipe cleared the label row */
    if(g->rec==1) rec_count(g);
    if(g->demo) if(g->rec!=1) if(g->cvp==0) if(g->over==0){   /* demo / playback: PUSH START flashes over the middle of the playfield (plane A, priority 1; plane B scrolls, so it stays put), 32 frames on, 32 off like the title */
      int on=(g->fr>>5)&1;
      if(on!=g->cvf){ g->cvf=on; if(on) put_text(13,13,"PRESS START"); else clear_text(13,13,11); }
    }
    if(g->endt>0){ g->endt--; if(g->endt==0){ g->endt=-1; g->over=2; } }
    if(g->over){
      if(istick) if(g->demo) if(g->over==26) snd_music(-1);   /* demo: the game over tune is cut after the fanfare (4.1 s; the arcade track goes on into another song at 5 s) */
      if(istick) if(--g->over==0){ if(g->rec==1) rec_finish(g); if(g->rec==3) return -1; return 0; }   /* (rec 2, the ROM demo: back to the attract flow, which shows GAME OVER over the last picture) */   /* a recording ends with the game over */   /* game over finished: back to the screens (high-score entry) */
      goto tick_end;
    }
    /* speed setting (title screen): 0 Amiga NTSC, 1 Amiga PAL feel (1 tick pair in 6 skipped: everything x5/6),
       2 arcade (players/scroll 3 of 4 frames, soldiers 3 of 4 ticks), 3 arcade ratio (2 of 3); bullets unchanged in 2 and 3 */
    int fskip=0, tskip=0;
    { int sp=PS->spd;
      g->mc++; if(g->mc>=12) g->mc=0;
      if(istick){ g->tc++; if(g->tc>=12) g->tc=0; g->pskip=0;
        if(sp==1){ if(g->tc==5) g->pskip=1; if(g->tc==11) g->pskip=1; } }
      if(sp==2){ if(g->mc==3) fskip=1; if(g->mc==7) fskip=1; if(g->mc==11) fskip=1; if(g->tc==3) tskip=1; if(g->tc==7) tskip=1; if(g->tc==11) tskip=1; }
      if(sp==3){ if(g->mc==2) fskip=1; if(g->mc==5) fskip=1; if(g->mc==8) fskip=1; if(g->mc==11) fskip=1; if(g->tc==2) tskip=1; if(g->tc==5) tskip=1; if(g->tc==8) tskip=1; if(g->tc==11) tskip=1; }
      if(sp==1){ if(g->mc==5) fskip=1; if(g->mc==11) fskip=1; }   /* Amiga PAL: players and the scroll pause 1 frame in 6 (10 short stops a second) instead of stopping with the skipped tick pair (2 frames in 12) */
      if(g->pskip) if(sp!=1) goto frame_draw;
    }
    if(fskip==0)
    { /* players and the scroll: both may ask; forward wins, one px per frame */
      int s0=0, s1=0;
      struct player *p0=g->p, *p1=p0+1;
      if(p0->on) move_one(g,p0,p1,0,&s0);   /* hot.s move_player_a inside; a dying player stands still */
      if(p1->on) move_one(g,p1,p0,1,&s1);
      int sc=0; if(s0==1) sc=1; if(s1==1) sc=1;
      if(sc==0){ if(s0==-1) sc=-1; if(s1==-1) sc=-1; }
      if(sc){
        g->W+=sc; if(g->W>g->maxW) g->maxW=g->W; g->camp=0;
        world_shift_a(g,sc);   /* hot.s */
        /* the player who is not driving the scroll is carried with the world */
        if(p0->on) if(s0!=sc) if(p0->wi!=1){ p0->y+=sc; if(p0->wi==0) if(p0->y>BOTTOMX) p0->y=BOTTOMX; if(p0->y<0) p0->y=0; }
        if(p1->on) if(s1!=sc) if(p1->wi!=1){ p1->y+=sc; if(p1->wi==0) if(p1->y>BOTTOMX) p1->y=BOTTOMX; if(p1->y<0) p1->y=0; }
      }
    }
    if(g->pskip) goto frame_draw;   /* the skipped tick pair (Amiga PAL): the rest of the game stands still */
    if(!istick){   /* second half of the 30 Hz tick, one frame later (keeps every frame under the 262-line budget) */
      if(g->tick){ snd_vehicle(g); b3_tick(g); shots_tick(g); ex_update(g); blast_update(g); wexp_update(g); build_xs(g); }
      goto frame_draw;
    }
    /* ---- 30 Hz game tick ---- */
    g->tick++;
    smooth_save(g);   /* positions before this tick: drawn half way on this frame (soldiers, enemy tanks, enemy shots move 2-4 px per tick) */
    { struct player *pp=g->p; if(pp->on) tick_player(g,pp); pp++; if(pp->on) tick_player(g,pp); }
    if(g->p[0].on==0) if(g->p[1].on==0) if(g->over==0) if(g->cont==0){
      int can=0;   /* a player who is out (no lives) and still has a credit can continue */
      for(int q=0;q<2;q++) if(g->p[q].lives==0) if(g->p[q].cred>0){ if(q==0) can=1; if(q==1) if(g->twop) can=1; }   /* (a player 2 who never joined has credits too, but cannot continue: without this a 1-player game out of credits counted down for nothing) */
      if(g->rec!=0) can=0;   /* recorded demos (yours, in the ROM or the SRAM) end with the game over */   /* recording: no continue, the game over is recorded */
      if(can){ g->cont=9; g->cc=0; put_text(15,12,"CONTINUE"); put_char(18,14,'9'); put_text(13,16,"PRESS START"); }
      else { g->over=150; g->gov=1; clear_text(13,13,11); hud_player(g,0); hud_player(g,1); put_text(14,13,"GAME OVER"); snd_music(2); }
    }   /* frozen game, free continue: START on either pad within 9 seconds */
    /* random soldiers ($b250) are only rolled from the forward-scroll routine, once per 2 px of scroll, and not during the start lock:
       no scrolling = no new random enemies (blue: 1/16 per roll, up to 3 at X 140/150/160 at the top, records 11-13; red ($b354): 4 slots, each 1/256 per roll, records 14-17) */
    { long rw=g->maxW;   /* random rolls only on new ground (past the furthest point reached), like the arcade */
      int dw=(int)(rw-g->lw); int rolls=0; g->lw=rw;
      if(dw<0) dw=0;
      if(dw>8) dw=0;
      g->racc+=dw;
      while(g->racc>=2){ g->racc-=2; rolls++; }
      if(g->p[0].wi==3) rolls=0;
      if(rolls>4) rolls=4;
      for(int r=0;r<rolls;r++){
        if(g->noblue==0) if(g->gck==0) if((rnd()&15)==1) for(int k=0;k<3;k++){ if(g->e[11+k].on==0) { int cell; if((terrain(g,76+10*k+16,-10+23,&cell)&1)==0) spawn_rand(g,11+k,6+k,76+10*k,-10); } }
        if(g->nored==0) for(int k=0;k<4;k++) if((rnd()&255)==63){ if(g->e[14+k].on==0) { int cell; if((terrain(g,86+10*k+16,-14+23,&cell)&1)==0) spawn_rand(g,14+k,2+k,86+10*k,-14); } }
      }
    }
    /* parked tanks and pickups scroll off at the bottom */
    { int lim=280;   /* kept 48 px below the screen, so scrolling back (at most 48 px) finds them again */
      for(int k=0;k<MAXT;k++) if(g->tk[k].on){ if(g->tk[k].y > lim) g->tk[k].on=0; }
      for(int k=0;k<8;k++) if(g->it[k].on){ if(g->it[k].y>lim) g->it[k].on=0; } }
    spawn_script(g);
    /* enemy tanks ($99ee/$a154): 2 px/tick along a fixed line for 40 ticks, then reverse; aim at the nearest player, 1/32 shot per tick */
    for(int k=0;k<MAXET;k++) if(g->et[k].on){
      struct etank *q=&g->et[k];
      q->cnt++; if(q->cnt>=40){ q->cnt=0; q->dir=-q->dir; }
      int vdx=0, vdy=0;
      if(q->var==0) vdx=2;
      if(q->var==1) vdy=2;
      if(q->var==2){ vdx=2; vdy=2; }
      if(q->var==3){ vdx=-2; vdy=2; }
      { /* port fix: an enemy tank turns back at water / shore / blocked ground (the original ignored the terrain); a tank already standing on such a cell moves on */
        int nx=q->x+vdx*q->dir, ny=q->y+vdy*q->dir, cell;
        int bad=0;
        if(terrain(g,nx+16,ny+16,&cell)&3) { if((terrain(g,q->x+16,q->y+16,&cell)&3)==0) bad=1; }
        if(bad){ q->dir=-q->dir; q->cnt=40-q->cnt; if(q->cnt>=40) q->cnt=0; }
        else { q->x=nx; q->y=ny; }
      }
      struct player *t=nearest(g,q->x,q->y);
      int adx=0, ady=0;
      int pxl=t->x-16; if(pxl>q->x) adx=1; else { if(pxl+32<q->x) adx=-1; }
      int pyl=t->y-16; if(pyl>q->y) ady=1; else { if(pyl+32<q->y) ady=-1; }
      if(adx==0) if(ady==0) ady=1;
      q->ft=dir_of(adx,ady);
      if(q->y>250){ q->on=0; continue; }
      if(q->x<-30){ q->on=0; continue; }
      if(q->x>230){ q->on=0; continue; }
      if((rnd()&31)==0){
        if(q->y>-8) if(g->hbk==0){
          /* $9204: the tank fires the explosive shell (kind 1, gfx $4a748, range 60): no hit in flight, explodes at the end; one tank shell at a time ($12914) */
          int busy=0; if(g->tsh) if(g->eb[g->tsh-1].on==6) busy=1;
          if(busy==0){ int j=eb_free(g); if(j>=0){ eb_fire(g,6,q->x+14,q->y+16,adx*4,ady*4,60,S_TS0); g->tsh=j+1; } }
        }
      }
    }
    /* soldiers: death animation, AI ($a7d6) at 2 px per tick, terrain, contact with either player (hot.s) */
    if(g->gck==0) if(tskip==0){ soldiers_a(g); if(*(volatile u16*)0xFF0078){ *(volatile u16*)0xFF0078=0; SND(0); } }
    end_check(g); if(mdp_st>=2) gate_music(g->W);
    blast_update2(g); ex_update2(g); wexp_update2(g);
    hud_player(g,g->tick&1);   /* one player's HUD per tick */
    frame_draw:
    stream_rows(g);
    if(g->xp==0) if(g->maxW>=288) purge_extras(g);
    g->vs=(255-(int)(g->W+223))&255;
    build_sprites(g); g->hs_on=0;
    tick_end:
    snd_flush();
    { int ev=(int)(VDP_HV>>8); int late=(int)(u16)(VBCOUNT-vb0);   /* VBlanks that started while this frame's work ran: late > 0 = over budget */
      if(late>0){ *lp-=40; if(*lp<0) *lp=0; }
      else if(ev>=224){ *lp-=40; if(*lp<0) *lp=0; }
      else if(ev<*lp){ *lp-=40; if(*lp<0) *lp=0; }
      else { int slack=224-ev; if(slack>40){ if(*lp<190) (*lp)++; } else if(slack<24){ *lp-=8; if(*lp<0) *lp=0; } } }
    while(!(VDP_CTRL&8));
    push(g);
  }
}

static void reset(void){
  *(volatile u32*)0xFF0000=0xC0DEFACEu;
  if(*(volatile u8*)0xA10001&15){ volatile u32 *tmss=(volatile u32*)0xA14000; *tmss=0x53454741; }   /* TMSS unlock only where the console has one (version register bits 0-3): early models have nothing at $A14000 and BlastEm stops on the write */
  for(int i=0;i<(int)(sizeof regs/2);i++) VDP_CTRL=regs[i];
  load_game_vram(0,0);
  struct game *g=G;
  sram_load();
  snd_init(); mdp_detect();
  VDP_CTRL=0x8134;
  /* display stays off until the first screen is built (screens.c scr_show): at power-on VRAM/VSRAM are random on real hardware and some emulators */
  __asm__ volatile(".short 0x46FC,0x2000":::"memory");   /* allow the vertical interrupt (level 6) */
  sega_logo();
  for(;;){ int np=attract(g); play_game(g,np); }
}
