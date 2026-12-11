/* Sound: SGDK's XGM2 Z80 driver (MIT, S. Dallongeville) run stand-alone; 68000 side ported from src/snd/xgm2.c.
   PCM effects on channels 1 and 2 (channel 0 and the FM/PSG streams belong to the music). Z80 RAM map: command $100, status $102, params $104,
   driver variables $110 (ACCESS $160, IN_DMA $161), sample id table $1C00 (PCM effect slots at +$1F4). */
extern const u8 *const p_snd_drv; extern const u8 *const p_snd_fx[]; extern const u32 snd_fx_len[]; extern const u8 *const p_snd_mus[];
extern const u8 snd_ch[]; extern const u8 snd_pri[]; extern const u8 snd_lp[];
#define Z80B (*(volatile u16*)0xA11100)
#define Z80R (*(volatile u16*)0xA11200)
#define ZR ((volatile u8*)0xA00000)
#define snd_ok (*(volatile short*)0xFF0072)   /* driver is running (fixed RAM address: static data cannot be reached PC-relative) */
static void zreq(void){ Z80B=0x100; Z80R=0x100; while(Z80B&0x100); }
static void zrel(void){ Z80B=0; }
static void zdelay(int n){ for(volatile int i=0;i<n;i++); }
/* take the Z80 bus once the driver is not busy with the given access flags */
static void zaccess(int flag){
  zreq();
  while(ZR[0x160]&flag){ zrel(); zdelay(40); zreq(); }
}
static void snd_param(int off,int v){ ZR[off]=(u8)v; }
void snd_init(void){
  const u8 *d=p_snd_drv;
  snd_ok=0; *(volatile u16*)0xFF0074=0; *(volatile u16*)0xFF0076=0; *(volatile u16*)0xFF0078=0;
  zreq();
  for(int i=0;i<8192;i++) ZR[i]=d[i];
  Z80R=0; zrel(); zdelay(300); Z80R=0x100;
  for(int t=0;t<400;t++){   /* wait for the driver's READY status (about 1 ms per round) */
    zdelay(60); zreq(); int s=ZR[0x102]; zrel();
    if(s&0x80){ snd_ok=1; break; }
  }
  if(snd_ok==0) return;
  zaccess(1); ZR[0x108]=0xFF; zrel();       /* PLAY_ARG_LOOP: infinite */
  { int pal=(*(volatile u8*)0xA10001)&0x40;   /* tempo: 60 Hz units (NTSC 256, PAL 60*256/50 = 307) */
    zaccess(8); if(pal){ ZR[0x10E]=51; ZR[0x10F]=1; } else { ZR[0x10E]=0; ZR[0x10F]=1; } zrel(); }
}
/* ---- MD+ (MegaSD CD audio, optional): the arcade songs as CD tracks supplied by the player (cue + WAV files named after the ROM, made by mdp/mdtracks.py
   from the player's own arcade recordings). Without MD+ (or without the tracks) the built-in music plays as before.
   Interface (MegaSD / Genesis Plus GX "MD+" mode): write $CD54 to $3F7FA to open the overlay ($3F7F6-$3FFFF of the ROM are then hidden: the linker keeps that
   window empty), command word at $3F7FE ($11nn play track nn, loop and end as the cue says (REM LOOP n / REM NOLOOP); $1300 stop; $1600 status -> result word at $3F7FC),
   write 0 to $3F7FA to close it again. Tracks: 1 main song (loops from sector 500), 2 game over, 3 title, 4 name entry. */
