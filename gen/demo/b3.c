/* b3.c - enemy logic, included by main28.c after hurt().
   Compiler rules that apply here (clang -O0 m68k): no && or || in conditions, no small static const tables, no variable index into a local array. */
#define SZ24 0x0E00
#define SZ16 0x0500
extern int kt_e_a(struct game *g,int px,int py);
extern const u16 gpose_t[], gpose_l[], zpose_t[], zpose_l[];

/* ---------- geometry helpers ---------- */
/* kill-test box rule ($a6bc): x hit if px>=tx ? tx+23>=px : px+12>=tx; y likewise with 19 / 12 */
static int ov(int px,int py,int tx,int ty){
  int hx; if(px>=tx) hx=(tx+23>=px); else hx=(px+12>=tx);
  if(hx==0) return 0;
  int hy; if(py>=ty) hy=(ty+19>=py); else hy=(py+12>=ty);
  return hy;
}
/* reveal box for mines and rocket triggers ($c75e with $2525 = 37) */
static int near37(int px,int py,int mx,int my){
  int hx; if(px>=mx) hx=(mx+37>=px); else hx=(px+37>=mx);
  if(hx==0) return 0;
  int hy; if(py>=my) hy=(my+37>=py); else hy=(py+37>=my);
  return hy;
}
/* aim helper $a154: one of the players at random (the other if it is missing); each axis +-4 or 0; both 0 -> down */
static void aim(struct game *g,int ox,int oy,int *pdx,int *pdy){
  int r=rnd()&1; struct player *t=&g->p[r];
  if(t->on==0) t=&g->p[1-r];
  int dx=0, dy=0;
  if(t->x-16>ox) dx=4; else { if(t->x+16<ox) dx=-4; }
  if(t->y-16>oy) dy=4; else { if(t->y+16<oy) dy=-4; }
  if(dx==0) if(dy==0) dy=4;
  *pdx=dx; *pdy=dy;
}
static int eb_free(struct game *g){ struct ebul *b=g->eb; for(int j=0;j<MAXEB;j++,b++) if(b->on==0) return j; return -1; }
/* one enemy shot: on 1 plain bullet, 2 bazooka shell, 3 boss shell, 4/5 rockets (latch 0 / 1), 6 gate-gun shell, 7 soldier grenade */
static void eb_fire(struct game *g,int on,int x,int y,int dx,int dy,int rg,int tile){
  int j=eb_free(g); if(j<0) return;
  struct ebul *b=&g->eb[j]; b->on=on; b->x=x; b->y=y; b->dx=dx; g->ebdy[j]=dy; b->rg=rg; g->ebt[j]=tile;
  g->ebin[j]=0;
  if(on==1){ int bc; int at=terrain(g,x+3,y+3,&bc); if((at&9)==1) g->ebin[j]=2; }   /* fired from inside solid ground (a soldier standing on a wall): the shot leaves its own wall, then walls stop it as usual */
  if(on==1) SND(0);   /* gun shot */
  if(on==2) SND(1);   /* cannon (bazooka, boss, gate gun) */
  if(on==3) SND(1);
  if(on==6) SND(1);
}
/* rocket ($bfee): lands exactly on (tx,ty), range = ty & ~3; from the left of the target if it is in the left part of the screen */
static void rocket(struct game *g,int latch,int tx,int ty){
  int rg=ty&0xfffc; if(rg<4) rg=4;
  if(tx<96) eb_fire(g,4+latch,tx+rg,0,-4,4,rg,S_RK0);
  else eb_fire(g,4+latch,tx-rg,0,4,4,rg,S_RK1);
}

/* ---------- big blast ($1127e): 8 pieces fly outward 8 px per tick for 6 ticks; requests during a blast are queued ---------- */
static void blast_req(struct game *g,int x,int y){
  SND(6);   /* big blast */
  struct wo *w=&g->wo[WO_BL];
  if(w->on==0){ w->on=1; w->x=x; w->y=y; w->a=0; return; }
  struct wo *q=&g->wo[WO_BQ];
  for(int k=0;k<4;k++,q++) if(q->on==0){ q->on=1; q->x=x; q->y=y; return; }
}
static int bb_dx(int i){ if(i==0) return -1; if(i==2) return 1; if(i==3) return -1; if(i==4) return 1; if(i==5) return -1; if(i==7) return 1; return 0; }
static int bb_dy(int i){ if(i<3) return -1; if(i>4) return 1; return 0; }
static void hit_player(struct game *g,struct player *p){
  if(p->on==0) return;
  if(p->intank){ if(p->burn==0){ p->burn=70; p->bx=p->x; p->by=p->y; } }
  else { if(p->inv==0) p->inv=-1; }
}
static void gate_open(struct game *g){
  g->gck=2;
  for(int k=0;k<8;k++){ struct wo *w=&g->wo[WO_GATE+5+k]; w->a=9+k; w->b=-1; }
  g->wo[WO_GATE+13].on=0;
}
/* kill test of one 16x16 explosion piece at (px,py) ($a6bc) against records 0-31 and the players; returns the number of overlapped records.
   by = the player whose explosion it is (never hurt by it), 0 for enemy explosions and blasts */
