#include "via.h"
#include "ay.h"
#include "keyboard.h"
#include "tape.h"

Via via;
int tape_motor, vsync_lvl, kbd_row;
int tape_in;
static int tape_out;

void via_update_irq(void) { via.irq = (via.ifr & via.ier & 0x7F) != 0; }

void via_reset(void)
{
    memset(&via, 0, sizeof via);
    via.t1c = via.t2c = 0xFFFF; via.t1l = via.t2l = 0xFFFF;
    via.cb1 = 1;
    tape_motor = 0; kbd_row = 0; tape_out = 0;
}

void via_set_cb1(int lvl)
{
    if (lvl == via.cb1) return;
    via.cb1 = lvl;
    if (lvl == ((via.pcr >> 4) & 1)) { via.ifr |= 0x10; via_update_irq(); }
}

void cb1_update(void) { via_set_cb1(tape_motor ? !tape_in : !vsync_lvl); }

static void via_portb_out(void)
{
    u8 pb = (u8)((via.orb & via.ddrb) | ~via.ddrb);
    int m, o;
    kbd_row = pb & 7;
    m = (via.ddrb & 0x40) && (via.orb & 0x40);          /* PB6 pilotee par la VIA = moteur K7 */
    if (m != tape_motor) {
        tape_motor = m;
        if (m) gen_start(); else { gen_stop(); tape_rec_flush(); }
        cb1_update();
    }
    o = (via.ddrb & 0x80) && (via.orb & 0x80);          /* PB7 pilotee par la VIA = sortie K7 */
    if (o != tape_out) {
        tape_out = o;
        if (tape_motor) tape_rec_edge(o);
    }
}

static void via_pcr_apply(void)
{
    int ca2 = ((via.pcr & 0x0E) == 0x0E);
    int cb2 = ((via.pcr & 0xE0) == 0xE0);
    ay_lines(ca2, cb2, (u8)((via.ora & via.ddra) | ~via.ddra));   /* CA2 = BC1, CB2 = BDIR */
}

static u8 porta_in(void)
{
    u8 bus = 0xFF;
    if (ay.bc1 && !ay.bdir) bus = ay_read(ay.addr);
    return (u8)((via.ora & via.ddra) | (bus & ~via.ddra));
}

u8 via_read(int r)
{
    u8 v;
    switch (r & 15) {
    case 0:
        via.ifr &= ~0x18; via_update_irq();
        v = (keyrows[kbd_row] & (u8)~ay.r[14]) ? 0x08 : 0;      /* PB3 = sens clavier */
        return (u8)((via.orb & via.ddrb) | (v & ~via.ddrb));
    case 1: via.ifr &= ~0x03; via_update_irq(); return porta_in();
    case 15: return porta_in();
    case 2: return via.ddrb;
    case 3: return via.ddra;
    case 4: via.ifr &= ~0x40; via_update_irq(); return (u8)(via.t1c & 255);
    case 5: return (u8)((via.t1c >> 8) & 255);
    case 6: return (u8)(via.t1l & 255);
    case 7: return (u8)(via.t1l >> 8);
    case 8: via.ifr &= ~0x20; via_update_irq(); return (u8)(via.t2c & 255);
    case 9: return (u8)((via.t2c >> 8) & 255);
    case 10: via.ifr &= ~0x04; via_update_irq(); return via.sr;
    case 11: return via.acr;
    case 12: return via.pcr;
    case 13: return (u8)((via.ifr & 0x7F) | (via.irq ? 0x80 : 0));
    default: return (u8)(via.ier | 0x80);
    }
}

void via_write(int r, u8 v)
{
    switch (r & 15) {
    case 0: via.orb = v; via.ifr &= ~0x18; via_update_irq(); via_portb_out(); break;
    case 1: via.ifr &= ~0x03; via_update_irq(); via.ora = v; break;
    case 15: via.ora = v; break;
    case 2: via.ddrb = v; via_portb_out(); break;
    case 3: via.ddra = v; break;
    case 4: case 6: via.t1l = (u16)((via.t1l & 0xFF00) | v); break;
    case 5: via.t1l = (u16)((via.t1l & 0x00FF) | (v << 8)); via.t1c = via.t1l; via.ifr &= ~0x40; via.t1_armed = 1; if (via.acr & 0x80) { tape_out = 0; if (tape_motor) tape_rec_edge(0); } via_update_irq(); break;
    case 7: via.t1l = (u16)((via.t1l & 0x00FF) | (v << 8)); via.ifr &= ~0x40; via_update_irq(); break;
    case 8: via.t2l = (u16)((via.t2l & 0xFF00) | v); break;
    case 9: via.t2l = (u16)((via.t2l & 0x00FF) | (v << 8)); via.t2c = via.t2l; via.ifr &= ~0x20; via.t2_armed = 1; via_update_irq(); break;
    case 10: via.sr = v; break;
    case 11: via.acr = v; break;
    case 12: via.pcr = v; via_pcr_apply(); break;
    case 13: via.ifr &= (u8)~(v & 0x7F); via_update_irq(); break;
    case 14: if (v & 0x80) via.ier |= v & 0x7F; else via.ier &= (u8)~(v & 0x7F); via_update_irq(); break;
    }
}

void via_tick(int n)
{
    via.t1c -= n;
    while (via.t1c < 0) {
        if (via.t1_armed) {
            via.ifr |= 0x40;
            if (via.acr & 0x80) { tape_out ^= 1; if (tape_motor) tape_rec_edge(tape_out); }
            if (!(via.acr & 0x40)) via.t1_armed = 0;
        }
        via.t1c += (via.acr & 0x40) ? via.t1l + 2 : 0x10000;
    }
    if (!(via.acr & 0x20)) {
        via.t2c -= n;
        while (via.t2c < 0) {
            if (via.t2_armed) { via.ifr |= 0x20; via.t2_armed = 0; }
            via.t2c += 0x10000;
        }
    }
    via_update_irq();
}
