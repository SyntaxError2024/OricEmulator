#include "fdc.h"
#include "bus.h"
#include "cpu.h"
#include "render.h"

Drive drv[4];
Fdc fdc;
int disk_act;
long fdc_ncmd, fdc_nbytes;
long fdc_hot;
u8 fdc_lastcmd, fdc_laststatus;
double click_env;

u16 crc_upd(u16 crc, u8 b)
{
    int i;
    crc ^= (u16)(b << 8);
    for (i = 0; i < 8; i++) crc = (crc & 0x8000) ? (u16)((crc << 1) ^ 0x1021) : (u16)(crc << 1);
    return crc;
}

u8 *trk_ptr(Drive *d, int track, int side)
{
    if (!d->loaded || track < 0 || track >= d->tracks || side < 0 || side >= d->sides) return NULL;
    return d->img + 256 + (size_t)6400 * (size_t)(d->tracks * side + track);
}

int scan_track(u8 *tp, SecInfo *out, int max)
{
    int i, j, cnt = 0;
    for (i = 0; i < 6380 && cnt < max; i++) {
        if (tp[i] == 0xA1 && tp[i + 1] == 0xA1 && tp[i + 2] == 0xA1 && tp[i + 3] == 0xFE) {
            SecInfo si;
            si.t = tp[i + 4]; si.s = tp[i + 5]; si.n = tp[i + 6]; si.sz = tp[i + 7];
            si.idpos = i; si.datapos = -1; si.deleted = 0;
            for (j = i + 10; j < i + 90 && j + 4 < 6400; j++) {
                if (tp[j] == 0xA1 && tp[j + 1] == 0xA1 && tp[j + 2] == 0xA1 &&
                    (tp[j + 3] == 0xFB || tp[j + 3] == 0xF8 || tp[j + 3] == 0xF9 || tp[j + 3] == 0xFA)) {
                    si.datapos = j + 4; si.deleted = (tp[j + 3] != 0xFB);
                    break;
                }
            }
            if (si.datapos >= 0 && si.datapos + (128 << (si.sz & 3)) + 2 <= 6400) out[cnt++] = si;
            i += 7;
        }
    }
    return cnt;
}

#ifdef _WIN32
static u32 save_path_hash(const char *path)
{
    u32 hash = 2166136261u;
    while (*path) {
        unsigned char c = (unsigned char)*path++;
        if (c == '/') c = '\\';
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        hash = (hash ^ c) * 16777619u;
    }
    return hash;
}

static int make_save_path(const char *source, char out[MAX_PATH])
{
    const char *base = base_name(source), *dot = strrchr(base, '.');
    size_t dir_len = strlen(cfg.save_dir), base_len = strlen(base), fixed, available;
    const char *sep = (dir_len && cfg.save_dir[dir_len - 1] != '\\' && cfg.save_dir[dir_len - 1] != '/') ? "\\" : "";
    size_t ext_len = (dot && dot != base) ? strlen(dot) : 0;
    u32 hash = save_path_hash(source);
    if (!dir_len) return 0;
    fixed = dir_len + strlen(sep) + 9;
    if (fixed >= MAX_PATH) return 0;
    available = MAX_PATH - fixed - 1;
    if (base_len > available) {
        if (ext_len >= available) return 0;
        base_len = available - ext_len;
        if (snprintf(out, MAX_PATH, "%s%s%08X_%.*s%s", cfg.save_dir, sep, (unsigned)hash,
                     (int)base_len, base, dot && dot != base ? dot : "") >= MAX_PATH)
            return 0;
    } else if (snprintf(out, MAX_PATH, "%s%s%08X_%s", cfg.save_dir, sep, (unsigned)hash, base) >= MAX_PATH) {
        return 0;
    }
    return 1;
}

