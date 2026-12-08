/* ---------- screens: title with the speed setting, BEST 10 RANKING, attract demo, name entry in the table, SRAM ----------
   Included by main28.c. The screens own the whole VRAM; load_game_vram() rebuilds the game's VRAM before a game or the demo. */
#include "scrdata.h"
#include "cutdata.h"
#define PS_MAGIC 0x494B5731   /* 'IKW1' */
#define SRAMB ((volatile u8*)0x200001)
#define NWHEEL 32             /* A-Z, 0-4, blank (LEFT = backspace) */
static int sglyph(int ch){
  if(ch>='0'){ if(ch<='9') return ch-'0'; }
  if(ch>='A'){ if(ch<='Z') return ch-'A'+10; }
  if(ch=='-') return 37; if(ch=='.') return 38; if(ch==':') return 39; if(ch=='<') return 40; if(ch=='>') return 41;
  if(ch=='!') return 42; if(ch=='/') return 43; if(ch=='{') return 44;
  return 36;
}
static void sput(int col,int row,int ch,int line){
  VDP_CTRL32=VRAM_W(0xC000+(u32)(row*64+col)*2);
  VDP_DATA=(u16)((line<<13)|(SCR_FONT_CELL+sglyph(ch)));
}
static void stext(int col,int row,const char *t,int line){ while(*t){ sput(col++,row,*t,line); t++; } }
static void sblank(int col,int row,int n){ for(int k=0;k<n;k++) sput(col+k,row,' ',0); }
static void snum(int col,int row,long v,int line){   /* 6 digits, leading blanks */
  static const long pw[6]={100000,10000,1000,100,10,1};
  int st=0;
  for(int i=0;i<6;i++){ int d=0; while(v>=pw[i]){ v-=pw[i]; d++; } if(d) st=1; if(i==5) st=1; if(st) sput(col+i,row,'0'+d,line); else sput(col+i,row,' ',line); }
}
/* raw pad bits (3-button read): 1 up 2 down 4 left 8 right 16 A 32 B 64 C 128 START */
static int pad_raw(volatile u8 *d){
  *d=0x40; (void)*d; u8 a=*d; *d=0x00; (void)*d; u8 b=*d; *d=0x40; (void)*d;
  int r=0;
  if((a&1)==0) r|=1; if((a&2)==0) r|=2; if((a&4)==0) r|=4; if((a&8)==0) r|=8;
  if((b&16)==0) r|=16; if((a&16)==0) r|=32; if((a&32)==0) r|=64; if((b&32)==0) r|=128;
  return r;
}
static int pad_cur(int i){ if(i) return pad_raw((volatile u8*)0xA10005); return pad_raw((volatile u8*)0xA10003); }
/* new presses since last call for pad i (updates PS->prev) */
static int pad_press(int i,int cur){ int p=cur&~PS->prev[i]; PS->prev[i]=cur; return p; }
static void wait_vb(void){ while(VDP_CTRL&8); while(!(VDP_CTRL&8)); snd_dbg(); }
/* START on either pad during a demo frame: 1 or 2 */
static int demo_pads(void){
  int c0=pad_cur(0), c1=pad_cur(1);
  int p0=pad_press(0,c0), p1=pad_press(1,c1);
  if(p0&128) return 1;
  if(p1&128) return 2;
  return 0;
}
/* ---- SRAM: 'IKW1', speed, 10 x (score 4 bytes, name 5 bytes), 16-bit sum (odd bytes from $200001) ---- */
static void sram_wb(int i,int v){ SRAMB[i+i]=(u8)v; }
static int sram_rb(int i){ return SRAMB[i+i]; }
static void hs_defaults(void){
  for(int k=0;k<10;k++){
    long s=29000; for(int j=0;j<k;j++) s-=1000; if(k==0) s=30000;   /* 30000, 28000, 27000 ... 20000 (arcade) */
    PS->t[k].score=s;
    PS->t[k].name[0]='I'; PS->t[k].name[1]='K'; PS->t[k].name[2]='A'; PS->t[k].name[3]='R'; PS->t[k].name[4]='I'; PS->t[k].name[5]=0;
  }
}
static int perm_ok(short *a,int n){   /* a button assignment must be a permutation of 0..n-1 */
  for(int i=0;i<n;i++){
    if(a[i]<0) return 0;
    if(a[i]>=n) return 0;
    for(int j=0;j<i;j++) if(a[j]==a[i]) return 0;
  }
  return 1;
}
static int c6_ok(short *a){   /* the first three entries are C, Z and MODE (2, 5, 6) in some order */
  for(int i=0;i<3;i++){
    if(a[i]!=2) if(a[i]!=5) if(a[i]!=6) return 0;
    for(int j=0;j<i;j++) if(a[j]==a[i]) return 0;
  }
  return 1;
}
static void ctl_def1(struct pctl *c){
  c->six=1; c->aut=0;
  c->c3[0]=0; c->c3[1]=1; c->c3[2]=2;                         /* fire up A, fire forward B, grenade C */
  c->c6[0]=2; c->c6[1]=5; c->c6[2]=6; c->c6[3]=0; c->c6[4]=0; c->c6[5]=0;   /* fire C, grenade Z, spare MODE (fire and grenade choose among C Z MODE; the aim buttons are fixed: X left, Y up, A down, B right) */
}
static void ctl_defaults(void){ ctl_def1(&PS->ct[0]); ctl_def1(&PS->ct[1]); PS->music=0; PS->tmus=1; PS->tsfx=1; PS->rdone=0; PS->rhold=0; PS->ovs=1; }
/* SRAM bytes 100..125: 'C', music, 2 x (6-button enabled, auto fire, 3 + 6 assignments), 16-bit sum */
static void ctl_wb(int *o,unsigned *sum,int v){ sram_wb(*o,v); *sum+=v; (*o)++; }
static void ctl_save(void){
  int o=100; unsigned sum=0;
  ctl_wb(&o,&sum,'C'); ctl_wb(&o,&sum,PS->music);
  for(int pl=0;pl<2;pl++){
    struct pctl *c=CTL(pl);
    ctl_wb(&o,&sum,c->six); ctl_wb(&o,&sum,c->aut);
    for(int k=0;k<3;k++) ctl_wb(&o,&sum,c->c3[k]);
    for(int k=0;k<6;k++) ctl_wb(&o,&sum,c->c6[k]);
  }
  sram_wb(o,(int)((sum>>8)&255)); sram_wb(o+1,(int)(sum&255));
  sram_wb(126,0xA0+PS->ovs);   /* OVERSCAN (outside the sum: an older save simply has no tag and stays CROP) */
  sram_wb(127,0xB0+PS->rk);    /* FONT COLOR: 0 AMIGA, 1 ARCADE (outside the sum; no tag = AMIGA) */
}
static int ctl_rb(int *o,unsigned *sum){ int v=sram_rb(*o); *sum+=v; (*o)++; return v; }
static int ctl_load(void){   /* 1 = valid */
  int o=100; unsigned sum=0;
  if(ctl_rb(&o,&sum)!='C') return 0;
  int mu=ctl_rb(&o,&sum);
  struct pctl t[2];
  for(int pl=0;pl<2;pl++){
    struct pctl *c=&t[0]; if(pl) c=&t[1];
    c->six=ctl_rb(&o,&sum); c->aut=ctl_rb(&o,&sum);
    for(int k=0;k<3;k++) c->c3[k]=ctl_rb(&o,&sum);
    for(int k=0;k<6;k++) c->c6[k]=ctl_rb(&o,&sum);
  }
  unsigned st=(unsigned)(sram_rb(o)<<8)|(unsigned)sram_rb(o+1);
  if((sum&0xffff)!=st) return 0;
  if(mu>1) return 0;
  for(int pl=0;pl<2;pl++){
    struct pctl *c=&t[0]; if(pl) c=&t[1];
    if(c->six>1) return 0;
    if(c->aut>5) return 0;
    if(perm_ok(c->c3,3)==0) return 0;
    if(c6_ok(c->c6)==0) return 0;
  }
  PS->music=mu;
  for(int pl=0;pl<2;pl++){
    struct pctl *c=&t[0]; if(pl) c=&t[1];
    struct pctl *d=CTL(pl);
    d->six=c->six; d->aut=c->aut;
    for(int k=0;k<3;k++) d->c3[k]=c->c3[k];
    for(int k=0;k<6;k++) d->c6[k]=c->c6[k];
  }
  return 1;
}
static void sram_save(void){
  *(volatile u8*)0xA130F1=1;
  int o=0; unsigned sum=0;
  sram_wb(0,'I'); sram_wb(1,'K'); sram_wb(2,'W'); sram_wb(3,'1'); sram_wb(4,PS->spd);
  sum='I'+'K'+'W'+'1'+PS->spd; o=5;
  for(int k=0;k<10;k++){
    long s=PS->t[k].score;
    int b0=(int)((s>>24)&255), b1=(int)((s>>16)&255), b2=(int)((s>>8)&255), b3=(int)(s&255);
    sram_wb(o,b0); sram_wb(o+1,b1); sram_wb(o+2,b2); sram_wb(o+3,b3); sum+=b0+b1+b2+b3; o+=4;
    for(int j=0;j<5;j++){ int c=PS->t[k].name[j]; sram_wb(o,c); sum+=c; o++; }
  }
  sram_wb(o,(int)((sum>>8)&255)); sram_wb(o+1,(int)(sum&255));
  ctl_save();
  *(volatile u8*)0xA130F1=0;
}
static void sram_load(void){
  *(volatile u8*)0xA130F1=1;
  int ok=1;
  if(sram_rb(0)!='I') ok=0; if(sram_rb(1)!='K') ok=0; if(sram_rb(2)!='W') ok=0; if(sram_rb(3)!='1') ok=0;
  unsigned sum=0; int o=0;
  for(o=0;o<95;o++) sum+=sram_rb(o);
  unsigned st=(unsigned)(sram_rb(95)<<8)|(unsigned)sram_rb(96);
  if((sum&0xffff)!=st) ok=0;
  if(ok){
    PS->spd=sram_rb(4); if(PS->spd>3) PS->spd=0;
    o=5;
    for(int k=0;k<10;k++){
      long s=0; for(int j=0;j<4;j++){ s=(s<<8)|sram_rb(o); o++; }
      PS->t[k].score=s;
      for(int j=0;j<5;j++){ PS->t[k].name[j]=(char)sram_rb(o); o++; }
      PS->t[k].name[5]=0;
    }
  }
  ctl_defaults();
  int cok=0; if(ok) cok=ctl_load();
  PS->rk=0; if(ok){ int rk=sram_rb(127); if(rk==0xB1) PS->rk=1; }   /* FONT COLOR: default AMIGA (an old OVERLAY tag, 0xB2, or none, reads as AMIGA) */
  if(ok){ int ov=sram_rb(126); if(ov==0xA1) PS->ovs=1; if(ov==0xA0) PS->ovs=0; }   /* default FULL; a save that chose CROP keeps it */
  if(ok) if(cok==0) PS->spd=1;   /* first start of this version with an older save: Amiga PAL is the new default speed */
  *(volatile u8*)0xA130F1=0;
  if(ok==0){ PS->spd=1; hs_defaults(); sram_save(); }
  else if(cok==0) sram_save();
#ifndef UNLIM
  PS->spd=1;   /* the speed switch lives in the debug build's OPTIONS: the normal build always runs Amiga PAL */
#endif
  PS->magic=PS_MAGIC; PS->prev[0]=0xff; PS->prev[1]=0xff; PS->dcyc=0;
}
/* ---- screen VRAM setup ---- */
static void ovs_apply(void){   /* OVERSCAN changed on a plain grey screen: top and bottom rows grey (FULL) or black (CROP) at once */
  int v=0; if(PS->ovs) v=2046;
  VDP_CTRL32=VRAM_W(PLANE_B); for(int k=0;k<40;k++) VDP_DATA=v;
  VDP_CTRL32=VRAM_W(PLANE_B+(u32)(27*64)*2); for(int k=0;k<40;k++) VDP_DATA=v;
}
static void scr_begin(void){
  VDP_CTRL=0x8134;   /* display off while uploading */
  VDP_CTRL32=VRAM_W(0xC000); for(int i=0;i<64*32;i++) VDP_DATA=0;
  VDP_CTRL32=VRAM_W(PLANE_B); for(int i=0;i<64*32;i++) VDP_DATA=0;
  /* like the title: grey in rows 1-25 (200 px, plane B, a solid cell of palette index 5), black bars above and below (backdrop = black) */
  VDP_CTRL32=VRAM_W(2046*32); for(int i=0;i<8;i++) VDP_DATA32=0x55555555u;
  for(int r=1;r<27;r++){ VDP_CTRL32=VRAM_W(PLANE_B+(u32)(r*64)*2); for(int k=0;k<40;k++) VDP_DATA=2046; }   /* CROP: one black row at the bottom (row 27) */
  if(PS->ovs){ VDP_CTRL32=VRAM_W(PLANE_B); for(int k=0;k<40;k++) VDP_DATA=2046; VDP_CTRL32=VRAM_W(PLANE_B+(u32)(27*64)*2); for(int k=0;k<40;k++) VDP_DATA=2046; }   /* FULL: no bars */
  VDP_CTRL32=VRAM_W(HSCR); VDP_DATA=0; VDP_DATA=0;
  VDP_CTRL32=0x40000010; VDP_DATA=0; VDP_DATA=0;   /* VSRAM: no vertical scroll */
  VDP_CTRL32=VRAM_W(0xD000); for(int i=0;i<4;i++) VDP_DATA=0;   /* sprite 0 off screen, end of list */
  VDP_CTRL32=VRAM_W((u32)SCR_FONT_CELL*32); for(int i=0;i<SCR_NFONT*8;i++) VDP_DATA32=p_scr_font[i];
  /* palettes: line 0 green text on grey (ranking), line 1 white (entry rows / prompts), line 2 yellow (1UP/2UP tags), line 3 title picture */
  VDP_CTRL32=CRAM_W(0);
  VDP_DATA=0x000; VDP_DATA=0x000; VDP_DATA=0xA88; VDP_DATA=0xAAA; VDP_DATA=0x080; VDP_DATA=ARC_GREY; for(int i=6;i<16;i++) VDP_DATA=0;   /* arcade font colours: 1 black cell, 2 blue-grey, 3 light grey, 4 green */
  VDP_DATA=ARC_GREY; VDP_DATA=0x000; VDP_DATA=0xA88; VDP_DATA=0xAAA; VDP_DATA=0x080; for(int i=5;i<16;i++) VDP_DATA=0;
  VDP_DATA=ARC_GREY; VDP_DATA=0x000; VDP_DATA=0x4AA; VDP_DATA=0x4EE; VDP_DATA=0x0A0; for(int i=5;i<16;i++) VDP_DATA=0;   /* line 2: yellow variant (1UP/2UP tags, the name being entered) */
  for(int i=0;i<16;i++) VDP_DATA=p_title_pal[i];
  VDP_CTRL=0x8700;
}
/* OPTIONS / CONTROLS in the title-menu style: cyan letters with a blue drop shadow, no black cell (line 0 = headings and hints, line 1 = the items) */
#define OPT0INK 0xEC6
#define OPT1INK 0xEC6
#define OPTSH 0xE40
static void opt_style(void){
  VDP_CTRL32=VRAM_W((u32)SCR_FONT_CELL*32); for(int i=0;i<SCR_NFONT*8;i++) VDP_DATA32=p_scr_font_shd[i];
  VDP_CTRL32=CRAM_W(0); VDP_DATA=0x000; VDP_DATA=ARC_GREY; VDP_DATA=OPT0INK; VDP_DATA=OPT0INK; VDP_DATA=OPTSH; VDP_DATA=ARC_GREY;
  VDP_CTRL32=CRAM_W(32); VDP_DATA=ARC_GREY; VDP_DATA=ARC_GREY; VDP_DATA=OPT1INK; VDP_DATA=OPT1INK; VDP_DATA=OPTSH;
}
static void vb_next(void){ int v=VBCOUNT; while(VBCOUNT==v); }   /* (wait_vb cannot be used while the display is off: the VDP then reports vblank all the time) */
static void scr_show(void){ vb_next(); VDP_CTRL=0x8174; }   /* switch the display on at the start of the vertical blank: switched on mid-frame, the top of the first frame stays black */
/* title soldiers (as in the Amiga title): both players walk up from y 198 to 128 (2 px per tick, 4 px per 6 frames), torso k = 1,2,1,0 and legs j = 1..5,0
   changing every 6 frames; then they turn on the spot, 8 frames per pose, 30 poses: P1 S,L,DL,D,DL,L,S,U (S = up-left), P2 mirrored (S = up-right, R, DR), and stand in S.
   The frames come from the game's own player art (torso_cells index = player*24+dir*3+k, 72 = P2 right, legs 12+j = up legs). Slots: P1 torso 420, legs 428, P2 torso 432, legs 440 */
