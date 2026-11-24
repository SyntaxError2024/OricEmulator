#ifndef ULA_H
#define ULA_H

#include "common.h"

#define VW 240
#define VH 224

extern u32 fb[VH][VW];
extern const u32 pal[8];
extern int hires_mode, next_sixty, frame_lines, vline, vcyc, frame_done;
extern long frame_counter;

void render_line(int y);
void video_line(void);
void video_run(int cy);

#endif /* ULA_H */
