#include "bus.h"
#include "via.h"
#include "fdc.h"

u8 ram[65536];
u8 bram[65536];
u8 *vram = ram;
u8 rom_basic[16384];
u8 rom_disk[16384];
int rom_disk_size, have_basic, have_disk;

int disk_on;
u8  md_ctl;
int ram_top = 0xBFFF;
const u8 *paged_rom = rom_basic;
int rom_mode;

char tq[128];
int  tq_len, tq_pos, tq_delay;

void paging_update(void)
{
    if (!disk_on || !have_disk) rom_mode = 0;
    else if (md_ctl & 0x02)     rom_mode = 0;           /* BASIC ROM */
    else if (!(md_ctl & 0x80))  rom_mode = 2;           /* EPROM + RAM */
    else                        rom_mode = 1;           /* RAM partout */
    if (rom_mode == 0)      { ram_top = 0xBFFF; paged_rom = rom_basic; }
    else if (rom_mode == 1) { ram_top = 0xFFFF; }
    else                    { ram_top = 0xFFFF - rom_disk_size; paged_rom = rom_disk; }
}

void ram_power_on(void)
{
    u32 x = 0x1337C0DEu;
    int i;
    for (i = 0; i < 65536; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        /* Zero VRAM ($A000-$BFFF) and Page 2 ($0200-$02FF, incl. $02DF kbd buffer not cleared by Atmos ROM) */
        ram[i] = ((i >= 0x0200 && i < 0x0300) || (i >= 0xA000 && i < 0xC000)) ? 0 : (u8)(x >> 11);
    }
}

void type_str(const char *s, int delay)
{
    if (tq_pos >= tq_len) { tq_len = tq_pos = 0; tq_delay = delay; }
    while (*s && tq_len < (int)sizeof tq) tq[tq_len++] = *s++;
}

u8 io_read(u16 a)
{
    if (a < 0x310 || !disk_on) return via_read(a & 15);
    if (a < 0x314) return fdc_read(a & 3);
    if (a < 0x318) return fdc.intrq ? 0x7F : 0xFF;
    if (a < 0x31C) return fdc.drq ? 0x7F : 0xFF;
    return 0xFF;
}

void io_write(u16 a, u8 v)
{
    if (a < 0x310 || !disk_on) { via_write(a & 15, v); return; }
    if (a < 0x314) fdc_write(a & 3, v);
    else if (a < 0x318) md_control(v);
}

u8 rd(u16 a)
{
    if ((int)a > ram_top) return paged_rom[a - ram_top - 1];
    if ((a & 0xFF00) == 0x0300) return io_read(a);
    if (a == 0x02DF && tq_pos < tq_len && tq_delay <= 0) {
        u8 v = (u8)tq[tq_pos++] | 0x80;
        if (tq_pos >= tq_len) tq_pos = tq_len = 0;
        return v;
    }
    return ram[a];
}

void wr(u16 a, u8 v)
{
    if ((a & 0xFF00) == 0x0300) { io_write(a, v); return; }
    ram[a] = v;
}

u16 rd16(u16 a) { return (u16)(rd(a) | (rd((u16)(a + 1)) << 8)); }