static int kt(struct game *g,int px,int py,struct player *by){
  int n=0;
  n+=kt_e_a(g,px,py);
  struct tank *t=g->tk;
  for(int k=0;k<MAXT;k++,t++){ if(t->on) if(ov(px,py,t->x,t->y)){ t->on=0; blast_req(g,t->x+8,t->y+3); n++; } }
  struct etank *q=g->et;
  for(int k=0;k<MAXET;k++,q++){
    if(q->on){
      int h=ov(px,py,q->x,q->y); if(h==0) h=ov(px,py,q->x+4,q->y+8);
      if(h){ q->on=0; blast_req(g,q->x+8,q->y+3); n++; }
    }
  }
  int hbok=1; if(g->hbk==2) if(by==0) hbok=0;   /* the heli is marked by every explosion (its first blast kills the other half); only the boss's damage ($a7a6 -> $e45c) needs a PLAYER's explosion */
  if(g->hbk) if(hbok){ struct wo *w=g->wo; for(int i=0;i<5;i++,w++){ if(w->on) if(ov(px,py,w->x,w->y)){ w->c=1; n++; } } }   
  if(g->gck==1){ struct wo *w=&g->wo[WO_GATE+5]; for(int k=0;k<9;k++,w++){ w->c=0; if(w->on) if(ov(px,py,w->x,w->y)) n++; } }   /* $a6bc: the statue pieces are records 5-13: +100 per overlapped piece, and their touch marks are cleared */
  if(g->gck==1) if(by){ for(int k=1;k<8;k+=3){ struct wo *w=&g->wo[WO_GATE+5+k]; if(w->on) if(ov(px,py,w->x,w->y)){ gate_open(g); break; } } }
  struct player *p=g->p;
  for(int i=0;i<2;i++,p++){ if(p==by) continue; if(p->on) if(ov(px,py,p->x,p->y)) hit_player(g,p); }
  return n;
}
/* grenade / tank-shell explosion of one player: the kill test runs once, +100 per (piece, record) overlap */
static void explode(struct game *g,struct player *p,int x,int y){
  p->ex.on=1; p->ex.x=x; p->ex.y=y; p->ex.t=0;
  SND(5);   /* small explosion */
  int n=0;
  n+=kt(g,x-8,y-8,p); n+=kt(g,x+8,y-8,p); n+=kt(g,x-8,y+8,p); n+=kt(g,x+8,y+8,p);
  for(int i=0;i<n;i++) p->score+=100;
}
static void blast_update(struct game *g){
  struct wo *w=&g->wo[WO_BL];
  if(w->on==0) return;
  w->a++;
  if(w->a>6){
    w->on=0;
    struct wo *q=&g->wo[WO_BQ];
    for(int k=0;k<4;k++,q++) if(q->on){ q->on=0; w->on=1; w->x=q->x; w->y=q->y; w->a=0; break; }
    return;
  }
  int d=w->a*8;
  for(int i=0;i<4;i++) kt(g,w->x+bb_dx(i)*d,w->y+bb_dy(i)*d,0);
}
/* port change (frame timing): the kill tests of pieces 4-7 run one frame later, in the lighter 30 Hz tick frame (the second-half frame was the heavy one) */
static void blast_update2(struct game *g){
  struct wo *w=&g->wo[WO_BL];
  if(w->on==0) return;
  if(w->a<1) return;
  if(w->a>6) return;
  int d=w->a*8;
  for(int i=4;i<8;i++) kt(g,w->x+bb_dx(i)*d,w->y+bb_dy(i)*d,0);
}
/* ---------- wall-object explosion ($11764 -> $11394): two groups of 4 explosion pieces (16x16, 4 frames) at opposite corners of the destroyed object,
   8 ticks, every tick the kill test runs on all 8 pieces; at the end two random pickups drop and a big blast starts at the object's centre.
   Queue of 3 (one is shown at a time: the frame lives in the streamed slot S_WEXP). ---------- */
