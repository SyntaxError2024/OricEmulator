#ifndef AUDIO_H
#define AUDIO_H

#include "common.h"

#define SR 44100
#define RING 16384

extern short ring[RING];
extern volatile int ring_r, ring_w;
extern int audio_muted;
extern int ay_acc, mix_sum, mix_n;
extern double out_phase;

int  ring_fill(void);
int  load_sound(double cps);
void audio_push(int v);
void audio_run(int cy);

#ifdef _WIN32
extern int audio_ok;
extern HWAVEOUT hwo;
void audio_init(void);
void audio_pump(void);
#endif

#endif /* AUDIO_H */