static void tsold_up(int i,int tw,int lw,int *lt,int *ll){
  if(tw!=*lt){ *lt=tw; VDP_CTRL32=VRAM_W((u32)(440+i*12)*32); for(int n=0;n<64;n++) VDP_DATA32=torso_cells[tw*64+n]; }
  if(lw!=*ll){ *ll=lw; VDP_CTRL32=VRAM_W((u32)(448+i*12)*32); for(int n=0;n<32;n++) VDP_DATA32=legs_cells[lw*32+n]; }
}
static void tsold_sat(int y,int f0x,int f0y,int f1x,int f1y){   /* f?y = 0: that muzzle flash is off; the flashes come first in the list so they draw over the soldiers */
  int x0=120, x1=180;
  y+=8;
  VDP_CTRL32=VRAM_W(0xD000);
  VDP_DATA=f0y; VDP_DATA=0x501; VDP_DATA=0x6000|FLASH_CELL; VDP_DATA=f0x+128;
  VDP_DATA=f1y; VDP_DATA=0x502; VDP_DATA=0x6000|(FLASH_CELL+4); VDP_DATA=f1x+128;
  VDP_DATA=y+128; VDP_DATA=0xD03; VDP_DATA=0x4000|440; VDP_DATA=x0+128;
  VDP_DATA=y+144; VDP_DATA=0xC04; VDP_DATA=0x4000|448; VDP_DATA=x0+128;
  VDP_DATA=y+128; VDP_DATA=0xD05; VDP_DATA=0x4000|452; VDP_DATA=x1+128;
  VDP_DATA=y+144; VDP_DATA=0xC00; VDP_DATA=0x4000|460; VDP_DATA=x1+128;
}
/* muzzle of pose q (0..7 = spin step): gun-tip point (the marked dots, top-left of the 2x2 mark, relative to the torso's top-left) and the direction the gun points, measured from the
   art itself; the flash is centred FLK pixels beyond the tip. Tables are [q*2+player]. */
#ifndef FLK
#define FLK 0
#endif
static const signed char fl_tx[16]={5,29,2,29,3,16,10,10,3,16,2,29,5,30,23,22};
static const signed char fl_ty[16]={3,6,11,11,13,14,14,14,13,14,11,11,3,6,0,0};
static const signed char fl_dx[16]={-1,1, -1,1, -1,-1, -1,-1, -1,-1, -1,1, -1,1, 0,0};
static const signed char fl_dy[16]={-1,0, 0,0, 0,-1, 0,0, 0,-1, 0,0, -1,0, -1,-1};
static void tsold_muz(int i,int q,int *ox,int *oy){
  int n=q*2+i;
  *ox=fl_tx[n]+fl_dx[n]*FLK-7; *oy=fl_ty[n]+fl_dy[n]*FLK-7;
}
/* torso frame of pose q (0 S, 1 L/R, 2 DL/DR, 3 D, 4 DL/DR, 5 L/R, 6 S, 7 U) */
static int tsold_pose(int i,int q){
  int d=0;   /* direction number: up 0, up-left 1, left 2, down-left 3, down 4, down-right 5, right 6, up-right 7 */
  if(q==0) d=1; if(q==6) d=1; if(q==1) d=2; if(q==5) d=2; if(q==2) d=3; if(q==4) d=3; if(q==3) d=4; if(q==7) d=0;
  if(i==0) return d*3+1;
  if(d==1) d=7; else { if(d==2) return 72; if(d==3) d=5; }
  return 24+d*3+1;
}
/* title (arcade order): the soldiers walk up and spin, IKARI is revealed from its centre outwards, WARRIORS slides in from the right, then the bullet and
   copyright appear and PUSH START blinks. LEFT/RIGHT on pad 1 change the speed. Returns 0 timeout, 1/2 = START pad */
