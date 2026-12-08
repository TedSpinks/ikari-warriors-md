/* ---------- attract demo AI (included by main28.c in place of the old arcade input script) ----------
   Both players are driven from the live game state every frame: scroll position, terrain ahead (terrain() probes per map column),
   soldiers, enemy tanks, turrets, mines, pickups and the other player. Enemy fire is switched off in the demo as in the arcade
   (eb_fire in b3.c and the soldier shot in hot.s check g->demo); everything else follows the normal rules, so a player who walks into a soldier,
   a mine, a bunker wall or a blast still dies (then the usual respawn and walk-in; the demo never takes the last life).
   Player 1 leads: he walks the open lane ahead at the pace of the arcade demo (schedule DEMO_RATE, walk / pause rhythm), stops to line up and
   fires short bursts, throws a grenade now and then at a tank, a bunker or a group. Player 2 flanks on the other side of player 1, hangs back
   about 34 px, prefers the soldiers on his side, fires slower single shots and throws grenades more often.
   Everything is deterministic: own xorshift per player, seeded at the demo start with the game's random state (screens.c start_game).
   Cost: the enemy scan runs every 4 frames, the 13-column terrain scan (52 probes) every 8 frames, players on different frames. */
#include "gdata.h"
#include "game.h"
#include "demoai.h"
typedef short s16;
#ifdef AI_PROF   /* scanline cost per section: max at $FF9860+2k, sum (32 bit) at $FF9880+4k, count at $FF98A0+2k */
#define PB int pl0=(int)((*(volatile u16*)0xC00008)>>8);
#define PE(k) { int l1=(int)((*(volatile u16*)0xC00008)>>8); int d=l1-pl0; if(d<0) d+=262; if(d){ volatile u16 *m=(volatile u16*)(0xFF9860+2*(k)); if(d>*m) *m=d; volatile u32 *sm=(volatile u32*)(0xFF9880+4*(k)); *sm+=d; ((volatile u16*)0xFF98A0)[k]++; } pl0=l1; }
#else
#define PB
#define PE(k)
#endif
#define SCROLL_LINE 110   /* as main28.c */
extern int terrain_a(struct game *g,int sx,int sy,int *cell);   /* hot.s */
#define terrain terrain_a
/* small helpers duplicated from main28.c (this file is its own translation unit, compiled with -Os: at -O0 the AI cost 30+ scanlines per player per frame) */
#define iabs(v) ((v)<0?-(v):(v))   /* a macro: function calls are expensive at -O0 */
static int dir_dx(int d){ if(d>=1){ if(d<=3) return -1; } if(d>=5){ if(d<=7) return 1; } return 0; }
static int dir_dy(int d){ if(d==0) return -1; if(d==1) return -1; if(d==7) return -1; if(d>=3){ if(d<=5) return 1; } return 0; }
static int ofs_x(int d){ if(d==0) return 14; if(d==1) return 3; if(d==2) return -2; if(d==3) return -1; if(d==4) return 3; if(d==5) return 3; if(d==6) return 14; return 12; }
static int ofs_y(int d){ if(d==0) return 0; if(d==1) return 2; if(d==2) return 6; if(d==3) return 4; if(d==4) return 10; if(d==5) return 4; if(d==6) return 6; return 6; }
#define DEMO_RATE 9        /* leader schedule: 9/16 px of scroll per frame (arcade demo: about 0.6 of full walking speed with pauses) */
#define DEMO_AHEAD 24      /* the leader may run this many px ahead of the schedule */
#define DEMO_WMAX 1720     /* the leader stops advancing here (before the river) and fights on the spot until the timer ends */
#define DEMO_LAG 2         /* px of the follower behind the leader is 34 + this weave */
extern void ai_scan_a(struct game *g,int y,int blk,short *out); extern void ai_enemies_a(struct game *g,int px,int py,short *q); extern int ai_line_a(struct game *g,int x,int y,int dx,int dy,int n,int mask);   /* hot.s */
#define AQ   ((short*)0xFF9900)   /* scratch: parameters / results of ai_enemies_a */
static int ai_rnd(struct ai *a){ u16 v=(u16)a->seed; if(v==0) v=0x2F6B; v^=v<<7; v^=v>>9; v^=v<<8; a->seed=(short)v; return (int)(v&0x7fff); }
/* how far a shot in direction d passes from a soldier at (dx,dy) = (e->x - p->x, e->y - p->y); 999 out of range (shot geometry of fire_shot / hit_a) */
static int ai_miss(int d,int dx,int dy){
  int ax, ay;
  if(d==0){ if(dy>-4) return 999; if(dy<-70) return 999; return iabs(dx-6); }
  if(d==4){ if(dy<6) return 999; if(dy>66) return 999; return iabs(dx+5); }
  if(d==2){ if(dx>-6) return 999; if(dx<-68) return 999; return iabs(dy-6); }
  if(d==6){ if(dx<10) return 999; if(dx>68) return 999; return iabs(dy-6); }
  if(d==1){ ax=dx+5; ay=dy-2; if(ax>-6) return 999; if(ax<-58) return 999; return iabs(ax-ay); }
  if(d==7){ ax=dx-4; ay=dy-6; if(ax<6) return 999; if(ax>58) return 999; return iabs(ax+ay); }
  if(d==3){ ax=dx+9; ay=dy-4; if(ax>-6) return 999; if(ax<-58) return 999; return iabs(ax+ay); }
  ax=dx+5; ay=dy-4; if(ax<6) return 999; if(ax>58) return 999; return iabs(ax-ay);
}
/* a shot from p in direction d over n px: 1 if no blocking ground on the way (bullets stop at attr 1) */
static int ai_clear(struct game *g,int px,int py,int d,int n){
  int ddx=0, ddy=0; int sx=dir_dx(d), sy=dir_dy(d);   /* the bullet's own probe points: every 6 px from its first step */
  if(sx<0) ddx=-6; if(sx>0) ddx=6; if(sy<0) ddy=-6; if(sy>0) ddy=6;
  if(n<1) n=1;
  return ai_line_a(g,px+ofs_x(d)+8,py+ofs_y(d)+8,ddx,ddy,n,1);
}
/* is a point (dx,dy) from the shooter within 36 px of the first 84 px of a shot in direction d (where a tank shell can explode) */
static int ai_online(int d,int dx,int dy){
  int sx=dir_dx(d)*12, sy=dir_dy(d)*12, x=0, y=0;
  for(int t=0;t<7;t++){ x+=sx; y+=sy; if(iabs(dx-x)<36) if(iabs(dy-y)<36) return 1; }
  return 0;
}
/* best shot direction at (dx,dy): returns it, *err = miss distance */
static int ai_bestdir(int dx,int dy,int *err){
  int bd=0, be=999;
  for(int d=0;d<8;d++){ int m=ai_miss(d,dx,dy); if(m<be){ be=m; bd=d; } }
  *err=be; return bd;
}
/* ---- terrain per map column (every 8 frames): rows of the up probe and 1, 2 cells further, the feet row for sideways steps ---- */
static void ai_mark(struct ai *a,int x0,int x1){   /* player x range [x0,x1] is a hazard: the columns of those up probes */
  int c0=(x0+16)>>4, c1=(x1+16)>>4;
  if(c0<0) c0=0; if(c1>12) c1=12;
  short *q=&a->ca[0]; q+=c0;
  for(int c=c0;c<=c1;c++){ *q|=32; q++; }
}
static void ai_scan(struct game *g,struct player *p,struct ai *a){
  int blk=9; if(p->intank) blk=11;
  ai_scan_a(g,p->y,blk,&a->ca[0]);   /* hot.s */
  /* hazards ahead: hidden / crawling mines and rocket triggers (ov box: x -12..23, y -12..19, plus a margin), enemy tanks */
  struct wo *w=&g->wo[WO_HM];
  for(int k=0;k<6;k++,w++){ if(w->on==0) continue; int dy=w->y-p->y; if(dy<-72) continue; if(dy>28) continue; ai_mark(a,w->x-30,w->x+19); }
  struct etank *t=g->et;
  for(int k=0;k<MAXET;k++,t++){ if(t->on==0) continue; int dy=t->y-p->y; if(dy<-80) continue; if(dy>34) continue; ai_mark(a,t->x-30,t->x+30); }
}
/* sideways reach along the feet row from the current column */
static void ai_span(struct ai *a,int cx,int *lo,int *hi){
  short *q=&a->ca[0]; int l=cx, h=cx;
  while(l>1){ if(q[l-1]&8) break; l--; }
  while(h<12){ if(q[h+1]&8) break; h++; }
  *lo=l; *hi=h;
}
/* open lane nearest to column pc that can be reached sideways; -1 none */
static int ai_lane(struct ai *a,int cx,int pc,int pref){
  int lo, hi; ai_span(a,cx,&lo,&hi);
  if(pc<lo) pc=lo; if(pc>hi) pc=hi;
  for(int pass=0;pass<3;pass++){
    int mask=1|2|4|16|32; if(pass==1) mask=1|2|4|32; if(pass==2) mask=1|32;
    for(int dist=0;dist<12;dist++){
      int c1=pc-dist, c2=pc+dist;
      if(pref>0){ int t=c1; c1=c2; c2=t; }
      if(c1>=lo) if(c1<=hi) if(c1!=a->ban) if(c1>=1){ short *q=&a->ca[0]; q+=c1; if((*q&mask)==0) return c1; }
      if(dist) if(c2>=lo) if(c2<=hi) if(c2!=a->ban) if(c2>=1){ short *q=&a->ca[0]; q+=c2; if((*q&mask)==0) return c2; }
      if(c1<lo) if(c2>hi) break;
    }
  }
  return -1;
}
/* grenade landing test in direction d: value of the targets there (0 = no throw); *big = a tank or a bunker that will blow up */
static int ai_gscore(struct game *g,struct player *p,struct player *o,int d,int *big){
  int lx=p->x+8, ly=p->y; int ddx=dir_dx(d), ddy=dir_dy(d);
  if(ddx<0) lx-=72; if(ddx>0) lx+=72; if(ddy<0) ly-=72; if(ddy>0) ly+=72;
  *big=0;
  if(lx<0) return 0; if(lx>196) return 0; if(ly<-4) return 0;
  { struct tank *t=g->tk; for(int k=0;k<MAXT;k++,t++) if(t->on){ if(iabs(t->x-lx)<48) if(iabs(t->y-ly)<48) return 0; } }   /* never our own parked tanks */
  int n=0;
  struct enemy *e=g->e;
  for(int k=0;k<MAXE;k++,e++){ if(e->on==0) continue; if(e->shoot) continue; int ex=e->x-lx, ey=e->y+12-ly; if(ex>=-28) if(ex<=17) if(ey>=-24) if(ey<=17) n++; }
  struct etank *q=g->et;
  for(int k=0;k<MAXET;k++,q++){ if(q->on==0) continue; int ex=q->x-lx, ey=q->y-ly; if(ex>=-30) if(ex<=14) if(ey>=-26) if(ey<=14){ n+=3; *big=1; } }
  struct wo *w=&g->wo[WO_TUR];
  for(int k=0;k<2;k++,w++){ if(w->on==0) continue; if(iabs(w->x-lx)<20) if(iabs(w->y-ly)<20){ n+=3; *big=1; } }
  { int cell; if(terrain(g,lx+8,ly+8,&cell)&8){   /* a bunker wall: its explosion covers the whole object, so none of it may be near the thrower */
      int nw=0; for(int k=-32;k<=32;k+=16){ if(terrain(g,p->x+16+k,p->y-20,&cell)&8) nw=1; if(terrain(g,p->x+16+k,p->y+12,&cell)&8) nw=1; if(terrain(g,p->x+16+k,p->y+44,&cell)&8) nw=1; }
      if(nw) return 0;
      n+=3; *big=1; } }
  if(n) if(o->on){   /* the other player must be clear of the explosion (and of the big blast that follows a tank or a bunker) */
    int r=64; if(*big) r=104; if(o->intank) r=104;
    if(iabs(o->x+8-lx)<r) if(iabs(o->y-ly)<r) return 0;
  }
  return n;
}
static int ai_neartank(struct game *g,struct player *p){
  struct tank *t=g->tk; for(int k=0;k<MAXT;k++,t++) if(t->on){ if(iabs(t->x-p->x)<=27) if(iabs(t->y-p->y)<=23) return 1; }
  return 0;
}
/* ---- decisions (every 4 / 8 frames) ---- */
static struct enemy *ai_enemy(struct game *g,int k);
/* aim at the target (cached for the decisions): best direction, miss distance, line of fire clear, the line-up spot's line clear */
static void ai_think_aim(struct game *g,struct player *p,struct ai *a){
  a->cd=-1; a->cok=0; a->alv=0; a->serr=999;
  if(a->tgt<0) return;
  struct enemy *t=ai_enemy(g,a->tgt); if(t->on==0) return; if(t->shoot) return;
  int dx=t->x-p->x, dy=t->y-p->y, er;
  int d=ai_bestdir(dx,dy,&er);
  a->sd=d; a->serr=er;
  if(er<20){ a->cd=d; a->cok=ai_clear(g,p->x,p->y,d,iabs(dx)+iabs(dy)); }
  a->wok=1;
  if(p->intank){ int sx=dir_dx(d), sy=dir_dy(d); int ddx=0, ddy=0; if(sx<0) ddx=-6; if(sx>0) ddx=6; if(sy<0) ddy=-6; if(sy>0) ddy=6;
    int bx=p->x+8, by=p->y+4; if(sx<0) bx-=14; if(sx>0) bx+=14; if(sy<0) by-=12; if(sy>0) by+=12;
    a->wok=ai_line_a(g,bx+8,by+8,ddx,ddy,84,8); }   /* no bunker wall within a shell's flight (and its explosion) */
  if(iabs(dy)>=iabs(dx)){ int ax=t->x-6, dd=0; if(dy>0){ ax=t->x+5; dd=4; } a->alv=ai_clear(g,ax,p->y,dd,iabs(dy)); }
}
static void ai_think_enemies(struct game *g,int i,struct player *p,struct player *o,struct ai *a,struct ai *oa){
  if(a->tgt>=0){ struct enemy *t=ai_enemy(g,a->tgt); int gone=0; if(t->on==0) gone=1; else if(t->shoot) gone=1; if(gone) a->eng=0; }   /* the target fell (or left): progress */
  { short *q=AQ; q[0]=a->tgt; q[1]=a->ign; q[2]=i; q[3]=oa->tgt; q[4]=o->x; q[5]=a->side; }
  ai_enemies_a(g,p->x,p->y,AQ);   /* hot.s: the scoring loop over the 19 soldier records */
  int best, bs, dang; { short *q=AQ; best=q[6]; bs=q[7]; dang=q[8]; }
  a->tgt=best; a->tsc=bs; a->dang=dang;
  a->mn=0; { struct wo *w=&g->wo[WO_HM]; for(int k=0;k<6;k++,w++){ if(w->on){ int dy=w->y-p->y; if(dy>-70) if(dy<60) a->mn=1; } } }
  /* pickup nearby: go for it unless the other player is closer */
  a->itx=-1000;
  { struct item *t=g->it; int bi=30000;
    for(int k=0;k<8;k++,t++){
      if(t->on==0) continue;
      int gx=t->x-8, gy=t->y-4; int dx=gx-p->x, dy=gy-p->y;
      if(iabs(dx)>72) continue; if(dy<-56) continue; if(dy>34) continue; if(gy>168) continue;
      int s=iabs(dx)+iabs(dy);
      if(o->on){ int so=iabs(gx-o->x)+iabs(gy-o->y); if(so<s) continue; }
      if(s<bi){ bi=s; a->itx=gx; a->ity=gy; }
    } }
  /* a parked tank with fuel nearby: the nearer player goes for it (the other one if he already drives one) */
  if(p->intank==0) if(a->tk==0) if(a->march==0){
    struct tank *t=g->tk;
    for(int k=0;k<MAXT;k++,t++){
      if(t->on==0) continue; if(t->fl<32) continue;
      int dx=t->x-p->x, dy=t->y-p->y;
      if(iabs(dx)>96) continue; if(dy<-80) continue; if(dy>40) continue;
      if(oa->tk==k+1) continue;
      if(o->on) if(o->intank==0) if(o->wi==0){ int dm=iabs(dx)+iabs(dy), dn=iabs(t->x-o->x)+iabs(t->y-o->y); if(dn<dm) continue; }
      a->tk=k+1; a->tkt=0; break;
    }
  }
}
static void ai_think_grenade(struct game *g,int i,struct player *p,struct player *o,struct ai *a){
  if(a->gcd>0) return; if(a->gst) return;
  if(p->ng<=0) return; if(p->b[3].on) return; if(p->intank) return; if(a->tk) return;
  if(ai_neartank(g,p)) return;
  int need=3; if(i) need=2;
  /* one direction per call (cost): player 1 ahead only (up, up-left, up-right), player 2 also sideways */
  int n=3; if(i) n=5;
  a->gdc++; if(a->gdc>=n) a->gdc=0;
  int bd=0; if(a->gdc==1) bd=1; if(a->gdc==2) bd=7; if(a->gdc==3) bd=2; if(a->gdc==4) bd=6;
  int bbig; int bv=ai_gscore(g,p,o,bd,&bbig);
  if(bv<need) return;
  a->gst=6; a->gd=bd; a->gcd=300+(ai_rnd(a)&127); if(i) a->gcd=150+(ai_rnd(a)&63);
  if(bbig){ a->hold=150; a->ret=24; a->evx=-dir_dx(bd); a->evy=-dir_dy(bd); if(a->evy==0) a->evy=1; }   /* a tank / bunker / turret blows up with a big blast (about 60 px): back off */
}
static void ai_think_lane(struct game *g,int i,struct player *p,struct player *o,struct ai *a,int lead){
  ai_scan(g,p,a);
  int cx=(p->x+16)>>4; if(cx<1) cx=1; if(cx>12) cx=12;
  int pc=cx, pref=0;
  if(lead){
    /* the leader keeps his lane while it is open; at the edges he drifts back towards the middle */
    if(p->x<24) pc=cx+1; if(p->x>152) pc=cx-1;
    if(o->on){ if(iabs(o->x-p->x)<32){ if(o->x>p->x) pref=-1; else pref=1; } }
  } else {
    /* the follower flanks: 52 px to his side of the leader; a blocked side for a while = change sides */
    int gx=o->x+52; if(a->side<0) gx=o->x-52;
    if(gx<4){ if(a->sidet==0){ a->side=1; a->sidet=180; } gx=4; }
    if(gx>172){ if(a->sidet==0){ a->side=-1; a->sidet=180; } gx=172; }
    pc=(gx+16)>>4; pref=a->side;
  }
  int c=ai_lane(a,cx,pc,pref);
  if(c<0){ a->gx=p->x; return; }
  if(lead==0) if(o->on){ int lx=(c<<4)-8; if(iabs(lx-o->x)<30){ if(a->sidet==0){ a->side=-a->side; a->sidet=120; } } }
  int gx=(c<<4)-8;
  if(c==cx){ gx=p->x; if(gx<(c<<4)-13) gx=(c<<4)-13; if(gx>(c<<4)-3) gx=(c<<4)-3; }   /* already in the lane: keep x, away from the column edges */
  /* weave: a slow triangle wave, player 1 small, player 2 wider */
  { int ph=a->t&127; int v; if(ph<64) v=ph-32; else v=96-ph;
    if(i) v>>=2; else v>>=3;
    int wx=gx+v; if(((wx+16)>>4)==c) gx=wx; }
  if(gx<0) gx=0; if(gx>176) gx=176;
  a->gx=gx;
}
/* ---- one player, every frame ---- */
/* set the player's input from mask m (1 up, 2 down, 4 left, 8 right, 16 fire, 32 bomb), every frame: never a step that gets closer to a
   mine / rocket trigger (touch box dx -12..23, dy -12..19 as in mine_tick's ov; only when one is near, flag a->mn from the enemy scan), never
   a probe into a bunker wall (it blows up and kills), never the bottom edge */