static void wexp_start(struct game *g,const u16 *w){
  SND(11);   /* long explosion */
  for(int i=0;i<3;i++){ struct wo *q=&g->wx[i]; if(q->on==0){ q->on=1; q->x=w[1]*16; q->y=208-16*(w[0]+w[2]-1); q->a=-1; q->b=w[2]; q->c=w[3]; return; } }
}
static struct wo *wexp_cur(struct game *g){
  for(int i=0;i<3;i++) if(g->wx[i].on) if(g->wx[i].a>=0) return &g->wx[i];
  for(int i=0;i<3;i++) if(g->wx[i].on){ g->wx[i].a=0; g->wxf=-1; return &g->wx[i]; }
  return 0;
}
static void wdrop(struct game *g,int x,int y){ int k=rnd()&3; if(g->it[k].on==0){ g->it[k].on=1; g->it[k].x=x; g->it[k].y=y; } }
static void wexp_update(struct game *g){
  struct wo *w=wexp_cur(g);
  if(w==0) return;
  int sy=(int)g->W+w->y; int x2=w->x+16*(w->c-1); int y2=sy+16*(w->b-1);
  kt(g,w->x,sy,0); kt(g,w->x+16,sy,0); kt(g,w->x,sy+16,0); kt(g,w->x+16,sy+16,0);
  w->a++;
  if(w->a>=8){
    w->on=0;
    wdrop(g,w->x+16,sy+16); wdrop(g,x2,y2);
    blast_req(g,w->x+8*w->c,sy+8*w->b);
  }
}
/* port change (frame timing): the second group is kill-tested in the lighter tick frame */
static void wexp_update2(struct game *g){
  struct wo *w=wexp_cur(g);
  if(w==0) return;
  if(w->a<1) return;
  int sy=(int)g->W+w->y; int x2=w->x+16*(w->c-1); int y2=sy+16*(w->b-1);
  kt(g,x2,y2,0); kt(g,x2+16,y2,0); kt(g,x2,y2+16,0); kt(g,x2+16,y2+16,0);
}
/* ---------- enemy explosion ($a222): 4 pieces, 4 frames, kill test on ticks 2-4; kinds 2-5 then start a big blast ---------- */
static void ex_start(struct game *g,int x,int y,int kind){
  struct wo *w=&g->wo[WO_EX];
  if(w->on){ if(w->c==4) g->latch[0]=0; if(w->c==5) g->latch[1]=0; }
  w->on=1; w->x=x; w->y=y; w->a=-1; w->b=-2; w->c=kind;
}
static void ex_update(struct game *g){
  struct wo *w=&g->wo[WO_EX];
  if(w->on==0) return;
  w->a++;
  if(w->a>=4){
    w->on=0;
    if(w->c==4) g->latch[0]=0;
    if(w->c==5) g->latch[1]=0;
    if(w->c>=3) if(w->c<=5) blast_req(g,w->x,w->y);
    return;
  }
  if(w->a>=1){ kt(g,w->x-8,w->y-8,0); kt(g,w->x+8,w->y-8,0); }
}
/* port change (frame timing): the lower two pieces are kill-tested one frame later, in the lighter tick frame */
static void ex_update2(struct game *g){
  struct wo *w=&g->wo[WO_EX];
  if(w->on==0) return;
  if(w->a<1) return;
  if(w->a>=4) return;
  kt(g,w->x-8,w->y+8,0); kt(g,w->x+8,w->y+8,0);
}
/* soldier grenade frame by range left (the arc: grows, then shrinks) */
static int gren_tile(int r){
  if(r<=12) return S_EG0; if(r<=20) return S_EG1; if(r<=24) return S_EG2; if(r<=28) return S_EG5;
  if(r<=32) return S_EG4; if(r<=36) return S_EG3; if(r<=40) return S_EG2; if(r<=52) return S_EG1;
  return S_EG0;
}
/* enemy shots ($a2ea): 4 px per tick; kind 1 hits a player in flight (6x6 box vs 24x20); the others fly their whole range and explode */
static void shots_tick(struct game *g){
  struct ebul *eb=g->eb;
  for(int j=0;j<MAXEB;j++,eb++){
    if(eb->on==0){ g->ebin[j]=0; continue; }
    int k=eb->on;
    eb->y += g->ebdy[j]; eb->x += eb->dx;
    eb->rg -= 4;
    if(k==7) g->ebt[j]=gren_tile(eb->rg);
    if(eb->rg<=0){ eb->on=0; if(k>=2) ex_start(g,eb->x,eb->y,k); continue; }
    if(k!=4) if(k!=5){
      if(eb->x<-16){ eb->on=0; continue; } if(eb->x>208){ eb->on=0; continue; }
      if(eb->y>232){ eb->on=0; continue; } if(eb->y<-16){ eb->on=0; continue; }
    }
    if(k==1){
      /* port addition (the Amiga original has no terrain check): scenery such as boulders stops normal enemy bullets; bunker walls (attr 8) do not, so turret shots are not eaten by their own bunker */
      /* the side guns (range 112, shots start inside the fortress wall) are exempt for their first 52 px */
      if(eb->rg<=60){ int bc; int at=terrain(g,eb->x+3,eb->y+3,&bc); if((at&9)==1){ if(g->ebin[j]==0){ eb->on=0; continue; } } }   /* ebin: shot fired from a wall (see eb_fire / gun_tick): it flies over walls for its whole short range */
      struct player *p=g->p;
      for(int pi=0;pi<2;pi++,p++){
        if(p->on==0) continue; if(p->intank) continue; if(p->inv) continue;
        int hx; if(p->x<eb->x) hx=(p->x+23>=eb->x); else hx=(eb->x+6>=p->x);
        if(hx==0) continue;
        int hy; if(p->y<eb->y) hy=(p->y+19>=eb->y); else hy=(eb->y+6>=p->y);
        if(hy==0) continue;
        eb->on=0; hurt(p); break;
      }
    }
  }
}

