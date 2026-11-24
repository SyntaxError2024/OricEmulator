#ifndef AY_H
#define AY_H

#include "common.h"

typedef struct {
    u8  r[16];
    int addr, bc1, bdir;
    int tcnt[3], tout[3], ncnt, nout, ecnt, sub;
    u32 lfsr;
    int env_val, env_dir, env_hold, env_att;
} Ay;

extern Ay ay;
extern const int ay_vol[16];

void ay_reset(void);
void ay_write(int reg, u8 v);
u8   ay_read(int reg);
void ay_lines(int bc1, int bdir, u8 bus);
int  ay_tick(void);

#endif /* AY_H */
