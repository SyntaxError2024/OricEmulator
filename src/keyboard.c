#include "keyboard.h"

int rom_is_azerty;
u8 keyrows[8];

int sc_to_oric(int sc)
{
    if (cfg.azerty && !rom_is_azerty) {   /* lettres selon les legendes AZERTY */
        switch (sc) {
        case 0x10: return KY_A;  case 0x1E: return KY_Q;
        case 0x11: return KY_Z;  case 0x2C: return KY_W;
        case 0x27: return KY_M;  case 0x32: return KY_COMMA;
        case 0x33: return KY_SEMI;
        }
    }
    switch (sc) {
    case 0x01: return KY_ESC;
    case 0x02: return KY_1; case 0x03: return KY_2; case 0x04: return KY_3; case 0x05: return KY_4;
    case 0x06: return KY_5; case 0x07: return KY_6; case 0x08: return KY_7; case 0x09: return KY_8;
    case 0x0A: return KY_9; case 0x0B: return KY_0; case 0x0C: return KY_MINUS; case 0x0D: return KY_EQ;
    case 0x0E: return KY_DEL;
    case 0x10: return KY_Q; case 0x11: return KY_W; case 0x12: return KY_E; case 0x13: return KY_R;
    case 0x14: return KY_T; case 0x15: return KY_Y; case 0x16: return KY_U; case 0x17: return KY_I;
    case 0x18: return KY_O; case 0x19: return KY_P; case 0x1A: return KY_LBR; case 0x1B: return KY_RBR;
    case 0x1C: case 0xE01C: return KY_RET;
    case 0x1D: case 0xE01D: return KY_CTRL;
    case 0x1E: return KY_A; case 0x1F: return KY_S; case 0x20: return KY_D; case 0x21: return KY_F;
    case 0x22: return KY_G; case 0x23: return KY_H; case 0x24: return KY_J; case 0x25: return KY_K;
    case 0x26: return KY_L; case 0x27: return KY_SEMI; case 0x28: return KY_QUOTE;
    case 0x2A: return KY_LSHIFT; case 0x2B: return KY_BSL;
    case 0x2C: return KY_Z; case 0x2D: return KY_X; case 0x2E: return KY_C; case 0x2F: return KY_V;
    case 0x30: return KY_B; case 0x31: return KY_N; case 0x32: return KY_M;
    case 0x33: return KY_COMMA; case 0x34: return KY_DOT; case 0x35: case 0xE035: return KY_SLASH;
    case 0x36: return KY_RSHIFT;
    case 0x38: case 0xE038: return KY_FUNCT;
    case 0x39: return KY_SPACE;
    case 0xE048: return KY_UP; case 0xE04B: return KY_LEFT; case 0xE04D: return KY_RIGHT; case 0xE050: return KY_DOWN;
    case 0xE053: return KY_DEL;
    }
    return 0;
}

void key_set(int key, int down)
{
    if (!key) return;
    if (down) keyrows[key >> 8] |= (u8)(key & 255);
    else      keyrows[key >> 8] &= (u8)~(key & 255);
}