/* ---------- soldiers placed by the script / random spawns ---------- */
static void place(struct game *g,int idx,int on,int x,int y,int dir,int md,int steps,int ammo){
  struct enemy *ne=&g->e[idx];
  if(g->rec==0) if(g->sgp>=0){   /* port change: a soldier starts completely above the screen (24 px = torso + legs) and walks in; a walker gets the extra steps so that it ends where it always did. Recorded demos keep the old spawn. */
    if(y>-24){ int n=(y+25)>>1; int ny=y-n-n; int ok=1; int cell;
      for(int fy=ny+23; fy<y+23; fy+=4) if(terrain(g,x+16,fy,&cell)&1){ ok=0; break; }   /* the walk-in path must be clear (a blocked step would leave the soldier stuck above the screen); otherwise it appears where it always did */
      if(ok){ y=ny; if(steps>0) steps+=n; } }
  }
  ne->on=on; ne->x=x; ne->y=y+g->sgp; ne->fr=S_BW1; ne->lg=S_BL1; ne->t=0; ne->shoot=0; ne->wet=0; ne->sp=0;
  ne->steps=steps; ne->ammo=ammo; ne->dir=dir; ne->md=md;
}
static void spawn_rand(struct game *g,int idx,int on,int x,int y){
  int r=rnd()&3; int dir=0; if(r==1) dir=1; if(r==2) dir=2;
  place(g,idx,on,x,y,dir,0,30,rnd()&3);
}
static int form_dir(int typ,int i){
  if(typ==7){ if(i<2) return 1; if(i>=4) return 2; return 0; }
  if(typ==9){ if(i<2) return 1; if(i>=4) return 2; return 0; }
  if(typ==10) return 1;
  if(typ==11) return 2;
  if(typ==14){ if(i<3) return 2; return 1; }
  if(typ==15){ if(i<3) return 2; return 1; }
  return 0;
}
static int form_mode(int typ){ if(typ==7) return 1; if(typ==8) return 1; if(typ==15) return 1; return 0; }
/* formation types 6-16 ($ea34/$ec22): six soldiers into records 5-10 (busy ones skipped) */
static int formation(struct game *g,int typ,int sx,int chk){
  if(g->gck) return 1;
  int L=0; if(chk==0) if(g->rec==0) if(g->sgp<0) if(typ!=12) L=-g->sgp;   /* spawned L px early: the soldier walks in unseen and is at its scripted place when the record's time comes */
  for(int i=0;i<6;i++){
    struct enemy *e=&g->e[5+i];
    if(chk==0) if(e->on) continue;
    int x=sx+20*i; if(typ==12) if(i>=3) x+=64;
    int y=-5; int dir=form_dir(typ,i); int steps=30; if(i==2) steps=40; if(i==3) steps=40;
    int ammo=0; if(chk==0) ammo=rnd()&3; if(typ==12) ammo=255;
    if(typ==16){
      if(i==0){ x=81; y=-10; } if(i==1){ x=101; y=-10; } if(i==2){ x=87; y=-5; }
      if(i==3){ x=107; y=-5; } if(i==4){ x=83; y=0; } if(i==5){ x=103; y=0; }
      dir=0;
    }
    if(chk){   /* is the unseen walk-in clear? (feet probe every 4 px from the early start to the scripted start; a blocked step would leave the soldier stuck above the screen) */
      int cell; int l=-g->sgp; if(l<=0) continue;
      for(int fy=y-l-l+23; fy<=y-l+23; fy+=4) if(terrain(g,x+16,fy,&cell)&1) return 0;
      continue;
    }
    if(L>0){ y-=L; steps+=L>>1; }
    place(g,5+i,1,x,y,dir,form_mode(typ),steps,ammo);
  }
  return 1;
}
/* gunners (type 5: records 3-4) and bazooka soldiers (type 3: records 0-2): stationary; X advances only after a placement */
static void stationary(struct game *g,int first,int n,int on,int sx,int cnt,int spc,int dy){
  int placed=0;
  for(int k=first;k<first+n;k++){
    if(placed>=cnt) break;
    if(g->e[k].on) continue;
    place(g,k,on,sx+placed*spc,-14+dy,0,0,0,0);
    g->e[k].fr=S_BST; g->e[k].lg=S_BLS;
    placed++;
  }
}
static void wo_new(struct game *g,int i,int x,int y,int a){
  struct wo *w=&g->wo[i]; w->x=x; w->y=y+g->sgp; w->on=1; w->a=a; w->b=-1; w->c=0;
}
static void heli_spawn(struct game *g,int sx){
  for(int k=0;k<MAXET;k++) g->et[k].on=0;
  g->hbk=1; g->hbc=0;
  wo_new(g,0,sx,-30,0); wo_new(g,1,sx+32,-30,3); wo_new(g,2,sx+16,18,6); wo_new(g,3,sx,-6,9); wo_new(g,4,sx+32,-6,12);
}
static void boss_spawn(struct game *g){
  for(int k=0;k<MAXET;k++) g->et[k].on=0;
  g->hbk=2; g->hbc=0; g->hbdir=1; g->hbcnt=0; g->hbhp=6;
  wo_new(g,0,64,-48,15); wo_new(g,1,96,-48,16); wo_new(g,2,64,-24,17); wo_new(g,3,96,-24,18); wo_new(g,4,79,-32,19);
}
static void wo_spawn_free(struct game *g,int first,int n,int sx){
  for(int k=first;k<first+n;k++) if(g->wo[k].on==0){ wo_new(g,k,sx,-14,0); return; }
}
/* type 25 gate (records 5-13, 3x3 pieces) and type 24 colonel (records 0-11, 4 rows of 3): piece of record r is wo[WO_GATE+r] and streams into end slot r */
static void gate_spawn(struct game *g){
  for(int i=5;i<14;i++) g->e[i].on=0;
  g->gck=1;
  for(int k=0;k<9;k++) wo_new(g,WO_GATE+5+k,64+32*(k%3),-72+24*(k/3),k);
}
static void colonel_spawn(struct game *g){
  for(int i=0;i<MAXE;i++) g->e[i].on=0;
  g->gck=3;
  for(int k=0;k<12;k++) wo_new(g,WO_GATE+k,64+32*(k%3),-100+24*(k/3),17+k);
}
/* port change: the two gunners of record 13670 stood just behind the top edge of a wall (feet 5 px over its roof). They are placed 8 px lower, on the roof; their time is delayed so that they still scroll in from above */
static int gun_dy(int recw){ if(recw==13670) return 8; return 0; }
/* the spawn script ($e2d0) */
static void spawn_script(struct game *g){
  while(g->sp < N_SPAWN){
    int lst=spawn_tab[g->sp*5+4];
    int look=0; if(lst==3) look=12; if(lst==5) look=12+gun_dy(spawn_tab[g->sp*5]); if(lst>=17) if(lst<=20) look=12; if(lst==12) look=12;   /* (formation 12, the soldiers on the gate wall, is placed 12 px early too, so they scroll in with the wall instead of popping in at y -5) port addition: stationary soldiers and wall guns are placed 12 px early, 12 px higher, so they scroll in whole instead of showing their legs / turret all at once (the Amiga's shorter view hid this) */
    if(g->rec==0) if(lst>=252) look=12;   /* the no-random-spawn switches (control records) must not hold back a formation behind them */
    if(g->rec==0) if(lst>=6) if(lst<=16) if(lst!=12) if(lst!=13){   /* port change: walking formations are triggered 12 px early (and start 24 px higher, with 6 extra steps) so they walk onto the screen; the same place and time as the original from the record's moment on. Only if the unseen walk is clear of terrain, else the old late pop-in. */
      int Lk=(int)(spawn_tab[g->sp*5]-g->W);
      if(g->sp==0) g->ebk=-1;
      if(Lk>0) if(Lk<=12) if(g->ebk!=g->sp){ g->sgp=-Lk; if(formation(g,lst,spawn_tab[g->sp*5+1]-64,1)) look=12; else g->ebk=g->sp; g->sgp=0; }   /* decided once per record (a later, shorter check would pop in partly) */
    }
    if(g->W+look < spawn_tab[g->sp*5]) break;
    if(g->W < spawn_tab[g->sp*5]) if(look==0) break;
    g->sgp=(int)(g->W-spawn_tab[g->sp*5]);   /* catch-up: a record whose time has already passed (a record whose time has passed, e.g. after a warp) */
    if(g->sgp>400) g->sgp=400;
    int sx=spawn_tab[g->sp*5+1]-64,   /* script X is the original's record X: playfield x + 64 */
        cnt=spawn_tab[g->sp*5+2], spc=spawn_tab[g->sp*5+3], styp=spawn_tab[g->sp*5+4];
    g->sp++;
    if(styp>=252){ if(styp==252) g->noblue=1; if(styp==253) g->noblue=0; if(styp==254) g->nored=1; if(styp==255) g->nored=0; continue; }
    if(styp==1){
      for(int n=0;n<cnt;n++){
        if(n>=3) break;
        int used=0; for(int i=0;i<2;i++){ if(g->p[i].intank) used|=1<<(g->p[i].intank-1); }
        for(int k=0;k<MAXT;k++){ if(g->tk[k].on==0){ if(bit_is(used,k)==0){ g->tk[k].on=1; g->tk[k].fl=64; g->tk[k].x=sx+n*spc; if(g->tk[k].x>176) g->tk[k].x=176; if(g->tk[k].x<0) g->tk[k].x=0; g->tk[k].y=-14+g->sgp; break; } } }
      }
      continue;
    }
    int etk=0; if(styp==2) etk=1; if(styp==21) etk=1; if(styp==22) etk=1; if(styp==23) etk=1;
    if(etk){
      if(g->hbk) continue;
      int ev=0; if(styp==21) ev=1; if(styp==22) ev=2; if(styp==23) ev=3;
      for(int n=0;n<cnt;n++){
        if(n>=3) break;
        for(int k=0;k<MAXET;k++){ if(g->et[k].on==0){ struct etank *q=&g->et[k]; q->on=1; q->var=ev; q->x=sx+n*spc; if(q->x>176) q->x=176; q->y=-14+g->sgp; q->cnt=0; q->dir=1; q->hp=4; q->ft=0; break; } }
      }
      continue;
    }
    if(styp==3){ stationary(g,0,3,10,sx,cnt,spc,0); continue; }
    if(styp==5){ stationary(g,3,2,9,sx,cnt,spc,gun_dy(spawn_tab[(g->sp-1)*5])); continue; }
    if(styp>=6) if(styp<=16){ if(styp!=13) formation(g,styp,sx,0); continue; }
    if(styp==4){ heli_spawn(g,sx); continue; }
    if(styp==17){ wo_spawn_free(g,WO_TUR,2,sx); continue; }
    if(styp==18){ wo_spawn_free(g,WO_HM,2,sx); continue; }
    if(styp==19){ wo_spawn_free(g,WO_CM,2,sx); continue; }
    if(styp==20){ wo_spawn_free(g,WO_RT,2,sx); continue; }
    if(styp==30){ boss_spawn(g); continue; }
    if(styp==25){ gate_spawn(g); continue; }
    if(styp==24){ colonel_spawn(g); continue; }
  }
  g->sgp=0;
}

