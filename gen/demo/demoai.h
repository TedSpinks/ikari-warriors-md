/* attract demo AI (demoai.c, its own translation unit): shared settings and entry points */
#ifndef DEMOAI_H
#define DEMOAI_H
#ifndef DEMO_2P
#define DEMO_2P 1          /* 0: one-player demo (player 2 shows PUSH START) */
#endif
#if DEMO_2P
#define DEMO_SETUP 1       /* one vblank more setup than the old 1-player demo (player 2 HUD band, AI init): taken off the demo so the cycle stays exactly one song (measured: 4320 per cycle) */
#else
#define DEMO_SETUP 0
#endif
struct game;
void demo_ai(struct game *g);        /* every demo frame, before the players move: sets both players' input */
void demo_ai_init(struct game *g);   /* demo start: AI state, fixed random state */
#endif
