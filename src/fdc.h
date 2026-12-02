#ifndef FDC_H
#define FDC_H

#include "common.h"

typedef struct {
    u8 *img; size_t size;
    int sides, tracks, loaded, writable;
    int saved_copy;
    char path[MAX_PATH], source_path[MAX_PATH], save_path[MAX_PATH];
} Drive;

extern Drive drv[4];

typedef struct { u8 t, s, n, sz; int idpos, datapos, deleted; } SecInfo;

enum { F_IDLE, F_T1, F_SEARCH, F_RDATA, F_RDONE, F_WDATA, F_WT, F_FIN };
#define F_INF 0x3FFFFFFF

typedef struct {
    u8 cmd, trk, sec, dat, err;
    int type, busy, drq, intrq, state, wait;
    int drive, side, dirc, head[4];
    u8 *xbuf; int xlen, xpos;
    u8 xtmp[6500];
    SecInfo si; u8 *tp;
    int multi, lost, t1kind, t1steps, verify, upd, stepcyc, ra_idx, wt_pos, wt_prevf5;
    u16 wt_crc;
    long long time;
} Fdc;

extern Fdc fdc;
extern int disk_act;
extern long fdc_ncmd, fdc_nbytes;
extern long fdc_hot;
extern u8 fdc_lastcmd, fdc_laststatus;
extern double click_env;

u16  crc_upd(u16 crc, u8 b);
u8  *trk_ptr(Drive *d, int track, int side);
int  scan_track(u8 *tp, SecInfo *out, int max);
void fdc_reset(void);
void fdc_cmd(u8 c);
void fdc_run(int n);
u8   fdc_read(int r);
void fdc_write(int r, u8 v);
int  md_irq(void);
void md_control(u8 v);
int  drive_load(int i, const char *path);
void drive_eject(int i);
void drive_update_save_paths(void);

#endif /* FDC_H */