#define MDP_OVL (*(volatile u16*)0x3F7FA)
#define MDP_RES (*(volatile u16*)0x3F7FC)
#define MDP_CMD (*(volatile u16*)0x3F7FE)
#define mdp_st (*(volatile short*)0xFF00A2)   /* 0 not checked, 1 no MD+ / no tracks, 2 interface found (first play not yet verified), 3 verified */
#define mdp_trk (*(volatile short*)0xFF00A4)  /* track playing (0 none) */
static void mdp_vb(void){ int v=VBCOUNT; while(VBCOUNT==v); }   /* MD+ I/O right at the start of VBlank (as the Xeno Crisis patch does) */
static void mdp_cmd(int c){ mdp_vb(); MDP_OVL=0xCD54; MDP_CMD=(u16)c; MDP_OVL=0; }
static int mdp_playing(void){ mdp_vb(); MDP_OVL=0xCD54; MDP_CMD=0x1600; int r=MDP_RES; MDP_OVL=0; return r&1; }
static void mdp_detect(void){
  mdp_st=1; mdp_trk=0;
  MDP_OVL=0xCD54; int r=MDP_OVL; MDP_OVL=0;
  if(r==0xCD54) mdp_st=2;   /* a plain cartridge reads its own (empty) ROM window there */
}
/* start track n; the first time, check that it really plays (an MD+ interface without the cue + tracks stays silent): returns 1 if CD audio plays */
static int mdp_play(int n){
  if(mdp_st<2) return 0;
  mdp_cmd(0x1100|n);
  if(mdp_st==2){
    int ok=0;
    for(int f=0;f<14;f++){ int v=VBCOUNT; while(VBCOUNT==v); if(mdp_playing()){ ok=1; break; } }
    if(ok==0){ mdp_st=1; mdp_trk=0; return 0; }
    mdp_st=3;
  }
  mdp_trk=n; return 1;
}
static void mdp_stop(void){ if(mdp_trk){ mdp_cmd(0x1300); mdp_trk=0; } }
/* silent check that the CD tracks play (OPTIONS opens with it): volume 0, play track 1, poll the status, stop, volume back ($15vv = CDDA volume) */
int mdp_probe(void){
  if(mdp_st==3) return 1;
  if(mdp_st!=2) return 0;
  mdp_cmd(0x1500); mdp_cmd(0x1101);
  int ok=0;
  for(int f=0;f<14;f++){ int v=VBCOUNT; while(VBCOUNT==v); if(mdp_playing()){ ok=1; break; } }
  mdp_cmd(0x1300); mdp_cmd(0x15FF); mdp_trk=0;
  if(ok==0){ mdp_st=1; return 0; }
  mdp_st=3; return 1;
}
/* IN_DMA: the Z80 must not touch the 68000 bus while a VDP DMA runs (push() sets it around its DMA block) */
void snd_dma(int on){
  if(snd_ok==0) return;
  zreq(); ZR[0x161]=(u8)on; zrel();
}
/* play effect index id (0..11): channel / priority / loop from the tables in gptr_snd.c; a busy channel keeps a higher-priority sound */
void snd_sfx(int id){
  if(snd_ok==0) return;
  int ch=snd_ch[id]; int pr=snd_pri[id];
  u32 a=(u32)p_snd_fx[id]; u32 len=snd_fx_len[id];
  zaccess(3);
  /* arbitration is done here, not by the Z80 driver (its own rule lets a LOWER number cut a higher one, so enemy explosions cut the boarding sound): per channel the priority and the end frame of the sound started last are kept in RAM; a higher priority keeps playing until its sample is over */
  { int pl=ZR[0x102]&(1<<ch); int cp=((volatile u8*)0xFF00B2)[ch]; short left=(short)((*(volatile u16*)(0xFF00B6+ch+ch))-(u16)VBCOUNT);
    if(left>0) if(cp>pr){ zrel(); return; } }   /* (not gated on the driver's playing bit: it only rises a frame after the command, and the engine, requested the next frame, then cut the boarding sound) */
  ((volatile u8*)0xFF00B2)[ch]=(u8)pr; (*(volatile u16*)(0xFF00B6+ch+ch))=(u16)(VBCOUNT+(len>>8)+1);
  { int o=0x1DF4+ch*4;
    ZR[o]=(u8)(a>>8); ZR[o+1]=(u8)(a>>16); ZR[o+2]=(u8)(len>>6); ZR[o+3]=(u8)(len>>14); }
  ZR[0x109+ch]=(u8)(0x10|(snd_lp[id]?0x80:0));   /* driver priority 0: it always accepts */
  ZR[0x100]=ZR[0x100]|(1<<ch);
  zrel();
}
/* stop whatever plays on PCM channel ch (play "sample 0" at top priority) */
void snd_stop_ch(int ch){
  if(snd_ok==0) return;
  zaccess(3);
  { int o=0x1DF4+ch*4; ZR[o]=0; ZR[o+1]=0; ZR[o+2]=0; ZR[o+3]=0; }
  ZR[0x109+ch]=0x10; ((volatile u8*)0xFF00B2)[ch]=0;
  ZR[0x100]=ZR[0x100]|(1<<ch);
  zrel();
}
int snd_playing(int ch){
  if(snd_ok==0) return 0;
  zreq(); int s=ZR[0x102]; zrel();
  return (s>>ch)&1;
}
/* music: tune t (0..2) = a single-track XGM2 file in ROM (256-byte aligned); t < 0 stops */
static void snd_cmd_play(u32 fm,u32 psg){
  zaccess(1);
  ZR[0x104]=(u8)(fm>>8); ZR[0x105]=(u8)(fm>>16); ZR[0x106]=(u8)(psg>>8); ZR[0x107]=(u8)(psg>>16);
  ZR[0x100]=(u8)((ZR[0x100]&0xD7)|0x10);
  zrel();
}
#define gate_key (*(volatile u16*)0xFF00A6)   /* last scroll band that switched the music */
#define snd_pz (*(volatile u16*)0xFF00A8)   /* pause state sent to the driver (latch: only changes are sent) */
#define snd_last (*(volatile short*)0xFF00AA)   /* last snd_music() tune (for the watchdog) */
void snd_music(int t){
  snd_pz=0; snd_last=(short)t;
  if(t==0) gate_key=0;
  if(t<0){ mdp_stop(); if(snd_ok) snd_cmd_play(0,0); return; }
  { int tr=0; if(t==0) tr=1; if(t==2) tr=2; if(t==1) tr=4;   /* main song, game over, name entry: the arcade recordings when MD+ plays them */
    if(tr) if(mdp_st>=2) if(PS->music==1){ if(snd_ok) snd_cmd_play(0,0); if(mdp_play(tr)) return; } }   /* MUSIC = ARCADE (the default) plays the MD+ track; if MD+ or its tracks are missing, or MUSIC = AMIGA, the built-in tune plays */
  mdp_stop();
  if(snd_ok==0) return;
  const u8 *s=p_snd_mus[t];
  if(s==0){ snd_cmd_play(0,0); return; }
  /* sample id table: absolute sample addresses (/256), entries from the file's table until $FFFF */
  u32 so=(u32)s+0x100;
  zreq();
  for(int i=0;i<124;i++){
    u32 ad=s[8+i*2]|((u32)s[9+i*2]<<8);
    if(ad==0xFFFF) break;
    ad=(ad<<8)+so;
    ZR[0x1C00+i*2]=(u8)(ad>>8); ZR[0x1C01+i*2]=(u8)(ad>>16);
  }
  if(t>=2) ZR[0x108]=0; else ZR[0x108]=0xFF;
  zrel();
  { u32 sl=((u32)s[2]<<8)+((u32)s[3]<<16); u32 fl=((u32)s[4]<<8)+((u32)s[5]<<16);
    u32 fm=so+sl; u32 psg=so+sl+fl;
    snd_cmd_play(fm,psg); }
}
void snd_pause(int on){
  if(snd_ok==0) return;
  if(on) on=1;
  if((int)snd_pz==on) return;
  snd_pz=(u16)on;
  zaccess(1);
  if(on) ZR[0x100]=(u8)((ZR[0x100]&0xE7)|0x20);
  else { if(ZR[0x16C]|ZR[0x16D]) ZR[0x100]=(u8)((ZR[0x100]&0xDF)|0x08); else ZR[0x100]=(u8)(ZR[0x100]&0xDF); }   /* resume only a real stream (as SGDK XGM2_resume): RESUME on a stopped (NULL) stream plays garbage that switches the PCM off */
  zrel();
}
/* the arcade title tune ($70): MD+ track 3 when available, else the PCM rendering (effect 15) */
/* Gate song (MD+ track 5 = arcade $48). The arcade switches songs by scroll bands: the gate song starts 236 px before the scroll stops at a gate and the main song
   comes back 512 px later (768 px for a double gate). The Amiga map is shorter than the arcade's, so the bands are placed on the port's own gates
   (wall objects in the middle of the path; scroll stop = wall row*16 + 90, raw W = port W + 240):
   wall 7 (row 199), walls 10+11 (rows 280/291, double), 17 (462), 19 (541), 21 (639), then the final gate (end of the map, no return).
   The Amiga has no gate tune, so without MD+ the Amiga loop simply keeps playing. */
