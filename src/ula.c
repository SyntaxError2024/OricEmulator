#include "ula.h"
#include "bus.h"
#include "via.h"
#include "cpu.h"

u32 fb[VH][VW];
const u32 pal[8] = { 0x000000, 0xFF0000, 0x00FF00, 0xFFFF00, 0x0000FF, 0xFF00FF, 0x00FFFF, 0xFFFFFF };
int hires_mode, next_sixty, frame_lines = 312, vline, vcyc, frame_done;
long frame_counter;

void render_line(int y)
{
    u32 *dst = fb[y];
    int ink = 7, paper = 0, alt = 0, dbl = 0, blink = 0, col, i;
    int hi = hires_mode && y < 200;
    int sub = y & 7;
    u16 base, cs = hires_mode ? 0x9800 : 0xB400;
    int new_hires = hires_mode, new_sixty = next_sixty;

    if (hi) base = (u16)(0xA000 + y * 40);
    else if (hires_mode) base = (u16)(0xBF68 + ((y - 200) >> 3) * 40);
    else base = (u16)(0xBB80 + (y >> 3) * 40);

    for (col = 0; col < 40; col++) {
        u8 b = vram[(u16)(base + col)];
        int c = b & 0x7F, inv = (b & 0x80) != 0, px;
        if ((c & 0x60) == 0) {
            switch (c & 0x18) {
            case 0x00: ink = c & 7; break;
            case 0x08: alt = c & 1; dbl = (c >> 1) & 1; blink = (c >> 2) & 1; break;
            case 0x10: paper = c & 7; break;
            default:   new_hires = (c & 4) != 0; new_sixty = !(c & 2); break;
            }
            px = 0;
        } else if (hi) {
            px = c & 0x3F;
        } else {
            int gr = sub;
            if (dbl) gr = (sub >> 1) + (((y >> 3) & 1) ? 4 : 0);
            px = vram[(u16)(cs + (alt ? 0x400 : 0) + c * 8 + gr)] & 0x3F;
            if (blink && (frame_counter & 32)) px = 0;
        }
        for (i = 0; i < 6; i++) {
            int bit = (px >> (5 - i)) & 1;
            int clr = bit ? ink : paper;
            if (inv) clr ^= 7;
            dst[col * 6 + i] = pal[clr];
        }
    }
    hires_mode = new_hires; next_sixty = new_sixty;
}

void video_line(void)
{
    int vs = (frame_lines == 312) ? 256 : 240;
    if (vline < VH) render_line(vline);
    vline++;
    if (vline == vs) { vsync_lvl = 1; cb1_update(); }
    else if (vline == vs + 3) { vsync_lvl = 0; cb1_update(); }
    if (vline >= frame_lines) {
        vline = 0; frame_counter++; stat_frames++; frame_done = 1;
        frame_lines = next_sixty ? 264 : 312;
    }
}

void video_run(int cy)
{
    vcyc += cy;
    while (vcyc >= 64) { vcyc -= 64; video_line(); }
}