static int options_screen(void);
static int options_entry(void);
static int trow(int ty){ if(PS->ovs) if(ty>=21) return ty+2; return ty+1; }   /* plane row of title map row ty: FULL drops the copyright and logos one row */
#define TMINK 0xEC6   /* title menu: the light cyan of the band under the logos, with a drop shadow in the SNK blue */
#define TMSHD 0xE40
#define TMBG 0x888    /* the grey of the title picture: no black box behind the letters */
static void tmenu_draw(int sel){   /* the three choices on the title (rows 15, 17, 19) */
  int r0=16;   /* one row lower (both OVERSCAN modes) */
  VDP_CTRL32=CRAM_W(32); VDP_DATA=0x666; VDP_DATA=TMBG; VDP_DATA=TMINK; VDP_DATA=TMINK; VDP_DATA=TMSHD;   /* palette line 1: red text on the black cell, like the WARRIORS banner (TMINK / TMBG: test builds with other ink colours; TMBG = the grey of the picture = no black box) */
  { const char *gl="12PLAYEROTINS>"; for(int i=0;i<14;i++){ int g=sglyph(gl[i]); VDP_CTRL32=VRAM_W((u32)(SCR_FONT_CELL+g)*32); for(int k=0;k<8;k++) VDP_DATA32=p_scr_font_shd[g*8+k]; } }   /* glyphs with a drop shadow (title menu only: every other screen reloads the normal font) */
  stext(16,r0,"1 PLAYER",1); stext(16,r0+2,"2 PLAYER",1); stext(16,r0+4,"OPTIONS",1);
  for(int i=0;i<3;i++){ if(i==sel) sput(14,r0+i*2,'>',1); else sput(14,r0+i*2,' ',0); }
}
/* START on the title: the music stops, the two soldiers and their muzzle flashes go, the picture is completed at once and the menu takes their place */
static void title_menu_enter(void){
  snd_music(-1); snd_stop_ch(1); snd_stop_ch(2);
  VDP_CTRL32=VRAM_W(0xD000); for(int i=0;i<4;i++) VDP_DATA=0;
  for(int ty=0;ty<26;ty++){
    VDP_CTRL32=VRAM_W(PLANE_B+(u32)(trow(ty)*64)*2);
    for(int tx=0;tx<40;tx++) VDP_DATA=p_title_map[ty*40+tx];
  }
  VDP_CTRL32=VRAM_W(HSCR); for(int i=0;i<448;i++) VDP_DATA=0;
  for(int j=0;j<4;j++){ VDP_CTRL32=VRAM_W(0xC000+(u32)((13+(j>>1))*64+2+(j&1))*2); VDP_DATA=BUL_CELL+j; }
}
/* returns: 0 timeout (title 660 frames / 20 s idle in the menu), 1 / 2 = 1 / 2 player game, 3-5 = OPTIONS choices, -1 = back from OPTIONS (menu again), -2 = B (title again) */
static int title_screen(int frames,int menu){
  scr_begin();
  VDP_CTRL32=VRAM_W((u32)TITLE_CELL*32); for(int i=0;i<TITLE_NCELLS*8;i++) VDP_DATA32=p_title_cells[i];
  u16 gry=p_title_map[11*40+1];   /* a plain grey cell */
  if(PS->ovs){   /* FULL: the grey also fills the top row and the row left by the dropped copyright */
    VDP_CTRL32=VRAM_W(PLANE_B); for(int k=0;k<40;k++) VDP_DATA=gry;
    VDP_CTRL32=VRAM_W(PLANE_B+(u32)(22*64)*2); for(int k=0;k<40;k++) VDP_DATA=gry;
  }
  for(int ty=0;ty<26;ty++){
    VDP_CTRL32=VRAM_W(PLANE_B+(u32)(trow(ty)*64)*2);
    for(int tx=0;tx<40;tx++){
      u16 v=p_title_map[ty*40+tx];
      if(ty<=9) v=gry;                  /* IKARI is revealed from the centre */
      if(ty>=13) v=gry;                 /* bullet, copyright and logo appear after the banner has slid in */
      if(ty>=11){ if(ty<=12){ if(tx<8) v=gry; } }
      if(ty==12){ if(tx>=34) v=gry; }
      VDP_DATA=v;
    }
    if(ty>=9){ if(ty<=12){ for(int tx=40;tx<64;tx++) VDP_DATA=gry; } }   /* grey beyond the picture: this is what scrolls in from the right */
  }
  VDP_CTRL32=VRAM_W(HSCR); for(int i=0;i<448;i++) VDP_DATA=0;
  VDP_CTRL32=VRAM_W(HSCR+84*4); for(int l=0;l<27;l++){ VDP_DATA=0; VDP_DATA=248; }   /* the WARRIORS banner starts off the right edge: without this it shows in place for the first frame before the loop moves it = junk before the title */
  VDP_CTRL32=CRAM_W(64); for(int i=0;i<16;i++) VDP_DATA=pal1[i];   /* line 2: the players' colours */
  VDP_CTRL32=CRAM_W(0); for(int i=0;i<16;i++){ int c=p_title_pal[i]; if(i==4) c=p_title_pal[0]; VDP_DATA=c; }   /* line 0: the title colours with grey 4 replaced by black (the bullet tip on plane A) */
  int lt0=-1, ll0=-1, lt1=-1, ll1=-1;
  tsold_up(0,0,12,&lt0,&ll0); tsold_up(1,24,12,&lt1,&ll1);
  tsold_sat(224,0,0,0,0);
  VDP_CTRL32=VRAM_W(2045*32); for(int i=0;i<8;i++) VDP_DATA32=0x44444444u;   /* opaque black cell (colour 4 of line 0 is black here) */
  if(PS->ovs==0){ VDP_CTRL32=VRAM_W(0xC000+(u32)(27*64)*2); for(int i=0;i<40;i++) VDP_DATA=0x8000|2045; }   /* high-priority black row 27: the soldiers rise out from under it */
  VDP_CTRL=0x8B03;   /* line scroll: only the WARRIORS banner lines move */
  VDP_CTRL=0x8730;   /* backdrop = title colour 0 */
  int mode=menu, sel=0, idle=0;
  if(mode){ title_menu_enter(); tmenu_draw(sel); }
  scr_show();
  int ch=0, ret=0, k=0, slid=0, t=0, wy=216, acc=0, fc=0, pt=0, pl=0, spin=0, ik=0, iacc=0, sd=248, s3=0;
  for(int f=0;;f++){
    if(mode==0){ if(f>=frames) break; }   /* no ||: clang -O0 m68k miscompiles it here (the loop never ended) */
    wait_vb();
    if(mode==0){
    { int tw0, tw1, lw0=12, lw1=12, fx0=0, fy0=0, fx1=0, fy1=0;
      if(wy>128){   /* walking up */
        int kk=1; if(pt==1) kk=2; if(pt==3) kk=0;
        int lj=pl+1; if(lj>=6) lj-=6;
        tw0=kk; tw1=24+kk; lw0=12+lj; lw1=lw0;
        if(t>=14){   /* the soldiers walk up into the screen from below (0.5 px/frame): they reach their spot at frame 190 like the arcade */
          fc++; if(fc>=4){ fc=0; pt=(pt+1)&3; pl++; if(pl>=6) pl=0; }
          acc+=1; if(acc>=2){ acc-=2; wy--; }
        }
      } else {
        int sp=((spin>>4)+7)&7;   /* 16 frames per facing: U UL L DL D DL L UL, mirrored for P2; keeps turning for the whole title (arcade) */
        tw0=tsold_pose(0,sp); tw1=tsold_pose(1,sp);
        { int ox, oy;   /* muzzle flashes: 2 frames off, 2 on; both together facing U, DL, D, alternating facing UL and L (arcade) */
          int on=(spin>>1)&1; int qq=(spin>>4)&7; int on2=on;
          if(qq==1) on2=1-on; if(qq==2) on2=1-on; if(qq==6) on2=1-on; if(qq==7) on2=1-on;
          if(on){ tsold_muz(0,sp,&ox,&oy); fx0=120+ox; fy0=wy+8+oy+128; }
          if(on2){ tsold_muz(1,sp,&ox,&oy); fx1=180+ox; fy1=wy+8+oy+128; } }
        spin++;
      }
#ifdef NOFLASH
      fx0=0; fy0=0; fx1=0; fy1=0;
#endif
      *(volatile u16*)0xFF007C=wy; *(volatile u16*)0xFF007E=(spin>>3)&7;
      tsold_up(0,tw0,lw0,&lt0,&ll0); tsold_up(1,tw1,lw1,&lt1,&ll1);
      tsold_sat(wy,fx0,fy0,fx1,fy1); }
    if(t>=190){ if(t<203){   /* IKARI: one more column of cells on each side of the centre per frame, 20 columns in 14 frames (arcade) */
      int r0=ik, r1;
      iacc+=20; while(iacc>=13){ iacc-=13; ik++; }
      r1=ik;
      for(int r=r0+1;r<=r1;r++){ if(r<=20){
        int c0=20-r, c1=19+r;
        for(int ty=0;ty<=9;ty++){
          VDP_CTRL32=VRAM_W(PLANE_B+(u32)((ty+1)*64+c0)*2); VDP_DATA=p_title_map[ty*40+c0];
          VDP_CTRL32=VRAM_W(PLANE_B+(u32)((ty+1)*64+c1)*2); VDP_DATA=p_title_map[ty*40+c1];
        }
      } }
    } }
    if(t==203){   /* bullet, copyright and logos appear right after IKARI (arcade); the bullet tip is on plane A */
      for(int ty=13;ty<26;ty++){
        VDP_CTRL32=VRAM_W(PLANE_B+(u32)(trow(ty)*64)*2);
        for(int tx=0;tx<40;tx++) VDP_DATA=p_title_map[ty*40+tx];
      }
      for(int j=0;j<4;j++){
        VDP_CTRL32=VRAM_W(0xC000+(u32)((13+(j>>1))*64+2+(j&1))*2); VDP_DATA=BUL_CELL+j;
      }
    }
    if(slid==0){
      int d=sd; if(d<0) d=0;   /* 7 px per 3 frames: 248 px in about 106 frames like the arcade (105) */
      VDP_CTRL32=VRAM_W(HSCR+84*4);
      for(int l=0;l<27;l++){ VDP_DATA=0; VDP_DATA=d; }
      if(t>=249){ k++; sd-=2; s3++; if(s3>=3){ s3=0; sd--; } }
      if(d==0){
        slid=1;
      }
    }
    t++;
    }
    { int c0=pad_cur(0), c1=pad_cur(1);
      int p0=pad_press(0,c0), p1=pad_press(1,c1);
      int p=p0|p1;
      if(mode==0){ if(p&128){ mode=1; sel=0; idle=0; title_menu_enter(); tmenu_draw(sel); } }
      else {
        idle++; if(p) idle=0;
        if(idle>=1200){ ret=0; break; }   /* 20 s without a press: on to the high scores and the demo (as Xeno Crisis does) */
        if(p&1){ sel--; if(sel<0) sel=2; tmenu_draw(sel); }
        if(p&2){ sel++; if(sel>2) sel=0; tmenu_draw(sel); }
        if(p&32){ ret=-2; break; }
        if(p&0xD0){
          if(sel==0){ ret=1; break; }
          if(sel==1){ ret=2; break; }
          { int o=options_entry(); if(o>0){ ret=o; break; } ret=-1; break; }
        }
      } }
  }
  VDP_CTRL=0x8B00;
  if(ch) sram_save();
  return ret;
}
/* ---- BEST 10 RANKING ---- */
static void rank_label(int i,int line){
  int row=7+i+i;
  if(i==0){ stext(9,row,"1ST",line); return; }   /* right-aligned under the K of RANK (column 11) */
  if(i==1){ stext(9,row,"2ND",line); return; }
  if(i==2){ stext(9,row,"3RD",line); return; }
  if(i==9){ stext(8,row,"10TH",line); return; }
  sput(9,row,'1'+i,line); stext(10,row,"TH",line);
}
static void rank_row(int i,int line){
  int row=7+i+i;
  rank_label(i,line);
  snum(16,row,PS->t[i].score,line);
  for(int j=0;j<5;j++){ int c=PS->t[i].name[j]; if(c==0) c=' '; sput(26+j,row,c,line); }
}
/* RANKING style AMIGA: the arcade letter shapes in the Amiga table's grey gradient (flat ink per glyph row: light to dark, sampled from the Amiga screen) on black, no black cell behind the letters.
   Called after scr_begin (display off): swaps the font and palette lines 0-2 (0 gradient, 1 flat white = finished entry rows, 2 yellow gradient = tags and the name being entered); colour 5 black = the grey fill cell turns black */
