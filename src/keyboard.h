#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "common.h"

extern int rom_is_azerty, rom_numpad_shift;
extern u8 keyrows[8];

#define K(r, m) (((r) << 8) | (m))
#define KF_SHIFT 0x1000
#define KF_CTRL  0x2000
enum {
    KY_3 = K(0,0x80), KY_X = K(0,0x40), KY_1 = K(0,0x20), KY_V = K(0,0x08), KY_5 = K(0,0x04), KY_N = K(0,0x02), KY_7 = K(0,0x01),
    KY_D = K(1,0x80), KY_Q = K(1,0x40), KY_ESC = K(1,0x20), KY_F = K(1,0x08), KY_R = K(1,0x04), KY_T = K(1,0x02), KY_J = K(1,0x01),
    KY_C = K(2,0x80), KY_2 = K(2,0x40), KY_Z = K(2,0x20), KY_CTRL = K(2,0x10), KY_4 = K(2,0x08), KY_B = K(2,0x04), KY_6 = K(2,0x02), KY_M = K(2,0x01),
    KY_QUOTE = K(3,0x80), KY_BSL = K(3,0x40), KY_MINUS = K(3,0x08), KY_SEMI = K(3,0x04), KY_9 = K(3,0x02), KY_K = K(3,0x01),
    KY_RIGHT = K(4,0x80), KY_DOWN = K(4,0x40), KY_LEFT = K(4,0x20), KY_LSHIFT = K(4,0x10), KY_UP = K(4,0x08), KY_DOT = K(4,0x04), KY_COMMA = K(4,0x02), KY_SPACE = K(4,0x01),
    KY_LBR = K(5,0x80), KY_RBR = K(5,0x40), KY_DEL = K(5,0x20), KY_FUNCT = K(5,0x10), KY_P = K(5,0x08), KY_O = K(5,0x04), KY_I = K(5,0x02), KY_U = K(5,0x01),
    KY_W = K(6,0x80), KY_S = K(6,0x40), KY_A = K(6,0x20), KY_E = K(6,0x08), KY_G = K(6,0x04), KY_H = K(6,0x02), KY_Y = K(6,0x01),
    KY_EQ = K(7,0x80), KY_RET = K(7,0x20), KY_RSHIFT = K(7,0x10), KY_SLASH = K(7,0x08), KY_0 = K(7,0x04), KY_L = K(7,0x02), KY_8 = K(7,0x01)
};

int  sc_to_oric(int sc);
void key_set(int key, int down);
void kbd_clear(void);

#endif /* KEYBOARD_H */
