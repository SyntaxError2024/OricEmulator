#ifndef BUS_H
#define BUS_H

#include "common.h"

extern u8 ram[65536];
extern u8 bram[65536];
extern u8 *vram;
extern u8 rom_basic[16384];
extern u8 rom_disk[16384];
extern int rom_disk_size, have_basic, have_disk;

extern int disk_on;
extern u8  md_ctl;
extern int ram_top;
extern const u8 *paged_rom;
extern int rom_mode;

extern char tq[128];
extern int  tq_len, tq_pos, tq_delay;

void paging_update(void);
void ram_power_on(void);
void type_str(const char *s, int delay);
u8 io_read(u16 a);
void io_write(u16 a, u8 v);
u8 rd(u16 a);
void wr(u16 a, u8 v);
u16 rd16(u16 a);

#endif /* BUS_H */