static void rank_style(void){
  if(PS->rk!=0) return;
  VDP_CTRL32=VRAM_W((u32)SCR_FONT_CELL*32); for(int i=0;i<SCR_NFONT*8;i++) VDP_DATA32=p_scr_font_grad[i];
  VDP_CTRL32=CRAM_W(0);
  VDP_DATA=0x000; VDP_DATA=0x000; VDP_DATA=0xEEE; VDP_DATA=0xAAA; VDP_DATA=0x777; VDP_DATA=0x000; VDP_DATA=0x444; for(int i=7;i<16;i++) VDP_DATA=0;
  VDP_DATA=0x000; VDP_DATA=0x000; VDP_DATA=0xEEE; VDP_DATA=0xEEE; VDP_DATA=0xEEE; VDP_DATA=0x000; VDP_DATA=0xEEE; for(int i=7;i<16;i++) VDP_DATA=0;
  VDP_DATA=0x000; VDP_DATA=0x000; VDP_DATA=0x4EE; VDP_DATA=0x4CC; VDP_DATA=0x4AA; VDP_DATA=0x000; VDP_DATA=0x288; for(int i=7;i<16;i++) VDP_DATA=0;
}
static void rank_draw(void){
  rank_style();
  if(PS->ovs){ VDP_CTRL32=VRAM_W(PLANE_B); for(int k=0;k<40;k++) VDP_DATA=2046; VDP_CTRL32=VRAM_W(PLANE_B+(u32)(27*64)*2); for(int k=0;k<40;k++) VDP_DATA=2046; }   /* FULL: no black bars */
  VDP_CTRL32=VRAM_W(PLANE_B+(u32)(26*64)*2); for(int k=0;k<40;k++) VDP_DATA=2046;   /* the grey runs one text row further down (row 26), like the title */
  stext(12,2,"BEST 10 RANKING",0);
  stext(8,5,"RANK",0); stext(17,5,"SCORE",0); stext(27,5,"NAME",0);
  for(int i=0;i<10;i++) rank_row(i,0);
}
static int rank_screen(int frames){
  scr_begin(); rank_draw(); scr_show();
  for(int f=0;f<frames;f++){
    wait_vb();
    int c0=pad_cur(0), c1=pad_cur(1);
    int p0=pad_press(0,c0), p1=pad_press(1,c1);
    if(p0&128) return 1;
    if(p1&128) return 2;
  }
  return 0;
}
/* insert a score: rank 0-9 or -1; the new row gets a blank name; ties go below */
static int hs_insert(long s){
  int k=0;
  while(k<10){ if(s>PS->t[k].score) break; k++; }
  if(k>=10) return -1;
  for(int j=9;j>k;j--){
    PS->t[j].score=PS->t[j-1].score;
    for(int q=0;q<6;q++) PS->t[j].name[q]=PS->t[j-1].name[q];
  }
  PS->t[k].score=s;
  for(int q=0;q<5;q++) PS->t[k].name[q]=' ';
  PS->t[k].name[5]=0;
  return k;
}
static int wheel_char(int w){
  if(w<26) return 'A'+w;
  if(w<31) return '0'+(w-26);
  return ' ';
}
static void entry_draw(int i){
  int r=PS->row[i]; int row=7+r+r;
  rank_label(r,2); snum(16,row,PS->t[r].score,2);
  for(int j=0;j<5;j++){
    int c=PS->t[r].name[j];
    if(j==PS->pos[i]) if(PS->done[i]==0){ c=wheel_char(PS->whl[i]); if(PS->blink&16) c='-'; }   /* blinking cursor */
    sput(26+j,row,c,2);
  }
  if(i==0) stext(2,row,"1UP",2); else stext(35,row,"2UP",2);
}
/* one player's entry input for this frame; returns 1 if there was input */
static int entry_input(int i,int cur,int pr){
  int act=0;
  if(cur&3){
    int dir=1; if(cur&2) dir=-1;
    int step=0;
    if(pr&3){ step=1; PS->hold[i]=0; }
    else { PS->hold[i]++; if(PS->hold[i]>=20){ step=1; PS->hold[i]=14; } }
    if(step){ PS->whl[i]+=dir; if(PS->whl[i]>=NWHEEL) PS->whl[i]=0; if(PS->whl[i]<0) PS->whl[i]=NWHEEL-1; act=1; }
  } else PS->hold[i]=0;
  if(pr&112){   /* A, B or C: accept the symbol at the cursor */
    act=1;
    int r=PS->row[i];
    PS->t[r].name[PS->pos[i]]=(char)wheel_char(PS->whl[i]);
    PS->pos[i]++; PS->whl[i]=0;
    if(PS->pos[i]>=5){ PS->pos[i]=4; PS->done[i]=1; }
  }
  if(pr&4){   /* LEFT: backspace (the cursor goes back one place and that letter is cleared) */
    act=1;
    if(PS->pos[i]>0){ int r=PS->row[i]; PS->pos[i]--; PS->t[r].name[PS->pos[i]]=' '; PS->whl[i]=0; }
  }
  if(pr&128){ PS->done[i]=1; act=1; }
  return act;
}
static void hiscore_after(struct game *g){
  PS->ent[0]=0; PS->ent[1]=0; PS->done[0]=1; PS->done[1]=1;
  long b0=g->p[0].best; if(g->p[0].score>b0) b0=g->p[0].score;   /* the best score of the whole run (all continues) */
  long b1=g->p[1].best; if(g->p[1].score>b1) b1=g->p[1].score;
  int r=hs_insert(b0);
  if(r>=0){ PS->ent[0]=1; PS->row[0]=r; }
  if(g->twop){
    int r2=hs_insert(b1);
    if(r2>=0){ PS->ent[1]=1; PS->row[1]=r2;
      if(PS->ent[0]){ if(r2<=PS->row[0]){ PS->row[0]++; if(PS->row[0]>9) PS->ent[0]=0; } } }
  }
  int any=0;
  for(int i=0;i<2;i++){ if(PS->ent[i]){ any=1; PS->done[i]=0; PS->pos[i]=0; PS->whl[i]=0; PS->hold[i]=0; } }
  scr_begin(); rank_draw(); scr_show();
  if(any==0){ rank_screen(540); return; }
  snd_music(1);   /* name entry: Amiga tune 1 (FM fallback) or the arcade $79 recording on MD+ (snd_music maps it) */
  int tf=0; int lim=2877;   /* the entry lasts as long as its song: Amiga tune 1 = 221 + 2 x 1328 frames (intro + 2 loops), the arcade $79 recording 1894 frames; no idle timeout */
  if(mdp_trk) lim=1894;
  PS->idle=0; PS->blink=0;
  PS->prev[0]=pad_cur(0); PS->prev[1]=pad_cur(1);
  for(;;){
    wait_vb();
    PS->blink++;
    int c0=pad_cur(0), c1=pad_cur(1);
    int p0=pad_press(0,c0), p1=pad_press(1,c1);
    int act=0;
    if(PS->ent[0]) if(PS->done[0]==0) act|=entry_input(0,c0,p0);
    if(PS->ent[1]) if(PS->done[1]==0) act|=entry_input(1,c1,p1);
    if(act) PS->idle=0; else PS->idle++;
    tf++; if(tf>=lim){ PS->done[0]=1; PS->done[1]=1; }   /* the song is over: keep what is typed */
    for(int i=0;i<2;i++) if(PS->ent[i]) entry_draw(i);
    if(PS->done[0]) if(PS->done[1]) break;
  }
  for(int i=0;i<2;i++) if(PS->ent[i]){   /* nothing typed: IKARI (the arcade default name) */
    int r=PS->row[i]; int any2=0;
    for(int j=0;j<5;j++){ int c=PS->t[r].name[j]; if(c>' ') any2=1; }
    if(any2==0){ PS->t[r].name[0]='I'; PS->t[r].name[1]='K'; PS->t[r].name[2]='A'; PS->t[r].name[3]='R'; PS->t[r].name[4]='I'; }
  }
  sram_save();
  /* show the final table (entry rows stay white, tags removed) while the song plays out: the arcade recording to its end, the Amiga tune to the end of the loop it is in (intro 221 frames, loops of 1328); START on either pad leaves at once (back to the attract flow: title, ranking, demo) */
  scr_begin(); rank_draw();
  for(int i=0;i<2;i++) if(PS->ent[i]) rank_row(PS->row[i],1);
  scr_show();
  int tgt=lim;
  if(mdp_trk==0){ tgt=221+1328; if(tf>tgt) tgt=lim; }
  if(tgt-tf<120) tgt=tf+120;   /* at least 2 s of the finished table */
  for(;tf<tgt;tf++){ wait_vb(); int c0=pad_cur(0); int c1=pad_cur(1); int p0=pad_press(0,c0); int p1=pad_press(1,c1); if((p0|p1)&128) break; }
  snd_music(-1); snd_stop_ch(1);
}
/* ---- menu after START: 1 PLAYER / 2 PLAYER / OPTIONS (options is a placeholder for now). Returns 1 or 2 (players), 0 = back/timeout ---- */
static void menu_draw(int sel){
  stext(15,11,"1 PLAYER",1); stext(15,13,"2 PLAYER",1); stext(15,15,"OPTIONS",1);
  for(int i=0;i<3;i++){ if(i==sel) sput(13,11+i*2,'>',1); else sput(13,11+i*2,' ',0); }
}
/* ---- recorded demo: the player plays the demo stretch in "record" mode, every change of the pad state goes to the SRAM; the attract demo replays it
   (from the ROM table demorec.c = the SRAM image converted by gen_demorec.py; from the SRAM itself for "PLAY RECORDING").
   Stream: byte 0 = players (1 or 2), bytes 1-2 = number of events (hi, lo), then 5 bytes per event: passes since the previous event (0-255), pad 1 low, pad 1 high, pad 2 low, pad 2 high;
   pad value = up | down<<1 | left<<2 | right<<3 | fire<<4 | fire up<<5 | bomb<<6 | six-button<<7 | aim<<8 (the player fields read_one produces).
   SRAM: 'DEM1' at byte 128, the stream from byte 132 (written last, so a recording that was cut off is not valid). The game runs exactly as in the attract demo (fixed random state, enemy fire off,
   the last life is never taken), so replaying the pad values pass by pass plays the same game. */