static int is_save_copy_path(const char *path)
{
    char dir[MAX_PATH], candidate[MAX_PATH];
    const char *name;
    size_t n, i;
    if (!cfg.save_dir[0]) return 0;
    snprintf(dir, sizeof dir, "%s", cfg.save_dir);
    n = strlen(dir);
    while (n && (dir[n - 1] == '\\' || dir[n - 1] == '/')) dir[--n] = 0;
    for (i = 0; i < n; i++) {
        if (dir[i] == '/') dir[i] = '\\';
        if (dir[i] >= 'A' && dir[i] <= 'Z') dir[i] = (char)(dir[i] + ('a' - 'A'));
    }
    {
        snprintf(candidate, sizeof candidate, "%s", path);
        for (i = 0; candidate[i]; i++) {
            if (candidate[i] == '/') candidate[i] = '\\';
            if (candidate[i] >= 'A' && candidate[i] <= 'Z') candidate[i] = (char)(candidate[i] + ('a' - 'A'));
        }
        if (strncmp(candidate, dir, n) != 0 || candidate[n] != '\\') return 0;
        name = base_name(candidate);
    }
    if (strlen(name) < 9 || name[8] != '_') return 0;
    for (i = 0; i < 8; i++)
        if (!((name[i] >= '0' && name[i] <= '9') || (name[i] >= 'a' && name[i] <= 'f')))
            return 0;
    return 1;
}

static int write_save_copy(Drive *d)
{
    FILE *f;
    DWORD attr;
    size_t written;
    int close_result;
    if (!d->save_path[0] || _stricmp(d->path, d->save_path) == 0) return 1;
    attr = GetFileAttributesA(cfg.save_dir);
    if (attr == INVALID_FILE_ATTRIBUTES && !CreateDirectoryA(cfg.save_dir, NULL))
        goto failed;
    attr = GetFileAttributesA(cfg.save_dir);
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) goto failed;
    f = fopen(d->save_path, "wb");
    if (!f) goto failed;
    written = fwrite(d->img, 1, d->size, f);
    close_result = fclose(f);
    if (written != d->size || close_result != 0) {
        DeleteFileA(d->save_path);
        goto failed;
    }
    snprintf(d->path, MAX_PATH, "%s", d->save_path);
    d->saved_copy = 1;
    show_note(tr("Disk save copy created"));
    return 1;
failed:
    d->writable = 0;
    ui_error(tr("Could not create disk save copy in the selected folder; disk writes have been disabled."));
    return 0;
}
#endif

static void disk_flush(Drive *d, size_t off, size_t len)
{
    FILE *f;
    if (!d->writable || off + len > d->size) return;
#ifdef _WIN32
    if (!write_save_copy(d)) return;
#endif
    f = fopen(d->path, "r+b");
    if (!f || fseek(f, (long)off, SEEK_SET) != 0 || fwrite(d->img + off, 1, len, f) != len) {
        if (f) fclose(f);
#ifdef _WIN32
        d->writable = 0;
        ui_error(tr("Could not write the disk save copy; disk writes have been disabled."));
#endif
        return;
    }
    if (fclose(f) != 0) {
#ifdef _WIN32
        d->writable = 0;
        ui_error(tr("Could not write the disk save copy; disk writes have been disabled."));
#endif
    }
}

void drive_eject(int i)
{
    free(drv[i].img);
    memset(&drv[i], 0, sizeof drv[i]);
}

