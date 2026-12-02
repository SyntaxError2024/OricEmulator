#ifndef TAPE_H
#define TAPE_H

#include "common.h"

extern u8 *tape;
extern size_t tape_len, tape_pos;
extern int tape_act;
extern u8 tape_last;
extern int pending_run;
extern long hook_frame;
extern char tape_name[MAX_PATH];
extern int tape_parts;

extern int gen_state, gen_phase, gen_bit, gen_leader, gen_curbit, gen_gapbytes, gen_isgap, gen_gap_used;
extern size_t gen_pos, gen_gap_at;
extern u8 gen_byte;
extern double gen_t;
extern long gen_idle;

#define GEN_LEADER 512
#define GEN_GAP 40
#define SAMPLE_CYC (1000000.0 / 4800.0)

int  tape_part_no(const char *name);
int  tape_load(const char *path);
void tape_tick(int cy);
void gen_start(void);
void gen_stop(void);
void gen_halt(void);
void tape_set_level(int l);
void tape_rec_edge(int level);
void tape_rec_flush(void);

#endif /* TAPE_H */