void gate_music(long W){
  if(mdp_st<2) return;
  if(PS->music!=1) return;
  if(mdp_trk!=1) if(mdp_trk!=5) return;
  { static const u16 gb[11]={3038,3550,4334,5022,7246,7758,8510,9022,10078,10590,14740};
    long raw=W+240; int band=0;
    for(int i=0;i<11;i++) if(raw>=(long)gb[i]) band=i+1;
    if(band<(int)gate_key) band=(int)gate_key;   /* the band only moves forward: walking back never switches the song (a gate song that started plays until its gate is passed; a passed gate's song never comes back) */
    gate_key=(u16)band;
    { int want=1; if(band&1) want=5;
      if(mdp_trk!=want) mdp_play(want); } }
}
void snd_title(void){ if(mdp_st>=2) if(PS->music==1) if(mdp_play(3)) return; snd_music(0); }   /* Amiga mode / no MD+: the main theme, like the Amiga game */
void snd_music_keep(int t){ if(snd_last==t) return; snd_music(t); }   /* start tune t unless it is already playing */
/* test hook ($FF0070): 1..15 effect, 100..102 tune, 200 pause, 201 resume, 202 stop music, 203/204 stop channel 1/2 */
static void snd_test_hook(void){
  int t=*(volatile u16*)0xFF0070;
  if(t==0) return;
  *(volatile u16*)0xFF0070=0;
  if(t<=14){ snd_sfx(t-1); return; }
  if(t>=100) if(t<=102){ snd_music(t-100); return; }
  if(t==200){ snd_pause(1); return; }
  if(t==201){ snd_pause(0); return; }
  if(t==202){ snd_music(-1); return; }
  if(t==203){ snd_stop_ch(1); return; }
  if(t==204){ snd_stop_ch(2); return; }
  if(t==205){ zreq(); ZR[0x8BC]=0x18; ZR[0x8BD]=0xFE; zrel(); return; }   /* test: hang the driver (JR $ at process68KCommands_noPSG) -> watchdog */
}