int drive_load(int i, const char *path)
{
    size_t sz;
    const char *load_path = path;
    char save_path[MAX_PATH] = "";
    int saved_copy = 0;
    u8 *b;
    int sides, tracks, geom;
 #ifdef _WIN32
    if (cfg.save_dir[0]) {
        if (is_save_copy_path(path)) {
            snprintf(save_path, sizeof save_path, "%s", path);
            saved_copy = 1;
        } else {
            DWORD attr;
            if (!make_save_path(path, save_path)) {
                ui_error(tr("Could not create a disk save path. Choose a shorter folder."));
                return 0;
            }
            attr = GetFileAttributesA(save_path);
            if (attr != INVALID_FILE_ATTRIBUTES) {
                if (attr & FILE_ATTRIBUTE_DIRECTORY) {
                    ui_error(tr("Could not read disk image."));
                    return 0;
                }
                load_path = save_path;
                saved_copy = 1;
            }
        }
    }
 #endif
    b = file_read(load_path, &sz);
    if (!b) { ui_error(tr("Could not read disk image.")); return 0; }
    if (sz < 256 || memcmp(b, "MFM_DISK", 8) != 0) {
        free(b);
        ui_error(tr("Unsupported disk image format (expected Oric MFM_DISK)."));
        return 0;
    }
    sides  = (int)(b[8]  | (b[9]  << 8) | (b[10] << 16) | (b[11] << 24));
    tracks = (int)(b[12] | (b[13] << 8) | (b[14] << 16) | (b[15] << 24));
    geom   = (int)(b[16] | (b[17] << 8) | (b[18] << 16) | (b[19] << 24));
    (void)geom;
    if (sides < 1 || sides > 2 || tracks < 1) { free(b); ui_error(tr("Invalid disk image header.")); return 0; }
    if (sz < 256 + (size_t)6400 * sides * tracks) {
        tracks = (int)((sz - 256) / ((size_t)6400 * sides));
        if (tracks < 1) { free(b); ui_error(tr("Truncated disk image.")); return 0; }
    }
    drive_eject(i);
    drv[i].img = b; drv[i].size = sz; drv[i].sides = sides; drv[i].tracks = tracks; drv[i].loaded = 1;
    snprintf(drv[i].path, MAX_PATH, "%s", load_path);
    snprintf(drv[i].source_path, MAX_PATH, "%s", path);
    snprintf(drv[i].save_path, MAX_PATH, "%s", save_path);
    drv[i].saved_copy = saved_copy;
#ifdef _WIN32
    {
        DWORD attr = GetFileAttributesA(load_path);
        drv[i].writable = cfg.writable_disks &&
            (saved_copy ? attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_READONLY) : 1);
    }
#else
    drv[i].writable = cfg.writable_disks;
#endif
    return 1;
}

void drive_update_save_paths(void)
{
#ifdef _WIN32
    int i;
    for (i = 0; i < 4; i++) {
        char path[MAX_PATH];
        if (!drv[i].loaded) continue;
        if (!cfg.save_dir[0]) {
            drv[i].save_path[0] = 0;
        } else if (is_save_copy_path(drv[i].source_path)) {
            snprintf(drv[i].save_path, MAX_PATH, "%s", drv[i].source_path);
        } else if (make_save_path(drv[i].source_path, path)) {
            snprintf(drv[i].save_path, MAX_PATH, "%s", path);
        } else {
            ui_error(tr("Could not create a disk save path. Choose a shorter folder."));
        }
    }
#endif
}

void fdc_reset(void)
{
    memset(&fdc, 0, sizeof fdc);
    fdc.type = 1; fdc.dirc = 1;
    disk_act = 0; click_env = 0;
}

static void fdc_finish(void)
{
    fdc_laststatus = (u8)(fdc.err | (fdc.lost ? 4 : 0));
    dbg_log("FDC fin cmd %02X  erreurs=%02X  octets transferes=%ld  piste physique %d", fdc.cmd, fdc_laststatus, fdc_nbytes, fdc.head[fdc.drive]);
    fdc.busy = 0; fdc.drq = 0; fdc.intrq = 1; fdc.state = F_IDLE;
}

static int index_pulse(void) { return (fdc.time % 200000) < 4000; }

static u8 fdc_status(void)
{
    Drive *d = &drv[fdc.drive];
    u8 s;
    if (fdc.type == 1) {
        s = fdc.err & 0x18;
        if (index_pulse()) s |= 2;
        if (fdc.head[fdc.drive] == 0) s |= 4;
        if (d->loaded) s |= 0x20;
        if (d->loaded && !d->writable) s |= 0x40;
    } else {
        s = fdc.err & 0x7C;
        if (fdc.drq) s |= 2;
    }
    if (fdc.busy) s |= 1;
    if (!d->loaded) s |= 0x80;
    return s;
}

static void fdc_sector_op(void)
{
    fdc.state = F_SEARCH; fdc.wait = 4000;
}