#include "demorec.h"
#define REC_MAGIC 128
#define REC_STREAM 132
#define REC_MAXEV 1610
static int rec_rb(struct game *g,int s){ if(g->rsrc) return sram_rb(REC_STREAM+s); return g->rptr[s]; }
static const u8 *rom_slot(int k){ if(k==0) return p_demo_rec0; if(k==1) return p_demo_rec1; return p_demo_rec2; }
static int rec_valid(void){ *(volatile u8*)0xA130F1=1; int ok=1; if(sram_rb(REC_MAGIC)!='D') ok=0; if(sram_rb(REC_MAGIC+1)!='E') ok=0; if(sram_rb(REC_MAGIC+2)!='M') ok=0; if(sram_rb(REC_MAGIC+3)!='1') ok=0; return ok; }
static int pack_pl(struct player *p){
  return p->up | (p->dn<<1) | (p->lf<<2) | (p->rt<<3) | (p->ffire<<4) | (p->ufire<<5) | (p->bkey<<6) | (p->six<<7) | (p->am<<8);
}
static void unpack_pl(struct player *p,int v){
  p->up=v&1; p->dn=(v>>1)&1; p->lf=(v>>2)&1; p->rt=(v>>3)&1; p->ffire=(v>>4)&1; p->ufire=(v>>5)&1; p->bkey=(v>>6)&1; p->six=(v>>7)&1;
  int am=(v>>8)&15; p->am=am;
  if(am&(am^p->amp)&am) p->anew=1;
  if(am) p->alast=am;
  p->amp=am;
  p->fire=0; if(p->ffire) p->fire=1; if(p->ufire) p->fire=1;
  p->hudb=0;
}
static void rec_begin(struct game *g,int np){
  *(volatile u8*)0xA130F1=1;
  sram_wb(REC_MAGIC,0);                         /* invalid until the end */
  sram_wb(REC_STREAM,np|0xF0); sram_wb(REC_STREAM+1,0);   /* the high nibble (0xF0) is kept for the file format; it is not read */ sram_wb(REC_STREAM+2,0);
  g->rec=1; g->rsrc=1; g->rt=0; g->rnev=0; g->rlast=0; g->rp0=0; g->rp1=0;
}
/* every recording pass, after the pads are read: an event when the pad state changes (or every 255 passes, so the pass counts fit a byte) */
static void rec_frame(struct game *g){
  int a=pack_pl(&g->p[0]); int b=0; if(g->twop) b=pack_pl(&g->p[1]);
  int t=g->rt; int ch=0;
  if(a!=g->rp0) ch=1;
  if(b!=g->rp1) ch=1;
  if(t-g->rlast>=255) ch=1;
  if(t==0) ch=1;
  if(ch) if(g->rnev<REC_MAXEV){
    int o=REC_STREAM+3+5*g->rnev;
    sram_wb(o,t-g->rlast); sram_wb(o+1,a&255); sram_wb(o+2,a>>8); sram_wb(o+3,b&255); sram_wb(o+4,b>>8);
    g->rnev++; g->rlast=t; g->rp0=a; g->rp1=b;
  }
  g->rt=t+1;
}
static void rec_finish(struct game *g){
  sram_wb(REC_STREAM+1,g->rnev>>8); sram_wb(REC_STREAM+2,g->rnev&255);
  sram_wb(REC_MAGIC,'D'); sram_wb(REC_MAGIC+1,'E'); sram_wb(REC_MAGIC+2,'M'); sram_wb(REC_MAGIC+3,'1');
  *(volatile u8*)0xA130F1=0;
  g->rec=0;
}
/* replay pass: apply the events that are due, set both players' pad fields */
static void demo_replay(struct game *g){
  int t=g->rt;
  while(g->rnev<g->rn){
    int o=3+5*g->rnev; int dt=rec_rb(g,o);
    if(t-g->rlast<dt) break;
    g->rp0=rec_rb(g,o+1)|(rec_rb(g,o+2)<<8); g->rp1=rec_rb(g,o+3)|(rec_rb(g,o+4)<<8);
    g->rlast=t; g->rnev++;
  }
  unpack_pl(&g->p[0],g->rp0); unpack_pl(&g->p[1],g->rp1);
  g->rt=t+1;
}
/* OPTIONS: record a demo (the player plays the demo stretch), play it back, erase it. Returns 0 (back) or the start_game code 3/4/5 */
static void opt_speed(void){
  int v=PS->spd;
  if(v==0) stext(9,10,"SPEED: AMIGA NTSC  ",1);
  if(v==1) stext(9,10,"SPEED: AMIGA PAL   ",1);
  if(v==2) stext(9,10,"SPEED: ARCADE      ",1);
  if(v==3) stext(9,10,"SPEED: ARCADE RATIO",1);
}
static void opt_draw(int sel,int have){
  opt_speed();
  stext(9,12,"RECORD DEMO  1 PLAYER",1); stext(9,14,"RECORD DEMO  2 PLAYERS",1);
  if(have) stext(9,16,"PLAY RECORDING",1); else stext(9,16,"(NO RECORDING)",1);
  stext(9,18,"ERASE RECORDING",1); stext(9,20,"BACK",1);
  for(int i=0;i<6;i++){ if(i==sel) sput(7,10+i*2,'>',1); else sput(7,10+i*2,' ',0); }
}
static void opt_spd_step(int d){ int v=PS->spd+d; if(v<0) v=3; if(v>3) v=0; PS->spd=v; sram_save(); opt_speed(); }
static int options_screen(void){
  int sel=0; int idle=0;
  for(;;){
    int have=rec_valid();
    scr_begin(); opt_style();
    stext(16,8,"OPTIONS",0);
    opt_draw(sel,have);
    scr_show();
    PS->prev[0]=0xff; PS->prev[1]=0xff;
    for(;;){
      wait_vb();
      int c0=pad_cur(0), c1=pad_cur(1);
      int p=pad_press(0,c0)|pad_press(1,c1);
      idle++; if(p) idle=0;
      if(idle>=1800) return 0;
      if(p&32) return 0;
      if(p&1){ sel--; if(sel<0) sel=5; opt_draw(sel,have); }
      if(p&2){ sel++; if(sel>5) sel=0; opt_draw(sel,have); }
      if(sel==0){ if(p&4) opt_spd_step(-1); if(p&8) opt_spd_step(1); }   /* LEFT / RIGHT change the speed (was on the title screen) */
      if(p&0xD0){
        if(sel==0) opt_spd_step(1);
        if(sel==1) return 3;
        if(sel==2) return 4;
        if(sel==3) if(have) return 5;
        if(sel==4) if(have){ *(volatile u8*)0xA130F1=1; sram_wb(REC_MAGIC,0); *(volatile u8*)0xA130F1=0; break; }
        if(sel==5) return 0;
      }
    }
  }
}

