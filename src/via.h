#ifndef VIA_H
#define VIA_H

#include "common.h"

typedef struct {
    u8 orb, ora, ddrb, ddra, acr, pcr, ifr, ier, sr;
    int t1c, t2c, t1_armed, t2_armed, cb1, irq;
    u16 t1l, t2l;
} Via;

extern Via via;
extern int tape_motor, vsync_lvl, kbd_row;
extern int tape_in;

void via_reset(void);
void via_update_irq(void);
void via_set_cb1(int lvl);
void cb1_update(void);
u8   via_read(int r);
void via_write(int r, u8 v);
void via_tick(int n);

#endif /* VIA_H */