void fdc_cmd(u8 c)
{
    Drive *d = &drv[fdc.drive];
    int k = c >> 4;
    static const int steps[4] = { 3000, 6000, 10000, 15000 };
    fdc.cmd = c; fdc.intrq = 0;
    fdc_ncmd++; fdc_lastcmd = c;
    dbg_log("FDC cmd %02X (TR=%d SR=%d DR=%d) lecteur %d face %d tete %d  PC=%04X", c, fdc.trk, fdc.sec, fdc.dat,
            fdc.drive, fdc.side, fdc.head[fdc.drive], PC);
    if (k == 0xD) {                                     /* Force Interrupt */
        fdc.state = F_IDLE; fdc.busy = 0; fdc.drq = 0; fdc.type = 1;
        if (c & 8) fdc.intrq = 1;
        return;
    }
    if (fdc.busy) return;
    fdc.busy = 1; fdc.err = 0; fdc.lost = 0;
    if (k < 8) {                                        /* Type I */
        fdc.type = 1; fdc.drq = 0;
        fdc.upd = c & 0x10; fdc.verify = c & 4;
        fdc.stepcyc = steps[c & 3];
        fdc.t1steps = 0;
        if (k == 0) fdc.t1kind = 0;
        else if (k == 1) fdc.t1kind = 1;
        else {
            fdc.t1kind = 2; fdc.t1steps = 1;
            if (k >= 4 && k <= 5) fdc.dirc = 1;
            if (k >= 6) fdc.dirc = -1;
        }
        fdc.state = F_T1; fdc.wait = 1500;
        return;
    }
    fdc.type = 2; fdc.drq = 0; fdc.xpos = 0;
    fdc.multi = (c & 0x10) != 0;
    if (k == 8 || k == 9 || k == 0xA || k == 0xB) { fdc_sector_op(); return; }
    if (k == 0xC) {                                     /* Read Address */
        fdc.state = F_SEARCH; fdc.wait = 3000; return;
    }
    if (k == 0xE) { fdc_sector_op(); return; }          /* Read Track  */
    if (k == 0xF) {                                     /* Write Track */
        if (!d->writable || !trk_ptr(d, fdc.head[fdc.drive], fdc.side)) { fdc.err |= 0x40; fdc.state = F_FIN; fdc.wait = 100; return; }
        fdc.state = F_WT; fdc.drq = 1; fdc.wait = F_INF; fdc.wt_pos = 0; fdc.wt_prevf5 = 0;
        return;
    }
    fdc_finish();
}

static void fdc_search_done(void)
{
    Drive *d = &drv[fdc.drive];
    u8 *tp = trk_ptr(d, fdc.head[fdc.drive], fdc.side);
    SecInfo list[48];
    int n = tp ? scan_track(tp, list, 48) : 0, i, k = -1, len;
    int op = fdc.cmd >> 4;
    fdc.tp = tp;
    if (op == 0xC) {                                    /* Read Address */
        u16 crc = 0xFFFF;
        const u8 pre[4] = { 0xA1, 0xA1, 0xA1, 0xFE };
        if (!n) { fdc.err |= 0x10; fdc.state = F_FIN; fdc.wait = 150000; return; }
        i = fdc.ra_idx++ % n;
        fdc.xtmp[0] = list[i].t; fdc.xtmp[1] = list[i].s; fdc.xtmp[2] = list[i].n; fdc.xtmp[3] = list[i].sz;
        for (k = 0; k < 4; k++) crc = crc_upd(crc, pre[k]);
        for (k = 0; k < 4; k++) crc = crc_upd(crc, fdc.xtmp[k]);
        fdc.xtmp[4] = (u8)(crc >> 8); fdc.xtmp[5] = (u8)crc;
        fdc.sec = fdc.xtmp[0];
        fdc.xbuf = fdc.xtmp; fdc.xlen = 6; fdc.xpos = 0;
        fdc.state = F_RDATA; fdc.wait = 32;
        return;
    }
    if (op == 0xE) {                                    /* Read Track */
        if (!tp) { fdc.err |= 0x10; fdc.state = F_FIN; fdc.wait = 150000; return; }
        fdc.xbuf = tp; fdc.xlen = 6250; fdc.xpos = 0;
        fdc.state = F_RDATA; fdc.wait = 32;
        return;
    }
    for (i = 0; i < n; i++) if (list[i].t == fdc.trk && list[i].n == fdc.sec) { k = i; break; }
    if (k < 0) {
        char ids[200]; int q, o = 0;
        for (q = 0; q < n && o < 180; q++) o += snprintf(ids + o, sizeof ids - (size_t)o, " %d/%d", list[q].t, list[q].n);
        dbg_log("FDC secteur introuvable : demande piste %d secteur %d (tete en %d, face %d) ; IDs presents :%s",
                fdc.trk, fdc.sec, fdc.head[fdc.drive], fdc.side, n ? ids : " aucun");
        fdc.err |= 0x10; fdc.state = F_FIN; fdc.wait = 150000; return;
    }
    fdc.si = list[k];
    len = 128 << (fdc.si.sz & 3);
    if (op == 8 || op == 9) {
        fdc.xbuf = tp + fdc.si.datapos; fdc.xlen = len; fdc.xpos = 0;
        if (fdc.si.deleted) fdc.err |= 0x20;
        fdc.state = F_RDATA; fdc.wait = 32;
    } else {
        if (!d->writable) { fdc.err |= 0x40; fdc.state = F_FIN; fdc.wait = 100; return; }
        fdc.xlen = len; fdc.xpos = 0;
        fdc.state = F_WDATA; fdc.drq = 1; fdc.wait = F_INF;
    }
}

