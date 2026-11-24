#ifndef CPU_H
#define CPU_H

#include "common.h"

#define FC 0x01
#define FZ 0x02
#define FI 0x04
#define FD 0x08
#define FB 0x10
#define FU 0x20
#define FV 0x40
#define FN 0x80

extern u8 A, X, Y, S, P;
extern u16 PC;
extern int nmi_pending, cyc;
extern long stat_cyc, stat_irq, stat_nmi, stat_frames;

extern int hook_rb, hook_rb_end, hook_sync, hook_sync_end, hook_atmos;

void cpu_reset(void);
int  cpu_step(void);
void cpu_nmi(void);
void cpu_push(u8 v);
void detect_hook(void);
int  irq_active(void);

#endif /* CPU_H */