/* ---------- gunners and bazooka soldiers ($9f12 / $9f44) ---------- */
static void gun_tick(struct game *g){
  struct enemy *e=g->e;
  /* port change (frame timing): each gunner / bazooka soldier is processed every other tick (aim, pose, shooting chance doubled), five of them cost over 50 raster lines per tick */
  for(int i=0;i<5;i++,e++){
    if(e->on<9) continue;
    if(e->shoot) continue;
    if(((g->tick+i)&1)!=0) continue;
    e->t++;
    if(e->y>232){ e->on=0; continue; }
    int dx, dy; aim(g,e->x,e->y,&dx,&dy);
    int baz=0; if(i<3) baz=1;
    if(baz) if(dx!=0) if(dy!=0) dx=0;
    int kx=1; if(dx>0) kx=2; if(dx<0) kx=0;
    int ky=1; if(dy>0) ky=2; if(dy<0) ky=0;
    int pk=ky*3+kx;
    if(baz){ e->fr=zpose_t[pk]; e->lg=zpose_l[pk]; } else { e->fr=gpose_t[pk]; e->lg=gpose_l[pk]; }
    if((rnd()&7)!=0) continue;
    if(eb_free(g)<0) continue;
    if(baz){
      if((rnd()&3)!=0) continue;
      int sx=e->x+4, sy=e->y+8, rg=100;
      if(dy<0){ sx=e->x+12; rg=60; }
      if(dy>0) rg=60;
      if(dy==0) sy=e->y-7;
      eb_fire(g,2,sx,sy,dx,dy,rg,S_TS2);
    } else { int on=0; if(g->demo==0) on=1; if(g->rec!=0) on=1;
      if(on){ int fc; int ft=terrain(g,e->x+16,e->y+23,&fc);   /* a gunner standing on / in a wall (his feet cell is solid): his shot leaves that wall (see ebin) */
        int jj=eb_free(g); eb_fire(g,1,e->x+4,e->y+8,dx,dy,60,S_PB0); if(jj>=0) if((ft&9)==1) g->ebin[jj]=2; } }   /* your own recording / SRAM demo: bullets on */   /* attract demo (arcade): the gunners' bullets are off; shells, turrets, tanks, grenades and gates still fire */
  }
}

