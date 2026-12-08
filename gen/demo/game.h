/* game state shared by main_gameplay.c, sprites.s (through offsets.inc) and the test scripts (through offsets.json).
   gen_offsets.py generates both from this header with offsetof, so field order can change freely. */
#ifndef GAME_H
#define GAME_H
#define MAXB 4
#define MAXE 19   /* original records 0-18: 0-2 bazooka soldiers, 3-4 gunners, 5-10 formation soldiers, 11-13 random blue, 14-18 red */
#define MAXEB 12
#define MAXT 3
#define MAXET 2
#define NWO 33
#define MAXXS 72
#define WO_H   0     /* heli (5 pieces) / boss (4 hull quarters + turret) */
#define WO_GATE 5    /* 5-18: gate / colonel pieces */
#define WO_TUR 19    /* 19-20: gun turrets */
#define WO_HM  21    /* 21-22: hidden mines */
#define WO_CM  23    /* 23-24: crawling mines */
#define WO_RT  25    /* 25-26: rocket triggers */
#define WO_EX  27    /* enemy explosion: a = tick (-1 new), b = frame resident, c = kind of the shot that made it */
#define WO_BL  28    /* current big blast: x,y = centre, a = tick */
#define WO_BQ  29    /* 29-32: queued big blasts */
struct bullet { short x,y; short age; short on; short pyo,pad1,pad2,pad3; };   /* pyo: terrain probe line below y (the shooter's feet line at the shot, $138f6); 16 bytes */   /* on = kind: 1 bullet, 2 F bullet, 3 shell, 4 B shell, 5 F shell, 6 grenade; age = range left */
struct enemy { short x,y,on,fr,lg,shoot,t,dir,steps,ammo,wet,md,sp; };   /* md: 0 advancing (down), 1 retreating (up); sp: shot pose this tick 1 left 2 right 3 down (0 none) */   /* on: 1 script soldier, 2-5 red slots, 6-8 random blue slots; fr = torso tile (32x16), lg = legs tile (32x8, drawn 16 rows lower); shoot = death timer */
struct ebul { short x,y,on,dx,rg; };   /* rg: range left, -4 per tick ($3c = 15 ticks) */
struct tank { short x,y,on,fl; };                     /* parked tank, fl = fuel */
struct etank { short x,y,on,var,cnt,dir,hp,ft; };     /* enemy tank; ft = gun direction */
struct item { short x,y,on,pad; };                    /* pickup; array index = item type 0-7: grenades, bullets, fuel, S, L, K, F, B */
struct expl { short x,y,t,on; };
struct wo { short x,y,on,a,b,c; };                    /* world object (all scroll with the map): heli/boss/gate/colonel pieces, turrets, mines, explosions, big blast (indices WO_* in b3.c); a = frame, b = frame resident in VRAM, c = mark / latch */
struct xs { short y,sz,tile,x,hy,pad; };   /* hy: half-step offset of the tick frame (drawn y - hy), see smooth_save */                   /* sprite descriptor built at the 30 Hz tick, drawn (and scrolled) every frame */
/* attract-demo AI state of one player (demoai.c); all decisions come from the live game state and this state, so the demo replays identically */
struct ai {
  short t, seed;          /* frames since the AI took over, private xorshift state */
  short tgt, tsc;         /* enemy record aimed at (-1 none), its score */
  short gx, adv, back;    /* lane goal x, advance / fall back this frame (pacing) */
  short fcd, fon, fdr, nb;   /* fire: frames until the next shot, frames the button stays down, shot direction, shots in the burst */
  short gcd, gst, gd;     /* grenade: cooldown, throw sequence frames, throw direction */
  short hold, ret;        /* frames without advancing (after a grenade at a tank / bunker), frames of stepping back */
  short stk, hstk, lx, ly; long lw;   /* stuck counters, position and scroll last frame */
  short ban, bant;        /* column avoided after getting stuck, frames left */
  short pc, pm;           /* pace: frames left in this walk / pause, 1 = pausing */
  short side, sidet;      /* player 2: flank side (-1 left / +1 right of player 1), frames before it may change */
  short evx, evy, dang;   /* evade direction, enemy record that is too close (-1 none) */
  short alx, itx, ity;    /* x to line up a shot (-1000 none), pickup goal (-1000 none) */
  short dead, shots;      /* test counters: deaths, shots fired */
  long sch;               /* leader schedule, 1/16 px of scroll */
  short ca[13];           /* per map column: 1/2/4 blocked 1/2/3 rows ahead, 8 blocked at the feet, 16 water ahead, 32 hazard */
  short eng, ign, ignt;   /* frames fighting without a kill; a target given up on (-1 none) and for how long */
  short march, tk;        /* frames of moving on without stopping for targets (after a fight that got nowhere); parked tank aimed for + 1 */
  short tkt, cd, cok, alv;   /* decisions spent going for that tank; cached at the 4-frame think: shot direction, its line clear, line-up spot clear */
  short sd, serr;         /* shot direction at the target and its miss distance (enemy scan) */
  short gdc, wok;         /* grenade direction tried last (one per evaluation); no bunker wall in a tank shell's way */
  short in, mn;           /* input decided (1 up 2 down 4 left 8 right 16 fire 32 bomb), held on the frame in between; a mine is near */
};
/* everything that belongs to one player (the original keeps a P1 and a P2 copy of each) */
struct player {
  short x,y;          /* playfield coords (0..176 x, 0..190 y) */
  short on;           /* 1 = in the game; 0 = not joined or out of lives */
  short gdir;         /* facing, 0 up, 1 up-left, 2 left, 3 down-left, 4 down, 5 down-right, 6 right, 7 up-right */
  short mv, walk;     /* frames spent moving; walk animation = mv/2 */
  short moving;
  short hold;         /* hold-fire counter ($13162 / $13164) */
  short intank;       /* parked-tank slot + 1, 0 on foot */
  short thp, fc;      /* tank fuel ($40 full) and its tick counter */
  short burn, bx, by; /* tank burning out: ticks left, wreck position */
  short nb, ng;       /* bullets, grenades */
  short range;        /* range of new shots: 40, 60 after L */
  short ff, fb;       /* F and B power-ups */
  short lives, inv;   /* inv > 0 blinking after a hit, -1 = just hit */
  short dt;           /* death animation ticks left (24 -> 0), then the respawn */
  short wi, wdl, wnp; /* walk-in: 0 none, 1 waiting below the screen (wdl frames left), 2 forced walk up (steering and fire allowed), 3 start lock (no input) until W 130; wnp = frames without progress */
  short up, dn, lf, rt, fire;     /* this frame's input (fire = any fire button) */
  short six, ffire, ufire, bkey;  /* pad type (1 = 6-button), buttons: fire facing, fire up (3-button), bomb / enter tank */
  short am, amp, alast, anew, adly;  /* 6-button aim buttons (bit 0 left, 1 up, 2 down, 3 right): now, last frame, last non-zero, new press flag, delay ticks before the shot */
  short fdir, uhold, bhold;       /* aim direction (torso, turret, shots), press latches for fire-up and bomb buttons */
  short wet;                      /* standing in shallow water ($9d/$9e): slow, splash instead of legs */
  short lwant, lhave, lj;         /* streamed legs frame (set*6 + step), and the step 0-5 advancing every 4 moving frames */
  short twant, thave, hwant, hhave, uwant, uhave, gwant, ghave, ewant, ehave, rwant, rhave;  /* streamed frames: torso, hull, turret, grenade, explosion, burn flames */
  short hudb, hudg, hudf, cred, hcred;         /* HUD: hudg = 1 once drawn, hudf = fuel shown (-1 none) */
  short hmode, hlives, hnb, hng;  /* HUD fields as last drawn (only changed fields are redrawn) */
  long hscore;
  long score;
  long best;           /* highest score of earlier continues in this run (high-score entry uses the best of the run) */
  struct bullet b[MAXB];
  short bdx[MAXB], bdy[MAXB];
  struct expl ex;
};
struct game {
  long W;             /* world scroll px */
  long maxW;          /* highest W reached (scroll-back limit) */
  short hi;           /* top map row loaded in the 16-row plane ring */
  short nspr, lastsize;
  short sp, over, gov, tick, vs, lt, fr, lt2, xp;   /* lt: wait line for the 30 Hz tick frame, lt2: for the second-half frame (each half adapts on its own load) */
  short noblue, nored;  /* random blue / red soldiers switched off by script records 252/254 */
  short twop;         /* player 2 has joined at least once (HUD) */
  short gt[5];   /* wall gun timers ($11(a0): ticks until the next fan, starts at 1) */
  short mc, tc, pskip;   /* speed setting: frame counter mod 12, tick-pair counter mod 12, this tick pair skipped (PAL feel) */
  short demo, dfr, dcn, dst;       /* attract demo: map scroll without players, frames left */
  long lw; short racc;   /* scroll position at the last random-spawn check, scroll px not yet turned into a roll */
  short cont, cc;     /* continue prompt: seconds left (0 = none) and frame counter inside the second */
  short rph[4];
  short tftop;        /* terrain pool: free-slot stack top (stack in RAM, see main) */
  unsigned short fdes; /* destroyed fortress objects (bit per fort_tab entry) */
  unsigned short wdes[4];   /* destroyed wall objects (bit per arr_walls entry) */       /* enemy-tank tread frame resident per variant */
  struct enemy e[MAXE];
  struct ebul eb[MAXEB];
  short ebdy[MAXEB];
  short ebin[MAXEB];    /* 2: this shot was fired by a soldier standing on / in a wall: terrain does not stop it */
  short ebt[MAXEB];     /* tile of each enemy shot (set by the tick) */
  struct tank tk[MAXT];
  struct etank et[MAXET];
  struct item it[8];
  struct wo wo[NWO];
  struct wo wx[3]; short wxf;   /* wall-object explosions (queue of 3; x = left, y = top offset from W, a = tick (-1 waiting), b/c = rows/cols), frame resident in S_WEXP */
  struct xs xs[MAXXS]; short nxs;
  short hbk, hbc, hbdir, hbcnt, hbhp;   /* heli (1) / boss (2) in wo[0..4]: rotor phase, boss direction / counter / hit points */
  short gck;          /* end objects: 0 none, 1 gate closed, 2 gate open (rubble), 3 colonel */
  short latch[2];     /* rocket latches ($12af8 / $12af9) */
  short camp;         /* ticks without a scroll step (anti-camping rockets) */
  short sgp;          /* side guns / misc phase */
  short endt;         /* ending: frames left (0 = not running), */
  short wpv;          /* debug build: Mode (or A+B+C on a 3-button pad) was down last frame (section warp) */
  short paused, spv, spv2;  /* START pauses: paused flag, P1 / P2 START was down last frame */
  short blasts, kills;
  struct player p[2];
  struct ai dai[2];   /* attract demo AI (demoai.c) */
  short rec, rsrc, rt, rnev, rlast, rn, rp0, rp1, cvn, cvs, cvp, cvf; const unsigned char *rptr;   /* demo recording: 0 AI demo, 1 recording the players, 2 replay from the ROM, 3 replay from the SRAM; source, pass counter, next event, time of the last event, events, last pad values (screens.c) */
  short ebk;          /* script record whose early formation walk-in is blocked by terrain (decided once) */
  short tsh;          /* enemy tank shell in flight: index+1 in eb[] (only one at a time, $12914) */
  short hx[MAXE], hy[MAXE], hon[MAXE], htx[MAXET], hty[MAXET], hton[MAXET], hbx[MAXEB], hby[MAXEB], hbon[MAXEB], hs_on;
  short pbx[8], pby[8], pbon[8];   /* player bullets before this tick (index player*4+slot): half-step drawing */
  short hwy[5], hwon[5];           /* heli / boss pieces (wo[0..4]) before this tick: half-step drawing */   /* positions before this tick (drawing only: half-step smoothing) */
};
#define G ((struct game*)0xFF0100)
/* state that survives init_game: high-score table, speed setting, screen input state (fixed RAM block, checked by magic at boot) */
struct hs { long score; char name[6]; };
struct pctl { short six, aut, c3[3], c6[6]; };   /* six = 6-button controls enabled; aut = auto fire; c3 = button (0 A, 1 B, 2 C) for fire up, fire forward, grenade; c6 = button (0 A 1 B 2 C 3 X 4 Y 5 Z) for fire, grenade, aim left, up, down, right */
#define CTL(i) ((i)?&PS->ct[1]:&PS->ct[0])
struct persist {
  long magic; short spd;
  struct hs t[10];
  short prev[2], hold[2];          /* pad bits last frame, frames the current direction is held */
  short ent[2], row[2], pos[2], whl[2], done[2];   /* name entry per player */
  short idle, blink;
  short dcyc;                       /* attract demos played so far (which recorded demo is next) */
  struct pctl ct[2];                /* controls per player (OPTIONS) */
  short music;                      /* 0 AMIGA, 1 ARCADE (MD+ tracks) */
  short tmus, tsfx;                 /* music test / sound test selections */
  short ovs;                        /* OVERSCAN: 0 CROP (black bars above and below the title, ranking and cutscene), 1 FULL */
  short rdone, rhold, tplay;               /* RESET SCORES: done flag, frames the combination has been held */
  short rk;                         /* RANKING style after a game: 0 NEW (the table over the playfield, darkened box), 1 ARCADE (the full BEST 10 RANKING screen) */
};
#define PS ((struct persist*)0xFFB000)
#endif