static void ai_apply(struct game *g,struct player *p,struct ai *a,int m){
  int up=m&1, dn=m&2, lf=m&4, rt=m&8;
  p->up=0; p->dn=0; p->lf=0; p->rt=0; p->ffire=0; p->ufire=0; p->bkey=0; p->six=0; p->am=0; p->fire=0;
  if(a->mn){
    struct wo *w=&g->wo[WO_HM];
    for(int k=0;k<6;k++,w++){
      if(w->on==0) continue;
      int dx=w->x-p->x, dy=w->y-p->y;
      if(dx<-22) continue; if(dx>33) continue; if(dy<-30) continue; if(dy>29) continue;
      if(dx<=5) lf=0; else rt=0;
      if(dy<=3) up=0; else dn=0;
      m&=~(16|32); a->fon=0; a->gst=0;
    }
  }
  { int cell; int nx=p->x;
    if(lf){ if(terrain(g,p->x+12,p->y+23,&cell)&8) lf=0; else nx--; }
    if(rt){ if(terrain(g,p->x+24,p->y+23,&cell)&8) rt=0; else nx++; }
    if(up){ if(terrain(g,nx+16,p->y+15,&cell)&8) up=0; }
    if(dn){ if(p->y>=176) dn=0; else if(terrain(g,nx+16,p->y+27,&cell)&8) dn=0; } }
  if(up) p->up=1; if(dn) p->dn=1; if(lf) p->lf=1; if(rt) p->rt=1;
  if(m&16){ p->ffire=1; p->fire=1; }
  if(m&32) p->bkey=1;
}
/* soldier record k (pointer walk: indexing the 26-byte struct would be a software multiply at -O0) */
static struct enemy *ai_enemy(struct game *g,int k){ struct enemy *e=g->e; for(int j=0;j<k;j++) e++; return e; }
static void ai_player(struct game *g,int i,int lead){
  struct player *p=g->p, *o=g->p; struct ai *a=g->dai, *oa=g->dai;
  if(i){ p++; a++; } else { o++; oa++; }
  p->up=0; p->dn=0; p->lf=0; p->rt=0; p->ffire=0; p->ufire=0; p->bkey=0; p->six=0; p->am=0; p->fire=0;
  if(p->on==0) return;
  if(p->dt) return;
  if(p->wi) return;   /* start lock / walk-in: move_one drives him */
  a->t++;
  if(a->fcd>0) a->fcd--; if(a->gcd>0) a->gcd--; if(a->hold>0) a->hold--; if(a->bant>0){ a->bant--; if(a->bant==0) a->ban=-1; } if(a->sidet>0) a->sidet--;
  if(a->ignt>0){ a->ignt--; if(a->ignt==0) a->ign=-1; }
  if(a->march>0) a->march--;
  if(a->tgt>=0){ a->eng++; if(a->eng>150){ a->ign=a->tgt; a->ignt=360; a->tgt=-1; a->eng=0; a->march=150; } }   /* no kill for 2.5 s: give that one up and move on for a while */
  if(lead){ a->sch+=DEMO_RATE; if(a->pc>0) a->pc--; }
  /* Cost (everything here is -O0 C): each player decides at 30 Hz, on alternate frames (the two players on different frames); on the frame in
     between he keeps his input (still filtered by the wall / mine safety) and does at most one of the heavy scans: enemies (every 4 frames),
     the 13-column terrain scan, the grenade evaluation (every 8). So a frame carries one decision and at most one scan. */
  int ph=(a->t+i)&7;
  if(a->t<3) ai_think_lane(g,i,p,o,a,lead);
  if(ph&1){
    PB
    if(ph==1) ai_think_enemies(g,i,p,o,a,oa);
    if(ph==5) ai_think_aim(g,p,a);
    PE(0)
    if(ph==3) ai_think_lane(g,i,p,o,a,lead);
    PE(1)
    if(ph==7) ai_think_grenade(g,i,p,o,a);
    PE(2)
    ai_apply(g,p,a,a->in);
    return;
  }
  PB
  int up=0, dn=0, lf=0, rt=0, fire=0, bomb=0, sdir=-1;
  /* --- vertical intent: the leader follows the schedule and his walk / pause rhythm; the follower keeps 34 px behind the leader --- */
  int adv=0, back=0, late=0; if(a->march) late=1;
  if(lead){
    long ahead=(g->W<<4)-a->sch;
    if(a->pc==0){ if(a->pm){ a->pm=0; a->pc=40+(ai_rnd(a)&63); if(i) a->pc+=20; } else { a->pm=1; a->pc=8+(ai_rnd(a)&31); } }
    adv=1;
    if(a->pm) adv=0;
    if(ahead<-(48L<<4)){ adv=1; late=1; }
    if(a->march) if(ahead<0) adv=1;   /* behind the schedule: no pauses, no stopping to line up */
    if(ahead>((long)DEMO_AHEAD<<4)) adv=0;
    if(g->W>=DEMO_WMAX) adv=0;
    if(a->hold) adv=0;
    if(p->y>SCROLL_LINE+14) adv=1;           /* below the scroll line: walk up to it */
    if(o->on) if(o->wi==0) if(o->dt==0) if(o->y>166) if(p->y<=SCROLL_LINE+2) adv=0;   /* the partner is held up near the bottom edge: wait for him (scrolling would drag him off) */
  } else {
    int gy=166; if(o->on) if(o->wi==0) if(o->dt==0){ gy=o->y+34; { int v=a->t&63; if(v<32) gy+=v>>3; else gy+=(63-v)>>3; } }
    if(gy>166) gy=166; if(gy<SCROLL_LINE+8) gy=SCROLL_LINE+8;
    if(p->y>gy+2) adv=1;
    if(p->y<gy-14) back=1;
    if(a->hold) adv=0;
    if(p->y>170) adv=1;                       /* never at the bottom edge (it would stop the scroll) */
  }
  if(p->y>=172) back=0;
  /* --- horizontal goal: line up a shot, a pickup, or the lane --- */
  int gx=a->gx;
  struct enemy *te=0; if(a->tgt>=0){ te=ai_enemy(g,a->tgt); if(te->on==0) te=0; else if(te->shoot) te=0; }
  int tol=11; if(i) tol=14;
  int sd=-1, serr=999;
  if(te){
    int dx=te->x-p->x, dy=te->y-p->y; int adx=iabs(dx);
    sd=a->sd; serr=a->serr;   /* from the last enemy scan (at most 4 frames old) */
    if(serr<=tol){
      int ok=0; if(sd==a->cd) ok=a->cok;
      if(ok==0) serr=999;   /* scenery in the way (or not checked yet): no shot */
      else { gx=p->x; if(lead) if(late==0) if(dy<0) adv=0; }   /* lined up: stay put and fire */
    }
    if(serr>tol){
      if(iabs(dy)>=adx){   /* ahead or behind: line up under / over it */
        int ax=te->x-6; int d=0; if(dy>0){ ax=te->x+5; d=4; }
        if(dy<-6){ if(lead) if(late==0) if(dy>-60) if(a->hold==0) adv=0; }   /* the leader stops to line up a soldier ahead */
        (void)d; if(a->alv==0) ax=-1000;   /* no clear shot from there either: not worth lining up */
        if(ax>-1000){ int c=(ax+16)>>4; int cx=(p->x+16)>>4; int lo, hi; ai_span(a,cx,&lo,&hi); if(c>=lo) if(c<=hi) if(iabs(ax-p->x)<64) gx=ax; }
      } else if(late==0){   /* to the side: get level with it (shot line y + 6) at 24..56 px */
        int gy=te->y-6; int ax=p->x;
        if(adx>56){ if(dx<0) ax=te->x+48; else ax=te->x-48; }
        if(adx<24){ if(dx<0) ax=te->x+28; else ax=te->x-28; }
        { int c=(ax+16)>>4; int cx=(p->x+16)>>4; int lo, hi; ai_span(a,cx,&lo,&hi); if(c>=lo) if(c<=hi) gx=ax; }
        if(p->y>gy+2){ if(lead){ if(a->hold==0) if(g->W<DEMO_WMAX) adv=1; } else adv=1; }
        else if(p->y<gy-2){ adv=0; if(p->y<168) back=1; }
        else adv=0;
      }
    }
  }
  if(a->itx>-1000){ if(te==0) gx=a->itx; else if(serr<=tol) gx=a->itx; if(lead==0){ if(a->ity>p->y+4) back=1; if(a->ity<p->y-4) adv=1; } else { if(a->ity<p->y-2) if(a->hold==0) if(g->W<DEMO_WMAX) adv=1; } }
  /* going for a parked tank: walk to it and press the bomb button next to it */
  if(a->tk){
    struct tank *t=g->tk; for(int k=1;k<a->tk;k++) t++;
    a->tkt++;
    if(p->intank) a->tk=0; else if(t->on==0) a->tk=0; else if(a->tkt>210) a->tk=0;
    else {
      gx=t->x; adv=0; back=0;
      if(t->y<p->y-3) adv=1; if(t->y>p->y+3) if(p->y<172) back=1;
      if(iabs(t->x-p->x)<=18) if(iabs(t->y-p->y)<=14) if(a->gst==0){ a->gst=4; a->gd=0; }   /* the throw sequence: next to a tank the button gets in */
    }
  }
  /* driving: out before the fuel runs out, out at once (and away) when it burns */
  if(p->intank) if(a->gst==0){
    int out=0; if(p->thp<=12) out=1; if(p->burn) out=1;
    if(out){ a->gst=4; a->gd=4; if(p->burn){ a->ret=35; a->hold=150; a->evx=0; a->evy=1; } }
  }
  if(gx<p->x-1) lf=1; if(gx>p->x+1) rt=1;
  if(adv) up=1; if(back) dn=1;
  /* --- too close to the other player: the follower steps aside / back --- */
  if(lead==0) if(o->on){ int dx=p->x-o->x; if(iabs(dx)<30) if(iabs(p->y-o->y)<30){ lf=0; rt=0; if(dx<0) lf=1; else rt=1; if(p->y>=o->y){ if(p->y<166){ dn=1; up=0; } } else { up=1; dn=0; } } }
  /* --- a soldier too close: step away from it (and shoot it if lined up) --- */
  if(a->dang>=0) if(p->intank==0){
    struct enemy *e=ai_enemy(g,a->dang);
    if(e->on) if(e->shoot==0){
      int dx=e->x-p->x, dy=e->y-p->y;
      if(iabs(dx)<22) if(dy>-32) if(dy<28){
        int adx=iabs(dx);
        if(adx<16) if(dy<4) up=0;                                   /* do not walk into it */
        if(adx<20) if(iabs(dy-4)<20){ if(dx>0) rt=0; else lf=0; }   /* nor sideways into it */
        if(adx<14) if(dy>-26) if(dy<22){ lf=0; rt=0; if(dx>0) lf=1; else rt=1; if(dx==0){ if(p->x>88){ lf=1; rt=0; } else { rt=1; lf=0; } } }   /* step aside */
        if(adx<14) if(dy<0) if(dy>-24) if(p->y<168){ dn=1; up=0; }
        if(dy>0) dn=0;
        int er; int d=ai_bestdir(dx,dy,&er); if(er<=tol+4){ te=e; sd=d; serr=0; }
        if(iabs(dx)<14) if(dy>-16) if(dy<24){ te=0; a->fon=0; }   /* about to touch: just get away (a shot would step towards it) */
      }
    }
  }
  /* --- fire: one shot per press; the stick turns him to the shot's direction for those frames --- */
  int safe=1;
  if(p->intank) if(te){ if(a->wok==0) safe=0; }   /* a shell that ends in a bunker wall blows it up, and the wall's explosion sets the tank on fire */
  if(p->intank) if(te) if(o->on){ if(ai_online(sd,o->x-p->x,o->y-p->y)) safe=0; if(iabs(o->x-te->x)<44) if(iabs(o->y-te->y)<44) safe=0; }   /* a shell explodes: not near the partner */
  if(p->nb<30) if(serr>8) safe=0;   /* short of bullets: only sure shots */
  if(a->fon>0){ a->fon--; fire=1; sdir=a->fdr; }
  else if(safe) if(te) if(serr<=tol) if(a->fcd==0) if(p->nb>0) if(a->gst==0){
    a->fon=2; a->fdr=sd; fire=1; sdir=sd; a->shots++;
    if(i==0){ a->nb++; if(a->nb<3) a->fcd=8; else { a->nb=0; a->fcd=20+(ai_rnd(a)&15); } }
    else a->fcd=15+(ai_rnd(a)&15);
  }
  /* --- grenade throw: face, press, release --- */
  if(a->gst>0){ a->gst--; sdir=a->gd; fire=0; if(a->gst>=2) if(a->gst<=3) bomb=1; }
  if(sdir>=0){ int ddx=dir_dx(sdir), ddy=dir_dy(sdir); lf=0; rt=0; up=0; dn=0; if(ddx<0) lf=1; if(ddx>0) rt=1; if(ddy<0) up=1; if(ddy>0) dn=1; }
  if(up) if(dn){ if(a->ret) up=0; else dn=0; }
  /* --- flee: a burning tank (it blows up with a big blast when its 70 ticks run out) or a big blast going on: straight away from it --- */
  { int fx=0, fy=0, n=0; struct player *q=g->p;
    for(int k=0;k<2;k++,q++){ if(q->on) if(q->burn){ int dx=p->x-q->bx, dy=p->y-q->by; if(iabs(dx)<84) if(iabs(dy)<84){ fx+=dx; fy+=dy; n++; } } }
    struct wo *w=&g->wo[WO_BL];
    for(int k=0;k<5;k++,w++){ if(w->on){ int dx=p->x+8-w->x, dy=p->y+12-w->y; if(iabs(dx)<84) if(iabs(dy)<84){ fx+=dx; fy+=dy; n++; } } }
    if(n){ up=0; dn=0; lf=0; rt=0; sdir=-1; fire=0; a->fon=0; a->gst=0; bomb=0;
      if(fx<0) lf=1; if(fx>0) rt=1; if(fy<0) up=1; if(fy>=0) dn=1;
      if(p->y>=172){ dn=0; if(fx==0){ if(p->x>88) lf=1; else rt=1; } }
      if(p->intank) if(p->burn){ bomb=1; } } }   /* still inside a burning tank: get out */
  /* --- backing off from a big blast to come (after the throw) --- */
  if(a->ret>0) if(a->gst==0){ a->ret--; up=0; dn=0; lf=0; rt=0;   /* away from the throw (down at the bottom: sideways) */
    if(a->evy>0) dn=1; if(a->evy<0) up=1; if(a->evx>0) rt=1; if(a->evx<0) lf=1;
    if(p->y>=172){ dn=0; if(a->evx==0){ if(p->x>88) lf=1; else rt=1; } }
    if(sdir>=0){ sdir=-1; fire=0; a->fon=0; } }
  PE(3)
  { int m=0; if(up) m|=1; if(dn) m|=2; if(lf) m|=4; if(rt) m|=8; if(fire) m|=16; if(bomb) m|=32; a->in=m; }
  ai_apply(g,p,a,a->in);
  up=p->up; dn=p->dn; lf=p->lf; rt=p->rt;
  /* --- stuck: pressing up without moving or scrolling bans this column for a while; same for a sideways goal --- */
  { int still=0; if(up){ if(p->y==a->ly) if(g->W==a->lw) still=1; } if(still) a->stk++; else a->stk=0; }
  if(a->stk>=6){ a->stk=0; a->ban=(p->x+16)>>4; a->bant=120; ai_think_lane(g,i,p,o,a,lead); }
  { int still=0; if(lf|rt){ if(p->x==a->lx) still=1; } if(still) a->hstk++; else a->hstk=0; }
  if(a->hstk>=5){ a->hstk=0; a->ban=(a->gx+16)>>4; a->bant=90; a->gx=p->x; }
  a->lx=p->x; a->ly=p->y; a->lw=g->W;
}
/* game_loop calls this every demo frame before the players move */
void demo_ai(struct game *g){
  int lead=0;
  struct player *p0=&g->p[0];
  if(p0->on==0) lead=1; else { if(p0->wi) lead=1; if(p0->dt) lead=1; }
  if(lead){ struct player *p1=&g->p[1]; if(p1->on==0) lead=0; else { if(p1->wi) lead=0; if(p1->dt) lead=0; } }
  ai_player(g,0,lead==0);
  ai_player(g,1,lead==1);
  g->dcn++;
}
/* demo start (main28.c demo_init): fixed random state, AI state */
void demo_ai_init(struct game *g){
  *(volatile u16*)0xFF0040=0x1D2C;   /* the game's random state: the same enemies every cycle */
  struct ai *a=g->dai;
  for(int i=0;i<2;i++,a++){
    volatile u8 *z=(volatile u8*)a; for(int k=0;k<(int)sizeof(struct ai);k++) z[k]=0;
    a->seed=0x3A51; if(i) a->seed=0x6C0D;
    a->tgt=-1; a->dang=-1; a->ban=-1; a->ign=-1; a->itx=-1000; a->side=1; a->gx=56; if(i) a->gx=116;
    a->sch=130L<<4; a->gcd=200; if(i) a->gcd=120;
  }
}