/* ---------- helicopter (1) and boss (2) in wo[0..4] ---------- */
static void heli_tick(struct game *g){
  struct wo *w=g->wo;
  int ha=w[0].c; if(w[1].c) ha=1; if(w[2].c) ha=1;
  int hb=w[3].c; if(w[4].c) hb=1;
  if(ha){ if(w[0].on){ blast_req(g,w[0].x+8,w[0].y+3); w[0].on=0; w[1].on=0; w[2].on=0; } }
  if(hb){ if(w[3].on){ blast_req(g,w[3].x+8,w[3].y+3); w[3].on=0; w[4].on=0; } }
  for(int i=0;i<5;i++) w[i].c=0;
  if(w[1].on==0){ for(int i=0;i<5;i++) w[i].on=0; g->hbk=0; return; }
  g->hbc++; if(g->hbc>=6) g->hbc=0;
  int rf=g->hbc>>1;
  for(int i=0;i<5;i++){
    if(w[i].on==0) continue;
    w[i].y+=2;
    if(w[i].y>232){ w[i].on=0; continue; }
    w[i].a=i*3+rf;
  }
  if(w[1].on==0){ for(int i=0;i<5;i++) w[i].on=0; g->hbk=0; return; }
  if(eb_free(g)>=0) if((rnd()&3)==0){ int d=rnd()&7; eb_fire(g,1,w[1].x+16,w[1].y,dir_dx(d)*4,dir_dy(d)*4,60,S_PB0); }
}
/* boss turret: frame index (0 down, 1 up, 2 right, 3 down-right, 4 up-right, 5 left, 6 down-left, 7 up-left) and offset from the hull */
static void boss_pose(int dx,int dy,int *k,int *ox,int *oy){
  if(dx==0){ if(dy>0){ *k=0; *ox=15; *oy=16; } else { *k=1; *ox=15; *oy=8; } return; }
  if(dx>0){
    if(dy==0){ *k=2; *ox=16; *oy=16; } else { if(dy>0){ *k=3; *ox=13; *oy=15; } else { *k=4; *ox=13; *oy=12; } }
    return;
  }
  if(dy==0){ *k=5; *ox=6; *oy=16; } else { if(dy>0){ *k=6; *ox=11; *oy=15; } else { *k=7; *ox=11; *oy=13; } }
}
static void boss_tick(struct game *g){
  struct wo *w=g->wo;
  int hit=0; for(int i=0;i<5;i++){ if(w[i].c) hit=1; w[i].c=0; }
  if(hit){
    g->hbhp--;
    if(g->hbhp<=0){
      blast_req(g,w[0].x+8,w[0].y+3); blast_req(g,w[3].x+8,w[3].y+3);
      for(int i=0;i<5;i++) w[i].on=0;
      g->hbk=0; return;
    }
  }
  int dy2=2; if(g->hbdir<0) dy2=-2;
  for(int i=0;i<5;i++) w[i].y+=dy2;
  g->hbcnt++; if(g->hbcnt>=50){ g->hbcnt=0; g->hbdir=-g->hbdir; }
  if(w[0].y>=200){ for(int i=0;i<5;i++) w[i].on=0; g->hbk=0; return; }
  if(eb_free(g)<0) return;
  int dx, dy; aim(g,w[4].x,w[4].y,&dx,&dy);
  int k, ox, oy; boss_pose(dx,dy,&k,&ox,&oy);
  w[4].x=w[0].x+ox; w[4].y=w[0].y+oy; w[4].a=19+k;
  if((rnd()&63)==0){
    eb_fire(g,3,w[4].x+4,w[4].y+8,dx,dy,72,S_TS1);
    g->hbdir=-g->hbdir; g->hbcnt=50-g->hbcnt;
  }
}
/* ---------- gun turrets ($9dce) ---------- */
static void turret_one(struct game *g,struct wo *w){
  if(w->on==0) return;
  if(w->y>232){ w->on=0; return; }
  if(w->y>=0) if(w->y<=200){
    int tc; terrain(g,w->x+8,w->y+8,&tc);
    /* the cell under the turret reads -1 once its bunker (wall object) has been blown up: the turret goes with it */
    if(tc<0){ w->on=0; return; }
    int fk=fort_at(tc>>4,tc&15);
    if(fk>=0){ int fm=g->fdes; if(bit_is(fm,fk)){ w->on=0; return; } }
  }
  if(eb_free(g)<0) return;
  int dx, dy; aim(g,w->x,w->y,&dx,&dy);
  w->a=0; if(dx>0) w->a=1; if(dx<0) w->a=2;
  if((rnd()&31)==0) eb_fire(g,1,w->x+4,w->y-8,dx,4,60,S_PB0);
}
static void turret_tick(struct game *g){
  turret_one(g,&g->wo[WO_TUR]);
  turret_one(g,&g->wo[WO_TUR+1]);
}
/* ---------- mines and rocket triggers ($be7e, $9b96, $beec) ---------- */
static int is_cm(int idx){ if(idx>=WO_CM) if(idx<WO_RT) return 1; return 0; }
static void mine_tick(struct game *g){
  struct wo *w=&g->wo[WO_HM];
  for(int i=0;i<6;i++,w++){
    if(w->on==0) continue;
    if(w->y>232){ w->on=0; continue; }
    int idx=WO_HM+i;
    w->a=0;
    struct player *p=g->p;
    for(int pi=0;pi<2;pi++,p++){ if(p->on) if(near37(p->x,p->y,w->x,w->y)) w->a=1; }
    if(w->a) if((g->tick&3)==0) SND(9);   /* mine / rocket trigger revealed */
    if(is_cm(idx)){
      if((rnd()&7)==0){
        int dx, dy; aim(g,w->x,w->y,&dx,&dy);
        int cell; int at=terrain(g,w->x+8+dx,w->y+8+dy,&cell);
        /* port change: crawling mines stay in the water (water bits 2 / 4) instead of chasing over land */
        if((at&1)==0) if((at&4)!=0){ w->x+=dx; w->y+=dy; }
      }
    }
    p=g->p;
    for(int pi=0;pi<2;pi++,p++){
      if(p->on==0) continue;
      if(ov(w->x,w->y,p->x,p->y)==0) continue;
      if(idx<WO_RT){ w->on=0; blast_req(g,w->x,w->y); break; }
      int l=idx-WO_RT;
      if(g->latch[l]==0) if(eb_free(g)>=0){ g->latch[l]=1; rocket(g,l,w->x,w->y); }
      break;
    }
  }
}
/* anti-camping rockets ($9b6e): 20 s without a scroll step */
static void camp_tick(struct game *g){
  g->camp++; if(g->camp>2000) g->camp=2000;
  if(g->camp>600) if(g->latch[0]==0) if(eb_free(g)>=0){
    g->latch[0]=1; int tx=rnd()&127; int ty=(rnd()&127)+64; rocket(g,0,tx,ty);
  }
}
static int gate_gun_dead(struct game *g,int x,int y){
  int cell; terrain(g,x+8,y+8,&cell);
  if(cell<0) return 0;
  if(RAWRAM[(cell>>4)*13+(cell&15)]==0x0d) return 1;
  return 0;
}
static void gate_tick(struct game *g){
  if(g->gck==1){   /* $b63e: the statue's pieces are enemy records 5-13 for the contact test (box x +-23, y +-19): a player on foot who touches one dies, +100 once per piece (mark in w->c until the next player explosion); a tank is not hurt */
    struct player *p=g->p;
    for(int i=0;i<2;i++,p++){
      if(p->on==0) continue;
      struct wo *w=&g->wo[WO_GATE+5];
      for(int k=0;k<9;k++,w++){
        if(w->on==0) continue; if(w->c) continue;
        if(iabs(w->x-p->x)>23) continue; if(iabs(w->y-p->y)>19) continue;
        w->c=1; p->score+=100;
        if(p->intank==0) if(p->inv==0) p->inv=-1;
      }
    }
  }
  if(g->gck==1){
    int gy=g->wo[WO_GATE+5].y+32;
    for(int k=0;k<4;k++){
      int gx=0; if(k==1) gx=32; if(k==2) gx=144; if(k==3) gx=176;
      if((rnd()&15)!=0) continue;
      if(eb_free(g)<0) continue;
      if(gate_gun_dead(g,gx,gy)) continue;
      int dx, dy; aim(g,gx,gy,&dx,&dy);
      eb_fire(g,6,gx+4,gy+8,dx,dy,60,S_TS0);
    }
  }
  if(g->gck==3){   /* the colonel waves: every 2 ticks the frame table alternates */
    struct wo *cw=&g->wo[WO_GATE]; cw->c++; int alt=(cw->c>>1)&1;   /* $93e8: every 2 ticks the table switches between $13964 [0..11] and $13970 [0,1,2,3,12..18,11] (hands and his left foot); the arm frames come from the Flashtro disk (gen_data.py) */
    for(int k=0;k<12;k++){
      int f=k; if(alt){ if(k>=4) if(k<=10) f=k+8; }
      g->wo[WO_GATE+k].a=17+f;
    }
  }
}
/* side guns near the fortress ($e542): player height H = W + y - 208 inside a trigger window */
static void sgun_tick(struct game *g){
  { long w0=g->W; if(w0<11400) return; if(w0>12200) return; }   /* the side guns only act near the fortress (trigger windows 11658..11926) */
  struct player *p=g->p;
  for(int pi=0;pi<2;pi++,p++){
    if(p->on==0) continue;
    long wr=g->W; long h=wr+p->y-208;
    for(int i=0;i<4;i++){
      long t=11658; long yy=11678; int x=152; int dx=-4;
      if(i==1){ t=11734; yy=11758; x=40; dx=4; }
      if(i==2){ t=11816; yy=11838; x=40; dx=4; }
      if(i==3){ t=11896; yy=11920; }
      if(h<=t) continue; if(h>t+30) continue;
      if((rnd()&7)!=0) continue;
      eb_fire(g,1,x,(int)(wr-yy),dx,0,112,S_PB0);
    }
  }
}
/* the five wall guns ($9330, record 87 = the face rock at wall 2, 88-91 = the four objects in front of the fortress, walls 22-25): while a player is inside the
   trigger box (37 px left, 48 px right, 80 px below, 37 px above the gun) the gun fires a 3-bullet fan (down, down-right, down-left, range 60) every 15 ticks.
   The first gun with a player in its box ends the routine for the tick. A gun stops when its wall object is destroyed. Gun position = record x - 64, y0 + W. */