/* ---- OPTIONS (normal build): P1 / P2 CONTROLS, MUSIC (only with MD+ tracks), MUSIC TEST, SOUND TEST ---- */
static int str_len(const char *t){ int n=0; while(t[n]) n++; return n; }
static void rtext(int rcol,int row,const char *t,int line){ stext(rcol+1-str_len(t),row,t,line); }   /* right-justified: the last character is in column rcol */
static void spad(int col,int row,const char *t,int w,int line){   /* text then blanks up to w cells: the cells are never blanked first, so nothing flickers */
  int n=0; while(*t){ sput(col+n,row,*t,line); t++; n++; }
  while(n<w){ sput(col+n,row,' ',0); n++; }
}
static void rpad(int rcol,int row,const char *t,int w,int line){   /* right-justified in w cells ending at rcol */
  int b=w-str_len(t); int n=0;
  while(n<b){ sput(rcol+1-w+n,row,' ',0); n++; }
  stext(rcol+1-str_len(t),row,t,line);
}
static int btn_ch(int v){ if(v<3) return 'A'+v; return 'X'+v-3; }   /* (MODE is shown as text) */
static void btn_val(int row,int v){ if(v==6) rpad(33,row,"MODE",6,1); else { sblank(28,row,5); sput(33,row,btn_ch(v),1); } }
/* buttons A B C X Y Z -> bits 0..5 of one pad (X Y Z only exist on a 6-button pad), same read sequence as read_one */
static int pad6(volatile u8 *d){
  *d=0x40; (void)*d; u8 a=*d; *d=0x00; (void)*d; u8 b=*d; *d=0x40; (void)*d; *d=0x00; (void)*d; *d=0x40; (void)*d; *d=0x00; (void)*d; u8 c=*d; *d=0x40; (void)*d; u8 e=*d; *d=0x00; (void)*d; *d=0x40; (void)*d;
  int r=0;
  if((b&16)==0) r|=1; if((a&16)==0) r|=2; if((a&32)==0) r|=4;
  if((c&15)==0){ if((e&4)==0) r|=8; if((e&2)==0) r|=16; if((e&1)==0) r|=32; }
  return r;
}
/* one full 6-button read per pad and frame (a second partial read in the same frame would upset the pad's phase counter): pad_raw bits + X 256, Y 512, Z 1024 */
static int pad_cur6(int i){
  volatile u8 *d=(volatile u8*)0xA10003; if(i) d=(volatile u8*)0xA10005;
  *d=0x40; (void)*d; u8 a=*d; *d=0x00; (void)*d; u8 b=*d; *d=0x40; (void)*d; *d=0x00; (void)*d; *d=0x40; (void)*d; *d=0x00; (void)*d; u8 c=*d; *d=0x40; (void)*d; u8 e=*d; *d=0x00; (void)*d; *d=0x40; (void)*d;
  int r=0;
  if((a&1)==0) r|=1; if((a&2)==0) r|=2; if((a&4)==0) r|=4; if((a&8)==0) r|=8;
  if((b&16)==0) r|=16; if((a&16)==0) r|=32; if((a&32)==0) r|=64; if((b&32)==0) r|=128;
  if((c&15)==0){ if((e&4)==0) r|=256; if((e&2)==0) r|=512; if((e&1)==0) r|=1024; if((e&8)==0) r|=2048; }
  return r;
}
static int btn_mask(int c){ return ((c>>4)&7)|(((c>>8)&15)<<3); }   /* A B C X Y Z MODE -> bits 0..6 */
static void put2(int col,int row,int v,int line){ int t=0; while(v>=10){ v-=10; t++; } sput(col,row,'0'+t,line); sput(col+1,row,'0'+v,line); }
static int first_bit(int m){ if(m&1) return 0; if(m&2) return 1; if(m&4) return 2; if(m&8) return 3; if(m&16) return 4; if(m&32) return 5; return 6; }   /* no variable shift: it is miscompiled here */
static void asg(short *a,int n,int role,int v){   /* the button v goes to the role; the role that had it gets the role's old button */
  for(int k=0;k<n;k++) if(a[k]==v){ a[k]=a[role]; break; }
  a[role]=v;
}
static int ctl_row(int id){ if(id==0) return 7; if(id<4) return 9+id; if(id<8) return 11+id; return 20; }   /* 0 AUTO FIRE, 1-3 3 button, 4 ENABLED, 5 AIM FIRES, 6 FIRE, 7 GRENADE, 8 BACK */
static void ctl_hint(int sel);
static void ctl_vals(int pl,int sel,int a,int b){   /* the rows a..b (the whole screen in one vblank flickered) */
  struct pctl *c=CTL(pl);
  for(int id=a;id<=b;id++){
    int row=ctl_row(id);
    int ac=3;   /* the arrow keeps its column on every row */
    if(id==sel) sput(ac,row,'>',1); else sput(ac,row,' ',0);
    if(id==8) continue;
    if(id==0){ int r=c->aut>>1; if(r==0) rpad(33,row,"OFF",12,1); if(r==1) rpad(33,row,"4/SECOND",12,1); if(r==2) rpad(33,row,"5/SECOND",12,1); }
    if(id>0) if(id<4) btn_val(row,c->c3[id-1]);
    if(id==4){ if(c->six) rpad(33,row,"YES",6,1); else rpad(33,row,"NO",6,1); }
    if(id==5){ if(c->aut&1) rpad(33,row,"YES",6,1); else rpad(33,row,"NO",6,1); }
    if(id==6) btn_val(row,c->c6[0]);
    if(id==7) btn_val(row,c->c6[1]);
  }
}
static void ctl_hint(int sel){
  if(sel==0){ spad(4,22,"LEFT OR RIGHT TO CHANGE",36,0); spad(4,23,"HOLD FIRE TO KEEP SHOOTING",36,0); }
  if(sel>0) if(sel<4){ spad(4,22,"PRESS A B OR C",36,0); spad(4,23,"",36,0); }
  if(sel==4){ spad(4,22,"LEFT OR RIGHT TO CHANGE",36,0); spad(4,23,"AUTO-DETECT 6 BUTTON GAMEPAD",36,0); }
  if(sel==5){ spad(4,22,"LEFT OR RIGHT TO CHANGE",36,0); spad(4,23,"AIM BUTTONS ALSO FIRE",36,0); }
  if(sel>=6) if(sel<8){ spad(4,22,"PRESS C Z OR MODE",36,0); spad(4,23,"",36,0); }
  if(sel==8){ spad(4,22,"",36,0); spad(4,23,"",36,0); }
}
static void body_clear(void){   /* text plane rows 4-25 empty, in two vblanks (the grey plane B stays) */
  vb_next();
  VDP_CTRL32=VRAM_W(0xC000+(u32)(4*64)*2); for(int i=0;i<64*11;i++) VDP_DATA=0;
  vb_next();
  VDP_CTRL32=VRAM_W(0xC000+(u32)(15*64)*2); for(int i=0;i<64*11;i++) VDP_DATA=0;
}
static void ctl_screen(int pl){
  struct pctl *c=CTL(pl);
  int sel=0;
  body_clear();   /* the grey screen stays: no display-off flash between OPTIONS and CONTROLS */
  sput(14,4,'P',0); sput(15,4,'1'+pl,0); stext(17,4,"CONTROLS",0);
  stext(6,7,"AUTO FIRE",1);
  stext(6,9,"3 BUTTON GAMEPAD",0);
  stext(8,10,"FIRE UP",1); stext(8,11,"FIRE FORWARD",1); stext(8,12,"GRENADE",1);
  stext(6,14,"6 BUTTON GAMEPAD",0);
  stext(8,15,"ENABLED",1); stext(8,16,"AIM FIRES",1); stext(8,17,"FIRE",1); stext(8,18,"GRENADE",1);
  stext(6,20,"BACK",1);
  ctl_vals(pl,sel,0,8); ctl_hint(sel);
  PS->prev[0]=0xff; PS->prev[1]=0xff;
  int pb=btn_mask(pad_cur6(0))|btn_mask(pad_cur6(1));
  for(;;){
    wait_vb();
    int c0=pad_cur6(0), c1=pad_cur6(1);
    int p=pad_press(0,c0&255)|pad_press(1,c1&255);
    int b6=btn_mask(c0)|btn_mask(c1); int nb=b6&~pb; pb=b6;
    int ch=0; int osel=sel;
    if(p&1){ sel--; if(sel<0) sel=8; ch=1; }
    if(p&2){ sel++; if(sel>8) sel=0; ch=1; }
    if(sel>0) if(sel<4) if(nb&7){ int v=first_bit(nb); asg(c->c3,3,sel-1,v); ch=2; }
    if(sel>=6) if(sel<=7) if(nb&100){ int v=first_bit(nb&100); asg(c->c6,3,sel-6,v); ch=2; }   /* C (4), Z (32), MODE (64) only */
    if(sel==0){ int r=c->aut>>1; int a1=c->aut&1; if(p&4){ r--; if(r<0) r=2; ch=2; } if(p&(8|16|64|128)){ r++; if(r>2) r=0; ch=2; } c->aut=a1+r+r; }
    if(sel==4) if(p&(4|8|16|64|128)){ c->six=1-c->six; ch=2; }
    if(sel==5) if(p&(4|8|16|64|128)){ c->aut=c->aut^1; ch=2; }
    if(sel==8) if(p&(16|32|64|128)) return;
    if(ch==2) sram_save();
    if(ch==1){ ctl_vals(pl,sel,osel,osel); ctl_vals(pl,sel,sel,sel); ctl_hint(sel); }
    if(ch==2) ctl_vals(pl,sel,sel,sel);
  }
}
static int mdp_present(void){   /* MD+ interface with the CD tracks (first play verified) */
  return mdp_probe();
}
static int mtest_max(int showm){ if(showm) if(PS->music==1) return 5; return 3; }
static void mtest_play(int showm){
  snd_music(-1); snd_stop_ch(1); snd_stop_ch(2);
  int n=PS->tmus;
  if(showm) if(PS->music==1){ mdp_play(n); return; }   /* arcade: 1 main, 2 game over, 3 title, 4 name entry, 5 gate */
  if(n==1) snd_music(0);   /* Amiga: 1 main, 2 name entry, 3 game over, 4 title */
  if(n==2) snd_music(1);
  if(n==3) snd_music(2);
}
static int opt2_id(int i,int showm){ if(i<2) return i; if(showm) return i; return i+1; }   /* ids: 0 P1, 1 P2, 2 MUSIC, 3 MUSIC TEST, 4 SOUND TEST, 5 SCORE RESET, 6 FONT COLOR, 7 OVERSCAN, 8 BACK (MUSIC only with MD+) */
static void opt2_ptr(int i,int sel){ int row=6+i+i; if(i==sel) sput(3,row,'>',1); else sput(3,row,' ',0); }
static void opt2_val(int i,int showm){   /* only the value cells */
  int row=6+i+i; int id=opt2_id(i,showm);
  if(id==2){ if(PS->music==1) rpad(33,row,"ARCADE",6,1); else rpad(33,row,"AMIGA",6,1); }
  if(id==3) put2(32,row,PS->tmus,1);
  if(id==4) put2(32,row,PS->tsfx,1);
  if(id==5){ if(PS->rdone) rpad(33,row,"RESET",6,1); else rpad(33,row,"",6,1); }
  if(id==6){ if(PS->rk) rpad(33,row,"ARCADE",6,1); else rpad(33,row,"AMIGA",6,1); }
  if(id==7){ if(PS->ovs) rpad(33,row,"FULL",6,1); else rpad(33,row,"CROP",6,1); }
}
static void opt2_row(int i,int sel,int showm){   /* a whole row, for building the screen */
  int row=6+i+i; int id=opt2_id(i,showm);
  opt2_ptr(i,sel);
  if(id==0) stext(6,row,"P1 CONTROLS",1);
  if(id==1) stext(6,row,"P2 CONTROLS",1);
  if(id==2) stext(6,row,"MUSIC",1);
  if(id==3) stext(6,row,"MUSIC TEST",1);
  if(id==4) stext(6,row,"SOUND TEST",1);
  if(id==5) stext(6,row,"SCORE RESET",1);
  if(id==6) stext(6,row,"FONT COLOR",1);
  if(id==7) stext(6,row,"OVERSCAN",1);
  if(id==8) stext(6,row,"BACK",1);
  opt2_val(i,showm);
}
static int sfx_idx(int n){   /* SOUND TEST number -> effect index: 1-11 the Amiga effects, 12 / 13 the tank engine (driving / steering), then the two arcade ones (intro 12, boarding 13) */
  if(n<=3) return n-1;
  if(n<=11) return n;
  if(n==12) return 3;
  if(n==13) return 16;
  return n-2;
}
static void sfx_name(int n,int row){   /* names of SOUND TEST 1-15 */
  if(n==1) spad(4,row,"GUN SHOT",36,1);
  if(n==2) spad(4,row,"CANNON",36,1);
  if(n==3) spad(4,row,"ITEM PICKUP",36,1);
  if(n==4) spad(4,row,"GRENADE THROW",36,1);
  if(n==5) spad(4,row,"SMALL EXPLOSION A",36,1);
  if(n==6) spad(4,row,"SMALL EXPLOSION B",36,1);
  if(n==7) spad(4,row,"WALL GUN",36,1);
  if(n==8) spad(4,row,"BURNING TANK ALARM",36,1);
  if(n==9) spad(4,row,"MINE BEEP",36,1);
  if(n==10) spad(4,row,"PLAYER DEATH",36,1);
  if(n==11) spad(4,row,"LONG EXPLOSION",36,1);
  if(n==12) spad(4,row,"TANK ENGINE - UP/DOWN",36,1);
  if(n==13) spad(4,row,"TANK ENGINE - LEFT/RIGHT",36,1);
  if(n==14) spad(4,row,"PLANE DIVE",36,1);
  if(n==15) spad(4,row,"TANK BOARDING",36,1);
}
static void mus_name(int n,int showm,int row){
  int arc=0; if(showm) if(PS->music==1) arc=1;
  if(n==1) spad(4,row,"MAIN THEME",36,1);
  if(arc==0){
    if(n==2) spad(4,row,"NAME ENTRY",36,1);
    if(n==3) spad(4,row,"GAME OVER",36,1);
  }
  if(arc){
    if(n==2) spad(4,row,"GAME OVER",36,1);
    if(n==3) spad(4,row,"TITLE THEME",36,1);
    if(n==4) spad(4,row,"NAME ENTRY",36,1);
    if(n==5) spad(4,row,"GATE BATTLE",36,1);
  }
}
static void opt2_name(int sel,int showm){   /* the name of the chosen song / sound, under the hint */
  int id=opt2_id(sel,showm);
  if(id==3) mus_name(PS->tmus,showm,25);
  if(id==4) sfx_name(PS->tsfx,25);
  if(id<3) spad(4,25,"",36,0);
  if(id>4) if(id!=6) spad(4,25,"",36,0);
  if(id==6) spad(4,25,"FONT AND BACKGROUND",36,0);   /* what it changes, under the hint (like the song name under MUSIC TEST's hint) */
}
static void opt2_hint(int sel,int showm){
  int id=opt2_id(sel,showm);
  spad(4,23,"",36,0);
  if(id==2) spad(4,24,"LEFT OR RIGHT TO CHANGE",36,0);
  if(id==6) spad(4,24,"LEFT OR RIGHT TO CHANGE",36,0);
  if(id==7) spad(4,24,"LEFT OR RIGHT TO CHANGE",36,0);
  if(id==3) spad(4,24,"LEFT OR RIGHT TO CHOOSE - A TO PLAY",36,0);
  if(id==4) spad(4,24,"LEFT OR RIGHT TO CHOOSE - A TO PLAY",36,0);
  if(id==5) spad(4,24,"HOLD A B X Y AND START TO RESET",36,0);   /* SCORE RESET */
  if(id<2) spad(4,24,"",36,0);
  if(id==8) spad(4,24,"",36,0);
  opt2_name(sel,showm);
}
/* all rows (the screen is blank or being built) */
static void opt2_draw(int sel,int showm,int n){ for(int i=0;i<n;i++) opt2_row(i,sel,showm); opt2_hint(sel,showm); }
static int options_new(void){
  int showm=mdp_present();
  if(showm==0) PS->music=0;
  int n=8; if(showm) n=9;
  if(PS->tmus>mtest_max(showm)) PS->tmus=1;
  int sel=0; PS->rdone=0; PS->rhold=0;
  scr_begin(); opt_style();
  stext(16,4,"OPTIONS",0);
  opt2_draw(sel,showm,n);
  scr_show();
  PS->prev[0]=0xff; PS->prev[1]=0xff;
  for(;;){
    wait_vb();
    int c0=pad_cur6(0), c1=pad_cur6(1);
    int p=pad_press(0,c0&255)|pad_press(1,c1&255);
    int ch=0; int id=opt2_id(sel,showm); int osel=sel;   /* ch 1 all rows, 2 this row, 3 the old and new row + hint (redrawing the whole menu in the vblank flickered) */
    if(p&1){ sel--; if(sel<0) sel=n-1; ch=3; }
    if(p&2){ sel++; if(sel>=n) sel=0; ch=3; }
    if(p&32) if(id!=5){ snd_music(-1); snd_stop_ch(1); snd_stop_ch(2); return 0; }   /* B = back (not on RESET SCORES: B is part of its combination) */
    if(id==2) if(p&(4|8|16|64|128)){ PS->music=1-PS->music; if(PS->tmus>mtest_max(showm)) PS->tmus=1; sram_save(); snd_music(-1); ch=1; }
    if(id==7) if(p&(4|8|16|64|128)){ PS->ovs=1-PS->ovs; sram_save(); ovs_apply(); ch=2; }
    if(id==6) if(p&(4|8|16|64|128)){ PS->rk=1-PS->rk; sram_save(); ch=2; }   /* FONT COLOR: AMIGA / ARCADE (the high score screen and the in-game font) */
    if(p&(1|2|4|8)){ snd_music(-1); snd_stop_ch(1); snd_stop_ch(2); }   /* any move stops the test sound */
    if(id==3){
      if(p&8){ PS->tmus++; if(PS->tmus>mtest_max(showm)) PS->tmus=1; ch=2; }
      if(p&4){ PS->tmus--; if(PS->tmus<1) PS->tmus=mtest_max(showm); ch=2; }
      if(p&16){ if(PS->tplay){ snd_music(-1); snd_stop_ch(1); snd_stop_ch(2); PS->tplay=0; } else { mtest_play(showm); PS->tplay=1; } }
    }
    if(id==3) if(PS->tplay) if(showm) if(PS->music==1) if(PS->tmus==2){ PS->tplay++; if(PS->tplay>=250){ snd_music(-1); PS->tplay=0; } }   /* arcade GAME OVER: stop after the jingle (the recording runs on into the name entry song), whatever the length of the CD track */
    if(id==4) if(PS->tplay){ if(PS->tsfx==12) PS->tplay++; if(PS->tsfx==13) PS->tplay++; if(PS->tplay>120){ snd_stop_ch(1); snd_stop_ch(2); PS->tplay=0; } }
    if(id==4) if(PS->tplay){ if(PS->tsfx==12){ if((VBCOUNT&1)==0) snd_sfx(3); } if(PS->tsfx==13){ if((VBCOUNT&3)==0) snd_sfx(16); } }   /* the engine sounds are only a few frames long: repeated as in the game */
    if(id==4){
      if(p&8){ PS->tsfx++; if(PS->tsfx>15) PS->tsfx=1; ch=2; }
      if(p&4){ PS->tsfx--; if(PS->tsfx<1) PS->tsfx=15; ch=2; }
      if(p&16){ if(PS->tplay){ snd_stop_ch(1); snd_stop_ch(2); PS->tplay=0; } else { snd_stop_ch(1); snd_stop_ch(2); snd_sfx(sfx_idx(PS->tsfx)); PS->tplay=1; } }
    }
    if(p&(1|2|4|8)) PS->tplay=0;
    if(p&(16|64|128)){
      if(id==0){ snd_music(-1); snd_stop_ch(1); snd_stop_ch(2); ctl_screen(0); body_clear(); stext(16,4,"OPTIONS",0); opt2_draw(sel,showm,n); PS->prev[0]=0xff; PS->prev[1]=0xff; }
      if(id==1){ snd_music(-1); snd_stop_ch(1); snd_stop_ch(2); ctl_screen(1); body_clear(); stext(16,4,"OPTIONS",0); opt2_draw(sel,showm,n); PS->prev[0]=0xff; PS->prev[1]=0xff; }
      if(id==8){ snd_music(-1); snd_stop_ch(1); snd_stop_ch(2); return 0; }
    }
    if(id==5){   /* SCORE RESET: A + B + X + Y + START held together for one second (needs a 6-button pad) */
      int hb=btn_mask(c0)|btn_mask(c1); int hs=(c0|c1)&128;
      if((hb&27)==27) if(hs) PS->rhold++; else PS->rhold=0; else PS->rhold=0;
      if(PS->rhold>=60){ PS->rhold=0; hs_defaults(); PS->rdone=1; sram_save(); ch=2; }
    } else PS->rhold=0;
    if(ch){
      if(sel!=osel) PS->rdone=0; else if(id!=5) PS->rdone=0;
      if(ch==1) opt2_draw(sel,showm,n);
      if(ch==2){ opt2_val(sel,showm); opt2_name(sel,showm); }
      if(ch==3){ opt2_ptr(osel,sel); opt2_ptr(sel,sel); opt2_val(osel,showm); opt2_val(sel,showm); opt2_hint(sel,showm); }
    }
  }
}
static int options_entry(void){
#ifdef UNLIM
  return options_screen();   /* debug build: speed switch, demo recording */
#else
  return options_new();
#endif
}
static int menu_screen(void){
  int sel=0;
  scr_begin();
  stext(13,5,"IKARI WARRIORS",0);
  menu_draw(sel);
  scr_show();
  int idle=0;
  for(;;){
    wait_vb();
    int c0=pad_cur(0), c1=pad_cur(1);
    int p=pad_press(0,c0)|pad_press(1,c1);
    idle++;
    if(p) idle=0;
    if(idle>=1800) return 0;
    if(p&1){ sel--; if(sel<0) sel=2; menu_draw(sel); }
    if(p&2){ sel++; if(sel>2) sel=0; menu_draw(sel); }
    if(p&32) return 0;   /* B: back to the title */
    if(p&0xD0){          /* A, C, START: choose */
      if(sel==0) return 1;
      if(sel==1) return 2;
      { int o=options_screen(); if(o>0) return o; }
      scr_begin();
      stext(13,5,"IKARI WARRIORS",0);
      menu_draw(sel);
      scr_show();
      idle=0;
    }
  }
}
/* ---- game start / attract flow ---- */
#define ATT_TITLE 660
#define ATT_RANK 540
#define ATT_SONG 4320
#define ATT_DEMO 1860   /* demo length in vblanks (31 s): the arcade's demos run 30.2 to 33.5 s; recorded demos are cut off here, and a recording stops here too */
/* np: 0 attract demo (the recorded play from the ROM if there is one, else the AI), 1/2 game, 3/4 record a 1/2-player demo, 5 play back the SRAM recording */
static void start_game(struct game *g,int np){
  VDP_CTRL=0x8134;
  u16 sgc=START_GREY; if(np>=1) if(np<=2) sgc=0;   /* the screen before: the high score table (attract demo) or the Options (record / play back) keep their colour; the cutscene before a game fades to black, so the wipe is black */
  VDP_CTRL32=CRAM_W(2*32+15*2); VDP_DATA=sgc; VDP_CTRL=0x872F;   /* display off: the backdrop is the start grey from now on (no black in between: the screen before faded or stays this colour) */
  load_game_vram(1,sgc);
  init_game(g);
  g->p[0].cred=CRED_START; g->p[1].cred=CRED_START;   /* credits (continues) per player, shown at the bottom of each HUD band */
#ifndef UNLIM
  if(np==1) g->p[1].cred=CRED_START+1;   /* 1-player game: player 2 has not used START yet, so shows one more credit; joining takes it to CRED_START */
#endif
  g->rec=0; g->rsrc=0; g->rt=0; g->rnev=0; g->rlast=0; g->rn=0; g->rp0=0; g->rp1=0; g->tsh=0;
  int dm=0; int two=DEMO_2P;
  if(np==0) dm=1;
  if(np>=3) dm=1;
  if(np==0) if(DEMOREC_N>0){   /* recorded demos built into the ROM (demo_rec/rec*.srm, up to 3): one per attract cycle in turn */
    int k=PS->dcyc; while(k>=DEMOREC_N) k-=DEMOREC_N;
    PS->dcyc=k+1;
    g->rptr=rom_slot(k);
    int n=(g->rptr[1]<<8)|g->rptr[2];
    if(n>0){ g->rec=2; g->rn=n; two=0; if((g->rptr[0]&15)==2) two=1; }
  }
  if(np==5){ *(volatile u8*)0xA130F1=1; g->rec=3; g->rsrc=1; g->rn=(sram_rb(REC_STREAM+1)<<8)|sram_rb(REC_STREAM+2); two=0; { int h=sram_rb(REC_STREAM); if((h&15)==2) two=1; } }
  if(np==3) two=0;
  if(np==4) two=1;
  if(dm){ g->demo=1; g->dfr=ATT_DEMO; demo_init(g,two);   /* 64 = screen setup overhead, measured (DEMO_SETUP: the 2-player demo's longer setup, demoai.c); demo_init (demoai.c): fixed random state, AI state, player 2 */ }
  if(g->rec!=0) g->dfr=30000; if(np>=3) g->dfr=30000;   /* recording / playback of the SRAM demo: not cut off at 31 s (the countdown is only for information; a recording ends with the game over, REC_MAXEV events) */
  if(np==3) rec_begin(g,1);
  if(np==4) rec_begin(g,2);
  if(np==2){ start_pl(&g->p[1],123); g->twop=1; }
  for(int r=0;r<=15;r++) row_in(g,r);
  hud(g);
  if(dm) put_text(18,26,"DEMO");
  if(g->rec==1) put_text(18,26,"REC ");   /* game VRAM: the HUD font; the side bands show the demo players' normal HUD */
  /* the side bands (border + HUD cells) are read back into HB: the cover replaces them, the wipe puts them back row by row */
  { volatile u16 *hp=HB; for(int r=0;r<28;r++){
      VDP_CTRL32=VRAM_R(0xC000+(u32)(r*64)*2); hp[0]=VDP_DATA; hp[1]=VDP_DATA; hp[2]=VDP_DATA; hp[3]=VDP_DATA; hp[4]=VDP_DATA; hp[5]=VDP_DATA; hp[6]=VDP_DATA;
      VDP_CTRL32=VRAM_R(0xC000+(u32)(r*64+33)*2); hp[7]=VDP_DATA; hp[8]=VDP_DATA; hp[9]=VDP_DATA; hp[10]=VDP_DATA; hp[11]=VDP_DATA; hp[12]=VDP_DATA; hp[13]=VDP_DATA; hp+=14; } }   /* (unrolled: the loop overhead at -O0 would cost frames) */
  g->cvn=0; g->cvs=0; g->cvp=1;   /* the cover is on from here: HUD cells go to the HB table until the wipe reaches their row */
  /* arcade level start: the playfield is a solid grey (plane A, priority 0 = behind the sprites; palette line 2 colour 15 turned grey, restored after the wipe),
     wiped away from the bottom by the game loop (2 rows per frame) */
  VDP_CTRL32=CRAM_W(2*32+15*2); VDP_DATA=sgc;
  { volatile u32 *dp=(volatile u32*)0xC00000; u32 cv=((u32)(0xC000|BORDER_CELL)<<16)|(0xC000|BORDER_CELL);   /* two cells per write */
    for(int r=0;r<28;r++){ VDP_CTRL32=VRAM_W(0xC000+(u32)(r*64)*2); for(int k=0;k<5;k++){ *dp=cv; *dp=cv; *dp=cv; *dp=cv; } } }   /* the whole screen, side bands (HUD) too; priority: the grey covers the sprites too (the players are revealed by the wipe, not before) */
  VDP_CTRL32=VRAM_W(0xD000); for(int i=0;i<16;i++) VDP_DATA=0;   /* sprite table: the screens before (cutscene, menu) leave sprites behind that now point at game cells = junk on the grey */
  PS->prev[0]=0xff; PS->prev[1]=0xff;
  g->dst=(short)VBCOUNT;
  vb_next(); VDP_CTRL=0x8700; VDP_CTRL=0x8174;   /* at the start of the vblank (not mid-frame: the top of the first frame was black = a half-grey frame); the backdrop goes back to black (the side bands) */
}
/* ---------- pre-game cutscene (Amiga, after 1/2 PLAYER): a propeller plane flies in from the right over the jungle, crash-lands and skids left; fade in, 4 object sprites
   (32x24: plane = objects 0+1, smoke puffs = objects 2+3), steps every 3 frames (table cut_*), fade out. Data: gen_cutscene.py.
   Timeline in frames at 60 Hz, 0 = start of the fade-in: sprites from 16, big blast at 241 (Amiga sfx 9 when the plane hits the ground), long explosion at 403 (sfx 21),
   fade-out from 521, end at 537. Music: the title tune stops at START and the cutscene is silent apart from those two effects (arcade); the level tune starts with the game. */
