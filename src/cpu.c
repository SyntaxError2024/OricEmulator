#include "cpu.h"
#include "bus.h"
#include "via.h"
#include "tape.h"
#include "fdc.h"

u8 A, X, Y, S, P;
u16 PC;
int nmi_pending, cyc;
long stat_cyc, stat_irq, stat_nmi, stat_frames;

int hook_rb = 0xE6C9, hook_rb_end = 0xE6FB, hook_sync = 0xE735, hook_sync_end = 0xE759, hook_atmos = 1;

#define SETNZ(v) (P = (u8)((P & ~(FN | FZ)) | ((v) & 0x80) | ((v) ? 0 : FZ)))
void cpu_push(u8 v) { ram[0x100 + S] = v; S--; }
#define push cpu_push
static u8 pull(void) { S++; return ram[0x100 + S]; }

void cpu_nmi(void) { nmi_pending = 1; }

void detect_hook(void)
{
    int i, v11 = 1;
    for (i = 0; i < 16384 - 12; i++)
        if (memcmp(rom_basic + i, "BASIC V1.", 9) == 0) { if (rom_basic[i + 9] == '0') v11 = 0; break; }
    if (v11) { hook_rb = 0xE6C9; hook_rb_end = 0xE6FB; hook_sync = 0xE735; hook_sync_end = 0xE759; hook_atmos = 1; }
    else     { hook_rb = 0xE630; hook_rb_end = 0xE65B; hook_sync = 0xE696; hook_sync_end = 0xE6B9; hook_atmos = 0; }
    if (cfg.hook) hook_rb = cfg.hook;
}

int irq_active(void) { return via.irq || md_irq(); }

static u16 ea(int mode, int wrt)
{
    u16 a, b, z;
    switch (mode) {
    case 0: a = PC++; cyc = 2; break;
    case 1: a = rd(PC++); cyc = 3; break;
    case 2: a = (u8)(rd(PC++) + X); cyc = 4; break;
    case 3: a = (u8)(rd(PC++) + Y); cyc = 4; break;
    case 4: a = rd16(PC); PC += 2; cyc = 4; break;
    case 5: b = rd16(PC); PC += 2; a = (u16)(b + X); cyc = (wrt || ((a ^ b) & 0xFF00)) ? 5 : 4; break;
    case 6: b = rd16(PC); PC += 2; a = (u16)(b + Y); cyc = (wrt || ((a ^ b) & 0xFF00)) ? 5 : 4; break;
    case 7: z = (u8)(rd(PC++) + X); a = (u16)(rd(z) | (rd((u8)(z + 1)) << 8)); cyc = 6; break;
    default: z = rd(PC++); b = (u16)(rd(z) | (rd((u8)(z + 1)) << 8)); a = (u16)(b + Y); cyc = (wrt || ((a ^ b) & 0xFF00)) ? 6 : 5; break;
    }
    return a;
}

static void op_adc(u8 v)
{
    unsigned c = P & 1;
    if (P & FD) {
        unsigned al = (A & 15) + (v & 15) + c, a, bin = A + v + c;
        if (al >= 10) al = ((al + 6) & 15) + 16;
        a = (A & 0xF0) + (v & 0xF0) + al;
        P &= (u8)~(FC | FZ | FN | FV);
        if (!(bin & 255)) P |= FZ;
        if (a & 0x80) P |= FN;
        if (~(A ^ v) & (A ^ a) & 0x80) P |= FV;
        if (a >= 0xA0) a += 0x60;
        if (a >= 0x100) P |= FC;
        A = (u8)a;
    } else {
        unsigned r = A + v + c;
        P &= (u8)~(FC | FV);
        if (r > 255) P |= FC;
        if (~(A ^ v) & (A ^ r) & 0x80) P |= FV;
        A = (u8)r; SETNZ(A);
    }
}

static void op_sbc(u8 v)
{
    unsigned c = P & 1;
    if (P & FD) {
        int al = (A & 15) - (v & 15) + (int)c - 1, a;
        unsigned r = A + (u8)~v + c;
        if (al < 0) al = ((al - 6) & 15) - 16;
        a = (A & 0xF0) - (v & 0xF0) + al;
        if (a < 0) a -= 0x60;
        P &= (u8)~(FC | FZ | FN | FV);
        if (r > 255) P |= FC;
        if ((A ^ v) & (A ^ r) & 0x80) P |= FV;
        if (r & 0x80) P |= FN;
        if (!(r & 255)) P |= FZ;
        A = (u8)a;
    } else {
        unsigned r = A + (u8)~v + c;
        P &= (u8)~(FC | FV);
        if (r > 255) P |= FC;
        if ((A ^ v) & (A ^ r) & 0x80) P |= FV;
        A = (u8)r; SETNZ(A);
    }
}