static void rgun_tick(struct game *g){
  for(int i=0;i<5;i++){
    int gx=60; long y0=-1172; int wi=2;
    if(i==1){ gx=90; y0=-11220; wi=22; }
    if(i==2){ gx=26; y0=-11316; wi=23; }
    if(i==3){ gx=170; y0=-11316; wi=24; }
    if(i==4){ gx=90; y0=-11412; wi=25; }
    if(wall_gone(g,wi)) continue;
    long gy=y0+g->W;
    if(gy<-100) continue;
    if(gy>300) continue;
    for(int pi=1;pi>=0;pi--){
      struct player *p=&g->p[pi];
      if(p->on==0) continue;
      if(p->wi==1) continue;
      if(p->dt) continue;
      int px=p->x; long py=p->y; int miss=0;
      if(gx<px){ if(gx+48<px) miss=1; } else { if(px+37<gx) miss=1; }
      if(gy<py){ if(gy+80<py) miss=1; } else { if(py+37<gy) miss=1; }
      if(miss) continue;
      g->gt[i]--;
      if(g->gt[i]!=0) return;
      g->gt[i]=15;
      eb_fire(g,1,gx,(int)gy,0,4,60,S_PB0);
      eb_fire(g,1,gx,(int)gy,4,4,60,S_PB0);
      eb_fire(g,1,gx,(int)gy,-4,4,60,S_PB0);
      SNDREQ=(SNDREQ&0xFFFE)|(1<<7);   /* wall gun: one sound for the fan, not three shots */
      return;
    }
  }
}
static void b3_tick(struct game *g){
  if(g->gck!=3) gun_tick(g);
  gate_tick(g);
  sgun_tick(g);
  rgun_tick(g);
  if(g->hbk==1) heli_tick(g);
  else { if(g->hbk==2) boss_tick(g); }
  turret_tick(g);
  mine_tick(g);
  camp_tick(g);
}

