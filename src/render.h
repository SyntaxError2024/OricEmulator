#ifndef RENDER_H
#define RENDER_H

#include "common.h"

#define MAX_STEP 20
#define WIN_STYLE (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX)

extern int sx, sy, dest_x, dest_y, disp_w, disp_h, fullscreen, turbo;
extern int show_stats;
extern char note[96];
extern DWORD note_until;
extern char stats_str[320];

#ifdef _WIN32
extern HWND hwnd;
extern BITMAPINFO bmi;
extern u32 *scaled;
extern int use_gpu;

void step_dims(int st, int *ox, int *oy);
int  step_fit(int W, int H);
void frame_extra(int *fw, int *fh);
void layout_update(void);
void build_scaled(void);
void present_dc(HDC dc);
void present(void);
void update_title(void);
void toggle_fullscreen(void);
void set_window_step(int st);
void set_aspect_ratio(int enable_43);
void show_note(const char *msg);
void osd_show(const char *msg, int duration_ms);
void osd_draw_prepare(void);
void osd_restore(void);
void renderer_apply(void);

int  gpu_init(void);
void gpu_shutdown(void);
void gpu_resize(void);
int  gpu_present(void);
#else
void update_title(void);
void show_note(const char *msg);
void osd_show(const char *msg, int duration_ms);
void step_dims(int st, int *ox, int *oy);
int  step_fit(int W, int H);
void set_aspect_ratio(int enable_43);
#endif

#endif /* RENDER_H */