static void op_cmp(u8 r, u8 v)
{
    u8 t = (u8)(r - v);
    P = (u8)((P & ~FC) | (r >= v ? FC : 0));
    SETNZ(t);
}

static u8 op_asl(u8 v) { P = (u8)((P & ~FC) | (v >> 7)); v <<= 1; SETNZ(v); return v; }
static u8 op_lsr(u8 v) { P = (u8)((P & ~FC) | (v & 1)); v >>= 1; SETNZ(v); return v; }
static u8 op_rol(u8 v) { u8 c = P & 1; P = (u8)((P & ~FC) | (v >> 7)); v = (u8)((v << 1) | c); SETNZ(v); return v; }
static u8 op_ror(u8 v) { u8 c = (u8)((P & 1) << 7); P = (u8)((P & ~FC) | (v & 1)); v = (u8)((v >> 1) | c); SETNZ(v); return v; }

static int tape_hook(void)
{
    u8 b = tape[tape_pos++];
    gen_halt();
    A = b;
    ram[0x2F] = b;
    if (hook_atmos) { ram[0x2B1] = 0; P |= FC; } else P &= (u8)~FC;
    P = (u8)((P & ~(FN | FZ)) | (b & 0x80) | (b ? 0 : FZ));
    PC = (u16)hook_rb_end;                              /* execute le vrai RTS de la ROM */
    tape_act = 40000; tape_last = b;
    return 6;
}

static int tape_sync_hook(void)
{
    size_t p = tape_pos;
    gen_halt();
    int found = 0, loop_style;
    {
        u16 ret = (u16)((ram[0x100 + (u8)(S + 1)] | (ram[0x100 + (u8)(S + 2)] << 8)) + 1);
        loop_style = rd(ret) == 0x20 && rd((u16)(ret + 1)) == (hook_rb & 255) && rd((u16)(ret + 2)) == ((hook_rb >> 8) & 255) &&
                     rd((u16)(ret + 3)) == 0xC9 && rd((u16)(ret + 4)) == 0x24;
    }
    while (p < tape_len && !found) {
        if (tape[p] == 0x16) {
            size_t q = p;
            while (q < tape_len && tape[q] == 0x16) q++;
            if (q < tape_len && tape[q] == 0x24) { tape_pos = loop_style ? q : q + 1; found = 1; }
            p = q;
        } else p++;
    }
    if (!found) tape_pos = tape_len;                    /* fin de bande */
    PC = (u16)hook_sync_end;
    tape_act = 40000; tape_last = 0x16;
    return 6;
}