/* sound requests: game code sets a bit per effect index (SND(i)); snd_flush() plays them once per frame (no more than one start per effect per frame) */
#define SNDREQ (*(volatile u16*)0xFF0074)
#define SNDENG (*(volatile u16*)0xFF0076)
#define SND(i) (SNDREQ|=(1<<(i)))
#define SNDREQ2 (*(volatile u16*)0xFF00A0)   /* effects 16, 17 (the player's shots): bit 0 / 1 */
#define SND2(i) (SNDREQ2|=(1<<(i)))
/* watchdog: the XGM2 driver traps bad stream data in an endless loop (FMCom_null) and then takes no commands at all (every effect silent).
   Every 16 frames: a command still pending at two checks in a row (>= 16 frames) = hung driver -> reload it and restart the built-in tune. */
#define snd_wd (*(volatile u16*)0xFF00AC)
#define snd_wdv (*(volatile u16*)0xFF00AE)
void snd_music(int t);
static void snd_watch(void){
  if(snd_ok==0) return;
  u16 v=(u16)(VBCOUNT>>4); if(v==snd_wdv) return; snd_wdv=v;
  zreq(); int c=ZR[0x100]&0x7F; zrel();
  if(c==0){ snd_wd=0; return; }
  if(snd_wd==0){ snd_wd=1; return; }
  snd_wd=0; (*(volatile u16*)0xFF00B0)++;   /* reload count (tests) */
  snd_init();
  if(snd_ok) if(mdp_trk==0) if(snd_last>=0) snd_music(snd_last);
}
#ifdef SNDDBG
void snd_dbg(void){ snd_watch(); if(snd_ok==0) return; zreq(); for(int i=0;i<16;i++){ ((volatile u8*)0xFF00C0)[i]=ZR[0x100+i]; ((volatile u8*)0xFF00D0)[i]=ZR[0x160+i]; } for(int i=0;i<32;i++) ((volatile u8*)0xFF00E0)[i]=ZR[0x180+i]; zrel(); }
#else
void snd_dbg(void){ snd_watch(); }
#endif
void snd_flush(void){
  snd_dbg();
  u16 r=SNDREQ;
  { u16 r2=SNDREQ2; if(r2){ SNDREQ2=0; if(r2&1) snd_sfx(14); if(r2&2) snd_sfx(15); if(r2&4) snd_sfx(16); } }
  if(r==0) return;
  SNDREQ=0;
  for(int i=0;i<14;i++){ if(r&1){ (*(volatile u16*)(0xFF0080+i+i))++; snd_sfx(i); } r>>=1; }   /* counters at $FF0080 (tests) */
}