/* ---------- world sprites for this tick ---------- */
static void xs_add(struct game *g,int x,int y,int sz,int tile){
  if(g->nxs>=MAXXS) return;
  if(y<-32) return; if(y>230) return; if(x<-32) return; if(x>210) return;
  struct xs *q=&g->xs[g->nxs]; q->y=y; q->sz=sz; q->tile=tile; q->x=x; q->hy=0; g->nxs++;
}
static void build_xs(struct game *g){
  g->nxs=0;
  struct wo *w=&g->wo[WO_BL];
  if(w->on){ int d=w->a*8; for(int i=0;i<8;i++) xs_add(g,w->x+bb_dx(i)*d,w->y+bb_dy(i)*d,SZ16,S_BB0+i*4); }
  { struct wo *q=0; for(int i=0;i<3;i++) if(g->wx[i].on) if(g->wx[i].a>=0){ q=&g->wx[i]; break; }
    if(q){ int sy=(int)g->W+q->y; int x2=q->x+16*(q->c-1); int y2=sy+16*(q->b-1);
      xs_add(g,q->x,sy,SZ16,S_WEXP); xs_add(g,q->x+16,sy,SZ16,S_WEXP+4); xs_add(g,q->x,sy+16,SZ16,S_WEXP+8); xs_add(g,q->x+16,sy+16,SZ16,S_WEXP+12);
      xs_add(g,x2,y2,SZ16,S_WEXP); xs_add(g,x2+16,y2,SZ16,S_WEXP+4); xs_add(g,x2,y2+16,SZ16,S_WEXP+8); xs_add(g,x2+16,y2+16,SZ16,S_WEXP+12); } }
  w=&g->wo[WO_EX];
  if(w->on){
    xs_add(g,w->x-8,w->y-8,SZ16,S_EEXP); xs_add(g,w->x+8,w->y-8,SZ16,S_EEXP+4);
    xs_add(g,w->x-8,w->y+8,SZ16,S_EEXP+8); xs_add(g,w->x+8,w->y+8,SZ16,S_EEXP+12);
  }
  w=g->wo;
  if(g->hbk) for(int i=0;i<5;i++,w++) if(w->on){
    int n0=g->nxs; xs_add(g,w->x,w->y,SZ24,S_HB+i*12);
    if(g->nxs>n0) if(g->hwon[i]){ int d=w->y-g->hwy[i]; if(d<=8) if(d>=-8) g->xs[n0].hy=d>>1; }   /* half-step drawing on the tick frame (heli / boss move 2 px per tick) */
  }
  w=&g->wo[WO_GATE];
  if(g->gck) for(int i=0;i<14;i++,w++) if(w->on) xs_add(g,w->x,w->y,SZ24,S_GC+i*12);
  w=&g->wo[WO_TUR];
  for(int i=0;i<2;i++,w++) if(w->on){ int t=S_TUR0; if(w->a==1) t=S_TURP; if(w->a==2) t=S_TURM; xs_add(g,w->x,w->y,SZ24,t); }
  int bl=(g->tick>>1)&1;
  w=&g->wo[WO_HM];
  for(int i=0;i<6;i++,w++){
    if(w->on==0) continue;
    int idx=WO_HM+i; int t;
    if(is_cm(idx)){ t=S_CM0; if(bl) t=S_CM1; }
    else { if(w->a==0) continue; if(idx<WO_CM){ t=S_HM0; if(bl) t=S_HM1; } else { t=S_RT0; if(bl) t=S_RT1; } }
    xs_add(g,w->x,w->y,SZ16,t);
  }
}

/* ending ($e114): text over the playfield, +100000 per player still in the game, 500 frames, then game over */
static void end_put(int col,int row,const char *t){   /* spaces stay transparent, as in the original */
  while(*t){
    if(*t==' '){ VDP_CTRL32=VRAM_W(0xC000+(u32)(row*64+col+1)*2); VDP_DATA=0; }
    else put_char(col,row,*t);
    col++; t++;
  }
}
static void end_text(void){   /* one cell (8 px) lower than before, as in the original; the 9 lines come from the disk (end_txt: NUL-separated strings) */
  const char *s=(const char*)end_txt; int i;
  for(i=0;i<9;i++){
    int col=11, row=7+2*i;
    if(i==0) col=11; if(i==1) col=7; if(i==2) col=10; if(i==3) col=12; if(i==4) col=9;
    if(i==5) col=10; if(i==6) col=9; if(i==7) col=14; if(i==8) col=11;
    end_put(col,row,s);
    while(*s) s++;
    s++;
  }
}
static void end_check(struct game *g){
  if(g->endt!=0) return;
  if(g->W<14976) return;
  g->endt=650;
  for(int i=0;i<2;i++) if(g->p[i].on) g->p[i].score+=100000;
  end_text();
}