static void fdc_commit_sector(void)
{
    Drive *d = &drv[fdc.drive];
    u8 *dp = fdc.tp + fdc.si.datapos;
    u16 crc = 0xFFFF;
    int i;
    u8 mark = (fdc.cmd & 1) ? 0xF8 : 0xFB;
    memcpy(dp, fdc.xtmp, fdc.xlen);
    dp[-1] = mark;
    for (i = 0; i < 3; i++) crc = crc_upd(crc, 0xA1);
    crc = crc_upd(crc, mark);
    for (i = 0; i < fdc.xlen; i++) crc = crc_upd(crc, dp[i]);
    dp[fdc.xlen] = (u8)(crc >> 8); dp[fdc.xlen + 1] = (u8)crc;
    disk_flush(d, (size_t)(dp - 1 - d->img), (size_t)fdc.xlen + 3);
}

static void fdc_commit_track(void)
{
    Drive *d = &drv[fdc.drive];
    u8 *tp = trk_ptr(d, fdc.head[fdc.drive], fdc.side);
    int n = fdc.wt_pos > 6400 ? 6400 : fdc.wt_pos;
    if (!tp) return;
    memcpy(tp, fdc.xtmp, (size_t)n);
    if (n < 6400) memset(tp + n, 0x4E, (size_t)(6400 - n));
    disk_flush(d, (size_t)(tp - d->img), 6400);
}

static void fdc_write_data(u8 v)
{
    fdc.dat = v;
    if (fdc.state == F_WDATA && fdc.drq) {
        fdc.xtmp[fdc.xpos++] = v; fdc.drq = 0; fdc.wait = 32; disk_act = 20000;
    } else if (fdc.state == F_WT && fdc.drq) {
        int p = fdc.wt_pos;
        if (p < 6395) {
            if (v == 0xF5) {
                if (!fdc.wt_prevf5) fdc.wt_crc = 0xFFFF;
                fdc.xtmp[p++] = 0xA1; fdc.wt_crc = crc_upd(fdc.wt_crc, 0xA1);
            } else if (v == 0xF6) {
                fdc.xtmp[p++] = 0xC2;
            } else if (v == 0xF7) {
                fdc.xtmp[p++] = (u8)(fdc.wt_crc >> 8); fdc.xtmp[p++] = (u8)fdc.wt_crc;
            } else {
                fdc.xtmp[p++] = v; fdc.wt_crc = crc_upd(fdc.wt_crc, v);
            }
        }
        fdc.wt_prevf5 = (v == 0xF5);
        fdc.wt_pos = p; fdc.drq = 0; fdc.wait = 32; disk_act = 20000;
    }
}