int cpu_step(void)
{
    u8 op, v;
    u16 a;
    int aaa, bbb, cc, m;
    if (nmi_pending) {
        nmi_pending = 0; stat_nmi++;
        push((u8)(PC >> 8)); push((u8)PC); push((u8)((P & ~FB) | FU)); P |= FI;
        PC = rd16(0xFFFA);
        return 7;
    }
    if (!(P & FI) && irq_active()) {
        stat_irq++;
        push((u8)(PC >> 8)); push((u8)PC); push((u8)((P & ~FB) | FU)); P |= FI;
        PC = rd16(0xFFFE);
        return 7;
    }
    if (cfg.fast_tape && rom_mode == 0 && tape && tape_pos < tape_len) {
        if (PC == hook_rb) return tape_hook();
        if (PC == hook_sync) return tape_sync_hook();
    }

    op = rd(PC++);
    aaa = op >> 5; bbb = (op >> 2) & 7; cc = op & 3;
    switch (cc) {
    case 1: {
        static const u8 modes[8] = { 7, 1, 0, 4, 8, 2, 6, 5 };
        if (op == 0x89) { PC++; return 2; }
        m = modes[bbb];
        if (aaa == 4) { a = ea(m, 1); wr(a, A); return cyc; }
        a = ea(m, 0); v = rd(a);
        switch (aaa) {
        case 0: A |= v; SETNZ(A); break;
        case 1: A &= v; SETNZ(A); break;
        case 2: A ^= v; SETNZ(A); break;
        case 3: op_adc(v); break;
        case 5: A = v; SETNZ(A); break;
        case 6: op_cmp(A, v); break;
        default: op_sbc(v); break;
        }
        return cyc;
    }
    case 2:
        if (bbb == 2) {
            switch (aaa) {
            case 0: A = op_asl(A); break;
            case 1: A = op_rol(A); break;
            case 2: A = op_lsr(A); break;
            case 3: A = op_ror(A); break;
            case 4: A = X; SETNZ(A); break;
            case 5: X = A; SETNZ(X); break;
            case 6: X--; SETNZ(X); break;
            default: break;
            }
            return 2;
        }
        if (bbb == 6) {
            if (aaa == 4) S = X;
            else if (aaa == 5) { X = S; SETNZ(X); }
            return 2;
        }
        if (bbb == 4) return 2;
        if (bbb == 0 && aaa != 5) { PC++; return 2; }
        switch (bbb) {
        case 0: m = 0; break;
        case 1: m = 1; break;
        case 3: m = 4; break;
        case 5: m = (aaa == 4 || aaa == 5) ? 3 : 2; break;
        default: m = (aaa == 5) ? 6 : 5; break;
        }
        if (aaa == 4) { a = ea(m, 1); if (bbb != 7) wr(a, X); return cyc; }
        if (aaa == 5) { a = ea(m, 0); X = rd(a); SETNZ(X); return cyc; }
        a = ea(m, 1); v = rd(a);
        switch (aaa) {
        case 0: v = op_asl(v); break;
        case 1: v = op_rol(v); break;
        case 2: v = op_lsr(v); break;
        case 3: v = op_ror(v); break;
        case 6: v--; SETNZ(v); break;
        default: v++; SETNZ(v); break;
        }
        wr(a, v);
        return cyc + 2;
    case 0:
        switch (bbb) {
        case 4: {
            static const u8 mask[4] = { FN, FV, FC, FZ };
            s8 off = (s8)rd(PC++);
            int c = 2;
            if (((P & mask[aaa >> 1]) != 0) == (aaa & 1)) {
                u16 t = (u16)(PC + off);
                c++;
                if ((t ^ PC) & 0xFF00) c++;
                PC = t;
            }
            return c;
        }
        case 2:
            switch (aaa) {
            case 0: push((u8)(P | FB | FU)); return 3;
            case 1: P = (u8)((pull() & ~FB) | FU); return 4;
            case 2: push(A); return 3;
            case 3: A = pull(); SETNZ(A); return 4;
            case 4: Y--; SETNZ(Y); return 2;
            case 5: Y = A; SETNZ(Y); return 2;
            case 6: Y++; SETNZ(Y); return 2;
            default: X++; SETNZ(X); return 2;
            }
        case 6:
            switch (aaa) {
            case 0: P &= (u8)~FC; break;
            case 1: P |= FC; break;
            case 2: P &= (u8)~FI; break;
            case 3: P |= FI; break;
            case 4: A = Y; SETNZ(A); break;
            case 5: P &= (u8)~FV; break;
            case 6: P &= (u8)~FD; break;
            default: P |= FD; break;
            }
            return 2;
        case 0:
            switch (aaa) {
            case 0: PC++; push((u8)(PC >> 8)); push((u8)PC); push((u8)(P | FB | FU)); P |= FI; PC = rd16(0xFFFE); return 7;
            case 1: a = rd16(PC); { u16 t = (u16)(PC + 1); push((u8)(t >> 8)); push((u8)t); } PC = a; return 6;
            case 2: P = (u8)((pull() & ~FB) | FU); PC = pull(); PC |= (u16)(pull() << 8); return 6;
            case 3: PC = pull(); PC |= (u16)(pull() << 8); PC++; return 6;
            case 4: PC++; return 2;
            default:
                a = ea(0, 0); v = rd(a);
                if (aaa == 5) { Y = v; SETNZ(Y); }
                else if (aaa == 6) op_cmp(Y, v);
                else op_cmp(X, v);
                return 2;
            }
        default:
            m = (bbb == 1) ? 1 : (bbb == 3) ? 4 : (bbb == 5) ? 2 : 5;
            if (bbb == 3 && aaa == 2) { PC = rd16(PC); return 3; }
            if (bbb == 3 && aaa == 3) {
                u16 p = rd16(PC);
                PC = (u16)(rd(p) | (rd((u16)((p & 0xFF00) | ((p + 1) & 0xFF))) << 8));
                return 5;
            }
            if (aaa == 4) { a = ea(m, 1); if (bbb != 7) wr(a, Y); return cyc; }
            a = ea(m, 0);
            if (aaa == 5) { Y = rd(a); SETNZ(Y); return cyc; }
            if (aaa == 1 && (bbb == 1 || bbb == 3)) {
                v = rd(a);
                P = (u8)((P & ~(FN | FV | FZ)) | (v & 0xC0) | ((A & v) ? 0 : FZ));
                return cyc;
            }
            if ((aaa == 6 || aaa == 7) && (bbb == 1 || bbb == 3)) { v = rd(a); op_cmp(aaa == 6 ? Y : X, v); return cyc; }
            return cyc;
        }
    default:
        return 2;
    }
}

void cpu_reset(void)
{
    A = X = Y = 0; S = 0xFD; P = FI | FU; nmi_pending = 0;
    PC = rd16(0xFFFC);
}
