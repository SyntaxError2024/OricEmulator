#include "ay.h"

Ay ay;

const int ay_vol[16] = { 0, 96, 144, 204, 296, 433, 593, 958, 1184, 1853, 2469, 3149, 3993, 4811, 5937, 7000 };

static void env_reset(void)
{
    ay.env_att = (ay.r[13] & 4) != 0;
    ay.env_val = ay.env_att ? 0 : 15;
    ay.env_dir = ay.env_att ? 1 : -1;
    ay.env_hold = 0;
    ay.ecnt = 0;
}

static void env_step(void)
{
    int nv, sh = ay.r[13] & 15;
    if (ay.env_hold) return;
    nv = ay.env_val + ay.env_dir;
    if (nv >= 0 && nv <= 15) { ay.env_val = nv; return; }
    if (!(sh & 8)) { ay.env_val = 0; ay.env_hold = 1; return; }
    if (sh & 1) {                                   /* hold */
        ay.env_val = (ay.env_att ^ ((sh >> 1) & 1)) ? 15 : 0;
        ay.env_hold = 1;
    } else if (sh & 2) {                            /* alternate */
        ay.env_dir = -ay.env_dir;
        ay.env_val = (ay.env_dir > 0) ? 1 : 14;
    } else {                                        /* repeat */
        ay.env_val = ay.env_att ? 0 : 15;
    }
}

void ay_write(int reg, u8 v)
{
    reg &= 15;
    if (reg == 1 || reg == 3 || reg == 5 || reg == 13) v &= 0x0F;
    if (reg == 6 || (reg >= 8 && reg <= 10)) v &= 0x1F;
    ay.r[reg] = v;
    if (reg == 13) env_reset();
}

u8 ay_read(int reg) { return ay.r[reg & 15]; }

void ay_lines(int bc1, int bdir, u8 bus)
{
    int ob = ay.bc1, od = ay.bdir;
    if (bc1 == ob && bdir == od) return;
    if (od && ob) ay.addr = bus & 15;                 /* sortie de "latch d'adresse"  */
    else if (od && !ob) ay_write(ay.addr, bus);       /* sortie de "ecriture"         */
    ay.bc1 = bc1; ay.bdir = bdir;
}

void ay_reset(void)
{
    memset(&ay, 0, sizeof ay);
    ay.lfsr = 1;
    ay.r[7] = 0xFF;
}

/* un pas = 8 cycles CPU */
int ay_tick(void)
{
    int c, mix = 0, np, ep;
    u8 mx = ay.r[7];
    for (c = 0; c < 3; c++) {
        int tp = ay.r[c * 2] | (ay.r[c * 2 + 1] << 8);
        if (tp < 1) tp = 1;
        if (++ay.tcnt[c] >= tp) { ay.tcnt[c] = 0; ay.tout[c] ^= 1; }
    }
    ay.sub ^= 1;
    if (!ay.sub) {
        np = ay.r[6]; if (np < 1) np = 1;
        if (++ay.ncnt >= np) {
            ay.ncnt = 0;
            ay.lfsr = (ay.lfsr >> 1) | (((ay.lfsr ^ (ay.lfsr >> 3)) & 1u) << 16);
            ay.nout = (int)(ay.lfsr & 1u);
        }
        ep = ay.r[11] | (ay.r[12] << 8); if (ep < 1) ep = 1;
        if (++ay.ecnt >= ep) { ay.ecnt = 0; env_step(); }
    }
    for (c = 0; c < 3; c++) {
        int t = ay.tout[c] | ((mx >> c) & 1);
        int n = ay.nout | ((mx >> (3 + c)) & 1);
        if (t & n) {
            int a = ay.r[8 + c];
            mix += ay_vol[(a & 16) ? ay.env_val : (a & 15)];
        }
    }
    return mix;
}