#define CUT_FIN 16
#define CUT_SFX1 92
#define CUT_SFX2 198
#define CUT_FOUT 270
#define CUT_END 286
static void cut_fade(int lv){   /* table cut_fadepal: 9 levels x 32 colours (a plain copy: it must fit in the vertical blank) */
  VDP_CTRL32=CRAM_W(0);
  const u16 *p=p_cut_fadepal+lv*32;
  for(int i=0;i<32;i++) VDP_DATA=p[i];
}
static int cutscene(void){
  scr_begin();
  VDP_CTRL32=VRAM_W((u32)CUT_BG_CELL*32); for(int i=0;i<CUT_NBG*8;i++) VDP_DATA32=p_cut_bg[i];
  VDP_CTRL32=VRAM_W((u32)CUT_SPR_CELL*32); for(int i=0;i<9*12*8;i++) VDP_DATA32=p_cut_spr[i];
  /* the picture sits one row lower (rows 2-26); the row above it (row 1) is filled with the sky blue (palette index 8), row 27 is the black strip */
  VDP_CTRL32=VRAM_W(2044*32); for(int i=0;i<8;i++) VDP_DATA32=0x88888888u;
  int fo=0; if(PS->ovs) fo=1;   /* FULL: the picture sits at the bottom of the screen (rows 3-27), sky blue above it, no black strip */
  VDP_CTRL32=VRAM_W(PLANE_B+(u32)(1*64)*2); for(int k=0;k<40;k++) VDP_DATA=2044;
  if(fo){ VDP_CTRL32=VRAM_W(PLANE_B); for(int k=0;k<40;k++) VDP_DATA=2044; VDP_CTRL32=VRAM_W(PLANE_B+(u32)(2*64)*2); for(int k=0;k<40;k++) VDP_DATA=2044; }
  for(int ty=0;ty<25;ty++){
    VDP_CTRL32=VRAM_W(PLANE_B+(u32)((ty+2+fo)*64)*2);
    for(int tx=0;tx<40;tx++) VDP_DATA=p_cut_map[ty*40+tx];
  }
  /* the black strip at the bottom (row 27) masks the crashing plane: opaque black high-priority cells on plane A (palette line 1 index 9 is black) hide the low-priority sprite where it crosses the strip */
  VDP_CTRL32=VRAM_W(2045*32); for(int i=0;i<8;i++) VDP_DATA32=0x99999999u;
  if(fo==0){ VDP_CTRL32=VRAM_W(0xC000+(u32)(27*64)*2); for(int k=0;k<40;k++) VDP_DATA=0xA000|2045; }
  VDP_CTRL=0x8B00; VDP_CTRL=0x8700;
  cut_fade(0);
  VDP_CTRL32=VRAM_W(0xD000); for(int i=0;i<16;i++) VDP_DATA=0;
  scr_show();
  snd_music(-1);
  PS->prev[0]=pad_cur(0); PS->prev[1]=pad_cur(1);
  int ei=-1, cnt=0, lv=0, ret=0;
  for(int t=0;t<CUT_END;t++){
    wait_vb();
    { int c0=pad_cur(0), c1=pad_cur(1); int p0=pad_press(0,c0), p1=pad_press(1,c1);
      if(p0&128){ ret=1; break; } if(p1&128){ ret=1; break; } }   /* START skips (the Amiga plays it through) */
    if(t==0) snd_sfx(12);   /* arcade intro sound $A5 (dive whine / "alarm", first 165 frames), started at START like the arcade */
    if(t==CUT_SFX1) snd_sfx(6);
    if(t==CUT_SFX2) snd_sfx(11);
    { int nl;
      if(t<CUT_FOUT){ nl=(t+1)>>1; if(nl>8) nl=8; }
      else { nl=8-((t-CUT_FOUT)>>1); if(nl<0) nl=0; }
      if(nl!=lv){ lv=nl; cut_fade(lv); } }
    if(t>=CUT_FIN){
      if(ei<0){ ei=0; cnt=1; }
      else { cnt--; if(cnt<=0){ if(ei<CUT_NENT-1){ ei++; cnt=3; if(ei<146) cnt=2; if(ei<76) cnt=1; } else cnt=1000; } }
      int x0=p_cut_x[ei], y=p_cut_y[ei]+16+128, k0=p_cut_k0[ei], k2=p_cut_k2[ei];
      if(fo) y+=8;
      int a=0x2000|(CUT_SPR_CELL+k0*12), b=0x2000|(CUT_SPR_CELL+12), c2=0x2000|(CUT_SPR_CELL+(k2-1)*12), d=0x2000|(CUT_SPR_CELL+k2*12);
      int y2=y; if(k2==0) y2=0;
      VDP_CTRL32=VRAM_W(0xD000);
      VDP_DATA=y2; VDP_DATA=0xE01; VDP_DATA=d; VDP_DATA=x0+72+128;   /* later objects are in front: the list is drawn back to front, earlier = on top, so obj 3 first */
      VDP_DATA=y2; VDP_DATA=0xE02; VDP_DATA=c2; VDP_DATA=x0+40+128;
      VDP_DATA=y; VDP_DATA=0xE03; VDP_DATA=b; VDP_DATA=x0+32+128;
      VDP_DATA=y; VDP_DATA=0xE00; VDP_DATA=a; VDP_DATA=x0+128;
    }
  }
  VDP_CTRL=0x8134;
  return ret;
}
static int game_loop(struct game *g);
/* Attract cycle = title + ranking + demo = the length of tune 0 (4320 frames, 72 s: music/mkxgm.py find_loop), so the tune restarts exactly when the title comes back; the title always restarts it */
/* ---- Sega boot logo (as in Forgotten Worlds: the logo shimmers by cycling palette line 0, 96 frames, no sound), shown once at power-on ---- */
static void sega_logo(void){
  { int tv=*(volatile u16*)0xFF003E; if(tv>0) return; }   /* test hook: the harness skips the screens */
  VDP_CTRL=0x8134;
  VDP_CTRL32=VRAM_W(0xC000); for(int i=0;i<64*32;i++) VDP_DATA=0;
  VDP_CTRL32=VRAM_W(PLANE_B); for(int i=0;i<64*32;i++) VDP_DATA=0;
  VDP_CTRL32=VRAM_W(HSCR); VDP_DATA=0; VDP_DATA=0;
  VDP_CTRL32=0x40000010; VDP_DATA=0; VDP_DATA=0;
  VDP_CTRL32=VRAM_W(0xD000); for(int i=0;i<4;i++) VDP_DATA=0;
  VDP_CTRL32=VRAM_W(32); for(int i=0;i<48*8;i++) VDP_DATA32=p_sega_tiles[i];
  for(int r=0;r<4;r++){ VDP_CTRL32=VRAM_W(0xC000+(u32)((12+r)*64+14)*2); for(int k=0;k<12;k++) VDP_DATA=0x8001+r*12+k; }
  VDP_CTRL32=CRAM_W(0); for(int i=0;i<64;i++) VDP_DATA=0;
  VDP_CTRL=0x8700;
  scr_show();
  int sprev=pad_cur(0)|pad_cur(1);
  for(int f=0;f<SEGA_NFRAMES+30;f++){
    wait_vb();
    { int sc=pad_cur(0)|pad_cur(1); int sp=sc&~sprev; sprev=sc;
      if(sp&128){ VDP_CTRL32=CRAM_W(0); for(int i=0;i<16;i++) VDP_DATA=0; break; } }   /* START skips the logo */
    if(f<SEGA_NFRAMES){
      int s=p_sega_seq[f]; int ch=1; if(f>0) if(s==(int)p_sega_seq[f-1]) ch=0;
      if(ch){ VDP_CTRL32=CRAM_W(0); for(int i=0;i<16;i++) VDP_DATA=p_sega_pal[s*16+i]; }
    } else if(f==SEGA_NFRAMES){ VDP_CTRL32=CRAM_W(0); for(int i=0;i<16;i++) VDP_DATA=0; }   /* black for half a second, then the title */
  }
}
static int attract(struct game *g){
  for(;;){
    snd_music(-1); snd_stop_ch(1); snd_stop_ch(2);
    snd_title();   /* (MD+ track 3 or PCM effect 15) the arcade title tune ($70, 16 s, rendered from the arcade as PCM: the FM conversion (music/arc, tune4) lost the drum hits and some notes; plays once over the title and the ranking, silence after it; no game music in the title) */
    *(volatile u16*)0xFF007A=VBCOUNT; (*(volatile u16*)0xFF0078)++;   /* test hook: vblank count at each title start, number of titles */
    { int tv=*(volatile u16*)0xFF003E; if(tv>0) if(tv<3) return tv; }   /* test hook: $FF003E = 1/2 skips the screens (th.py sets it unless SCREENS=1) */
    int r=title_screen(ATT_TITLE,0);
    while(r==-1) r=title_screen(ATT_TITLE,1);   /* back from OPTIONS: the title with the menu again */
    if(r==-2) continue;                         /* B in the menu: the title from the start */
    if(r>0) return r;
    r=rank_screen(ATT_RANK); if(r>0) continue;   /* START on the ranking or in the demo goes back to the title */
    snd_stop_ch(1); snd_music_keep(0);   /* the game tune starts with the demo (already playing in Amiga mode: the title tune is the same song), like the arcade ($41) */
    start_game(g,0); r=game_loop(g); if(r>0) continue;
    g->gov=1; hud(g); clear_text(13,13,11); put_text(14,13,"GAME OVER");   /* the arcade shows GAME OVER over the last picture of the demo */
    if(r!=0) snd_music(2);   /* (r 0: the game over already played its tune inside the game) */
    for(int i=0;i<200;i++) wait_vb();   /* the arcade ends the demo with the game-over tune ($60) over the last picture */
  }
}
static void play_game(struct game *g,int np){
  if(np>=3){ snd_music(0); start_game(g,np); game_loop(g); return; }   /* OPTIONS: record / play back the demo: no cutscene, no high score */
  if(*(volatile u16*)0xFF003E==0) cutscene();   /* test hook: the harness skips it (th.py sets $FF003E unless SCREENS=1) */
  snd_music(0);   /* the game runs to the Amiga tune 0 (restarted at game start) */
  start_game(g,np);
  game_loop(g);
  hiscore_after(g);
}
