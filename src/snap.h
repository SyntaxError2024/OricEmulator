#ifndef SNAP_H
#define SNAP_H

#include "common.h"

#define SNAP_VER 1

typedef struct {
    char magic[8];
    u32 ver, sz_via, sz_ay, sz_fdc, sz_misc, rom_crc, drom_crc;
    char game[64], tape[MAX_PATH], disk[4][MAX_PATH];
} SnapHdr;

typedef struct {
    u8 a, x, y, s, p; u16 pc;
    int nmi_pending, disk_on, md_ctl, tape_motor, kbd_row, vsync_lvl, hires_mode, next_sixty, frame_lines, vline, vcyc, pending_run;
    long frame_counter;
    u32 tape_pos;
} SnapMisc;

#define MAX_SNAPS 10
extern char snap_list[MAX_SNAPS][MAX_PATH];
extern int snap_count;

u32  crc32_buf(u32 crc, const u8 *b, size_t n);
int  png_save(const char *path, int scale);
void game_name(char *out, int n);
int  snap_save(const char *path);
int  snap_load(const char *path);

#ifdef _WIN32
enum { PATH_SCREENSHOTS, PATH_SNAPSHOTS, PATH_DISK_SAVES };
void choose_storage_folder(int kind);
void do_screenshot(void);
void snap_scan(void);
void do_snapshot_save(void);
void do_snapshot_load(const char *path);
void do_snapshot_load_last(void);
#endif

#endif /* SNAP_H */
