#ifndef MACHINE_H
#define MACHINE_H

#include "common.h"

extern int machine_running;
extern int periph_acc;

void emu_step(void);
void emu_frame(void);
void video_only_frame(void);
void machine_hard_reset(void);
void machine_nmi(void);
void boot_machine(int use_disk, int autotape);

#endif /* MACHINE_H */