static void fdc_t1_event(void)
{
    Drive *d = &drv[fdc.drive];
    int *h = &fdc.head[fdc.drive];
    int dir, maxt = 86;
    if (fdc.t1kind == 0) {
        if (*h > 0) { (*h)--; click_env = 1.0; disk_act = 20000; fdc.wait = fdc.stepcyc; return; }
        fdc.trk = 0;
    } else if (fdc.t1kind == 1) {
        if (fdc.trk != fdc.dat) {
            dir = fdc.dat > fdc.trk ? 1 : -1;
            fdc.dirc = dir;
            *h += dir; if (*h < 0) *h = 0; if (*h > maxt) *h = maxt;
            fdc.trk = (u8)(fdc.trk + dir);
            click_env = 1.0; disk_act = 20000;
            fdc.wait = fdc.stepcyc; return;
        }
    } else {
        if (fdc.t1steps > 0) {
            fdc.t1steps--;
            *h += fdc.dirc; if (*h < 0) *h = 0; if (*h > maxt) *h = maxt;
            if (fdc.upd) fdc.trk = (u8)(fdc.trk + fdc.dirc);
            click_env = 1.0; disk_act = 20000;
            fdc.wait = fdc.stepcyc; return;
        }
    }
    if (fdc.verify) {
        u8 *tp = trk_ptr(d, *h, fdc.side);
        SecInfo list[48];
        int n = tp ? scan_track(tp, list, 48) : 0, i, ok = 0;
        for (i = 0; i < n; i++) if (list[i].t == fdc.trk) ok = 1;
        if (!ok && d->loaded) fdc.err |= 0x10;
    }
    fdc_finish();
}

static void fdc_event(void)
{
    switch (fdc.state) {
    case F_T1: fdc_t1_event(); break;
    case F_SEARCH: fdc_search_done(); break;
    case F_RDATA:
        if (fdc.drq) fdc.lost = 1;
        fdc.dat = fdc.xbuf[fdc.xpos++]; fdc.drq = 1; disk_act = 20000; fdc_nbytes++;
        fdc.state = (fdc.xpos >= fdc.xlen) ? F_RDONE : F_RDATA;
        fdc.wait = 32;
        break;
    case F_RDONE:
        if (fdc.lost) fdc.err |= 4;
        if (fdc.multi && (fdc.cmd >> 4) <= 9) { fdc.sec++; fdc.state = F_SEARCH; fdc.wait = 2000; }
        else fdc_finish();
        break;
    case F_WDATA:
        if (fdc.xpos < fdc.xlen) { fdc.drq = 1; fdc.wait = F_INF; }
        else { fdc_commit_sector(); fdc_finish(); }
        break;
    case F_WT:
        if (fdc.wt_pos >= 6250) { fdc_commit_track(); fdc_finish(); }
        else { fdc.drq = 1; fdc.wait = F_INF; }
        break;
    case F_FIN: fdc_finish(); break;
    default: fdc.state = F_IDLE; break;
    }
}

void fdc_run(int n)
{
    fdc.time += n;
    if (fdc.state != F_IDLE) fdc_hot = 300000;
    else if (fdc_hot > 0) fdc_hot -= n;
    if (fdc.state == F_IDLE) return;
    fdc.wait -= n;
    while (fdc.state != F_IDLE && fdc.wait <= 0) fdc_event();
}

u8 fdc_read(int r)
{
    switch (r & 3) {
    case 0: fdc.intrq = 0; return fdc_status();
    case 1: return fdc.trk;
    case 2: return fdc.sec;
    default: fdc.drq = 0; return fdc.dat;
    }
}

void fdc_write(int r, u8 v)
{
    switch (r & 3) {
    case 0: fdc_cmd(v); break;
    case 1: fdc.trk = v; break;
    case 2: fdc.sec = v; break;
    default: fdc_write_data(v); break;
    }
}

int md_irq(void) { return disk_on && (md_ctl & 1) && fdc.intrq; }

void md_control(u8 v)
{
    dbg_log("Microdisc controle $314 <- %02X  (EPROM %s, BASIC %s, IRQ %s, lecteur %d, face %d, %s)  PC=%04X", v,
            (v & 0x02) ? "(masquee)" : ((v & 0x80) ? "off" : "ON"), (v & 0x02) ? "ROM" : "RAM", (v & 1) ? "on" : "off", (v >> 5) & 3, (v >> 4) & 1,
            (v & 8) ? "simple densite" : "double densite", PC);
    md_ctl = v;
    fdc.drive = (v >> 5) & 3;
    fdc.side = (v >> 4) & 1;
    paging_update();
}
