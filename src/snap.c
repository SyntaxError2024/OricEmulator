#include "snap.h"
#include "bus.h"
#include "cpu.h"
#include "via.h"
#include "ay.h"
#include "fdc.h"
#include "tape.h"
#include "ula.h"
#include "keyboard.h"
#include "audio.h"
#include "browser.h"
#include "render.h"
#include "machine.h"

char snap_list[MAX_SNAPS][MAX_PATH];
int snap_count;

static u32 crc_table[256];
u32 crc32_buf(u32 crc, const u8 *b, size_t n)
{
    size_t i;
    if (!crc_table[1]) {
        u32 k, c; int j;
        for (k = 0; k < 256; k++) { c = k; for (j = 0; j < 8; j++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_table[k] = c; }
    }
    crc = ~crc;
    for (i = 0; i < n; i++) crc = crc_table[(crc ^ b[i]) & 255] ^ (crc >> 8);
    return ~crc;
}

typedef struct { u8 *buf; size_t len, cap; u32 bits; int nb; } BitW;
static void bw_byte(BitW *w, u8 v)
{
    if (w->len >= w->cap) { w->cap = w->cap ? w->cap * 2 : 65536; w->buf = (u8 *)realloc(w->buf, w->cap); }
    w->buf[w->len++] = v;
}
static void bw_bits(BitW *w, u32 v, int n)
{
    w->bits |= v << w->nb; w->nb += n;
    while (w->nb >= 8) { bw_byte(w, (u8)w->bits); w->bits >>= 8; w->nb -= 8; }
}
static void bw_huff(BitW *w, u32 code, int n)
{
    u32 r = 0; int i;
    for (i = 0; i < n; i++) { r = (r << 1) | (code & 1); code >>= 1; }
    bw_bits(w, r, n);
}
static void bw_lit(BitW *w, int v)
{
    if (v < 144) bw_huff(w, 0x30 + (u32)v, 8);
    else if (v < 256) bw_huff(w, 0x190 + (u32)(v - 144), 9);
    else if (v < 280) bw_huff(w, (u32)(v - 256), 7);
    else bw_huff(w, 0xC0 + (u32)(v - 280), 8);
}
static void bw_match(BitW *w, int len, int dist)
{
    static const int lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const int le[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const int db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const int de[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    int c = 28, d = 29;
    while (lb[c] > len) c--;
    bw_lit(w, 257 + c);
    if (le[c]) bw_bits(w, (u32)(len - lb[c]), le[c]);
    while (db[d] > dist) d--;
    bw_huff(w, (u32)d, 5);
    if (de[d]) bw_bits(w, (u32)(dist - db[d]), de[d]);
}

static void deflate_fixed(BitW *w, const u8 *raw, size_t n, int row)
{
    size_t i = 0;
    bw_bits(w, 1, 1); bw_bits(w, 1, 2);
    while (i < n) {
        int best = 0, bd = 0, l;
        if (i >= 1) { l = 0; while (i + (size_t)l < n && l < 258 && raw[i + l] == raw[i + l - 1]) l++; if (l > best) { best = l; bd = 1; } }
        if (row > 1 && i >= (size_t)row) { l = 0; while (i + (size_t)l < n && l < 258 && raw[i + l] == raw[i + l - row]) l++; if (l > best) { best = l; bd = row; } }
        if (best >= 4) { bw_match(w, best, bd); i += (size_t)best; }
        else { bw_lit(w, raw[i]); i++; }
    }
    bw_lit(w, 256);
    if (w->nb) bw_bits(w, 0, 8 - w->nb);
}
static void put32(FILE *f, u32 v) { fputc((int)(v >> 24), f); fputc((int)(v >> 16) & 255, f); fputc((int)(v >> 8) & 255, f); fputc((int)v & 255, f); }
static void png_chunk(FILE *f, const char *type, const u8 *data, size_t n)
{
    u32 c = crc32_buf(0, (const u8 *)type, 4);
    put32(f, (u32)n); fwrite(type, 1, 4, f);
    if (n) { fwrite(data, 1, n, f); c = crc32_buf(c, data, n); }
    put32(f, c);
}

int png_save(const char *path, int scale)
{
    int W = VW * scale, H = VH * scale, x, y, k;
    size_t rowb = (size_t)W * 3 + 1, i, a = 1, b = 0;
    u8 *raw = (u8 *)malloc(rowb * (size_t)H), ihdr[13];
    BitW w;
    FILE *f;
    if (!raw) return 0;
    for (y = 0; y < H; y++) {
        u8 *r = raw + rowb * (size_t)y, prev[3] = { 0, 0, 0 };
        r[0] = 1;
        for (x = 0; x < W; x++) {
            u32 p = fb[y / scale][x / scale];
            u8 c[3];
            c[0] = (u8)(p >> 16); c[1] = (u8)(p >> 8); c[2] = (u8)p;
            for (k = 0; k < 3; k++) { r[1 + x * 3 + k] = (u8)(c[k] - prev[k]); prev[k] = c[k]; }
        }
    }
    for (i = 0; i < rowb * (size_t)H; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    memset(&w, 0, sizeof w);
    bw_byte(&w, 0x78); bw_byte(&w, 0x01);
    deflate_fixed(&w, raw, rowb * (size_t)H, (int)rowb);
    bw_byte(&w, (u8)(b >> 8)); bw_byte(&w, (u8)b); bw_byte(&w, (u8)(a >> 8)); bw_byte(&w, (u8)a);
    f = fopen(path, "wb");
    if (!f) { free(raw); free(w.buf); return 0; }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    ihdr[0] = (u8)(W >> 24); ihdr[1] = (u8)(W >> 16); ihdr[2] = (u8)(W >> 8); ihdr[3] = (u8)W;
    ihdr[4] = (u8)(H >> 24); ihdr[5] = (u8)(H >> 16); ihdr[6] = (u8)(H >> 8); ihdr[7] = (u8)H;
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_chunk(f, "IHDR", ihdr, 13);
    png_chunk(f, "IDAT", w.buf, w.len);
    png_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw); free(w.buf);
    return 1;
}

void game_name(char *out, int n)
{
    const char *src = "BASIC", *dot;
    char tmp[MAX_PATH];
    int i, o = 0;
    if (disk_on && drv[0].loaded) src = base_name(drv[0].path);
    else if (tape && tape_len && tape_name[0]) src = base_name(tape_name);
    snprintf(tmp, sizeof tmp, "%s", src);
    dot = strrchr(tmp, '.');
    if (dot && dot != tmp) tmp[dot - tmp] = 0;
    for (i = 0; tmp[i] && o < n - 1; i++) {
        char c = tmp[i];
        out[o++] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') ? c : '_';
    }
    out[o] = 0;
    if (!o) snprintf(out, (size_t)n, "BASIC");
}

int snap_save(const char *path)
{
    SnapHdr h;
    SnapMisc m;
    FILE *f;
    int i;
    u8 *sx = fdc.xbuf, *st = fdc.tp;
    int ss = fdc.state, sb = fdc.busy, sd = fdc.drq;
    memset(&h, 0, sizeof h); memset(&m, 0, sizeof m);
    memcpy(h.magic, "ORICSNAP", 8);
    h.ver = SNAP_VER; h.sz_via = (u32)sizeof via; h.sz_ay = (u32)sizeof ay; h.sz_fdc = (u32)sizeof fdc; h.sz_misc = (u32)sizeof m;
    h.rom_crc = crc32_buf(0, rom_basic, sizeof rom_basic);
    h.drom_crc = have_disk ? crc32_buf(0, rom_disk, (size_t)rom_disk_size) : 0;
    game_name(h.game, sizeof h.game);
    if (tape && tape_len) snprintf(h.tape, MAX_PATH, "%s", tape_name);
    for (i = 0; i < 4; i++) if (drv[i].loaded) snprintf(h.disk[i], MAX_PATH, "%s", drv[i].path);
    m.a = A; m.x = X; m.y = Y; m.s = S; m.p = P; m.pc = PC;
    m.nmi_pending = nmi_pending; m.disk_on = disk_on; m.md_ctl = md_ctl; m.tape_motor = tape_motor; m.kbd_row = kbd_row;
    m.vsync_lvl = vsync_lvl; m.hires_mode = hires_mode; m.next_sixty = next_sixty; m.frame_lines = frame_lines;
    m.vline = vline; m.vcyc = vcyc; m.pending_run = pending_run; m.frame_counter = frame_counter; m.tape_pos = (u32)tape_pos;
    f = fopen(path, "wb");
    if (!f) return 0;
    fwrite(&h, sizeof h, 1, f);
    fwrite(&m, sizeof m, 1, f);
    fwrite(ram, 1, sizeof ram, f);
    fwrite(&via, sizeof via, 1, f);
    fwrite(&ay, sizeof ay, 1, f);
    fdc.xbuf = NULL; fdc.tp = NULL; fdc.state = F_IDLE; fdc.busy = 0; fdc.drq = 0;
    fwrite(&fdc, sizeof fdc, 1, f);
    fdc.xbuf = sx; fdc.tp = st; fdc.state = ss; fdc.busy = sb; fdc.drq = sd;
    fclose(f);
    return 1;
}

int snap_load(const char *path)
{
    SnapHdr h;
    SnapMisc m;
    FILE *f = fopen(path, "rb");
    u8 *rb = NULL, *vb = NULL, *ab = NULL, *fb2 = NULL;
    int ok = 0, i;
    if (!f) { ui_error(tr("Snapshot unreadable.")); return 0; }
    if (fread(&h, sizeof h, 1, f) != 1 || memcmp(h.magic, "ORICSNAP", 8) != 0 || h.ver != SNAP_VER ||
        h.sz_via != sizeof via || h.sz_ay != sizeof ay || h.sz_fdc != sizeof fdc || h.sz_misc != sizeof m) {
        fclose(f); ui_error(tr("Invalid snapshot or created by another emulator version.")); return 0;
    }
    if (h.rom_crc != crc32_buf(0, rom_basic, sizeof rom_basic) ||
        (have_disk && h.drom_crc && h.drom_crc != crc32_buf(0, rom_disk, (size_t)rom_disk_size))) {
        fclose(f); ui_error(tr("This snapshot was created with different ROMs (BASIC or disk). Select the matching ROMs and try again.")); return 0;
    }
    rb = (u8 *)malloc(sizeof ram); vb = (u8 *)malloc(sizeof via); ab = (u8 *)malloc(sizeof ay); fb2 = (u8 *)malloc(sizeof fdc);
    if (rb && vb && ab && fb2 && fread(&m, sizeof m, 1, f) == 1 && fread(rb, 1, sizeof ram, f) == sizeof ram &&
        fread(vb, sizeof via, 1, f) == 1 && fread(ab, sizeof ay, 1, f) == 1 && fread(fb2, sizeof fdc, 1, f) == 1) ok = 1;
    fclose(f);
    if (!ok) { free(rb); free(vb); free(ab); free(fb2); ui_error(tr("Truncated snapshot.")); return 0; }

    if (h.tape[0] && (!tape || _stricmp(tape_name, h.tape) != 0)) tape_load(h.tape);
    for (i = 0; i < 4; i++)
        if (h.disk[i][0] && (!drv[i].loaded || _stricmp(drv[i].path, h.disk[i]) != 0)) drive_load(i, h.disk[i]);

    memcpy(ram, rb, sizeof ram); memcpy(&via, vb, sizeof via); memcpy(&ay, ab, sizeof ay); memcpy(&fdc, fb2, sizeof fdc);
    free(rb); free(vb); free(ab); free(fb2);
    fdc.xbuf = NULL; fdc.tp = NULL; fdc.state = F_IDLE; fdc.busy = 0; fdc.drq = 0;
    A = m.a; X = m.x; Y = m.y; S = m.s; P = m.p; PC = m.pc;
    nmi_pending = m.nmi_pending; disk_on = m.disk_on && have_disk && drv[0].loaded; md_ctl = m.md_ctl;
    tape_motor = m.tape_motor; kbd_row = m.kbd_row; vsync_lvl = m.vsync_lvl;
    hires_mode = m.hires_mode; next_sixty = m.next_sixty; frame_lines = m.frame_lines; vline = m.vline; vcyc = m.vcyc;
    pending_run = m.pending_run; frame_counter = m.frame_counter;
    if (tape && m.tape_pos <= tape_len) tape_pos = m.tape_pos;
    paging_update();
    via_update_irq();
    kbd_clear();
    gen_state = 0; tape_in = 0; tq_len = tq_pos = 0; tq_delay = 0; tape_act = 0; fdc_hot = 0; frame_done = 0;
    periph_acc = 0; ay_acc = 0; mix_sum = mix_n = 0; out_phase = 0; ring_r = ring_w = 0;
    machine_running = 1; vram = ram; mode = MODE_RUN; boot_turbo = 0;
    return 1;
}

#ifdef _WIN32
typedef void (WINAPI *PFN_COTASKMEMFREE)(LPVOID);
static int choose_folder(const char *title, char *out)
{
    BROWSEINFOA bi;
    char disp[MAX_PATH];
    LPITEMIDLIST pidl;
    int ok;
    HMODULE ole;
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = hwnd; bi.pszDisplayName = disp; bi.lpszTitle = title; bi.ulFlags = BIF_RETURNONLYFSDIRS;
    pidl = SHBrowseForFolderA(&bi);
    if (!pidl) return 0;
    ok = SHGetPathFromIDListA(pidl, out) ? 1 : 0;
    ole = LoadLibraryA("ole32.dll");
    if (ole) { PFN_COTASKMEMFREE fr = (PFN_COTASKMEMFREE)GetProcAddress(ole, "CoTaskMemFree"); if (fr) fr(pidl); }
    return ok && out[0];
}

static void ensure_dir(const char *path)
{
    char tmp[MAX_PATH];
    size_t i;
    snprintf(tmp, sizeof tmp, "%s", path);
    for (i = 1; tmp[i]; i++)
        if (tmp[i] == '\\' || tmp[i] == '/') { char c = tmp[i]; tmp[i] = 0; CreateDirectoryA(tmp, NULL); tmp[i] = c; }
    CreateDirectoryA(tmp, NULL);
}

static void stamp_now(char *out, int n)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(out, (size_t)n, "%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

void choose_storage_folder(int kind)
{
    char chosen[MAX_PATH];
    const char *title, *message;
    char *destination;
    switch (kind) {
    case PATH_SCREENSHOTS:
        title = tr("Screenshot folder");
        message = tr("Screenshot folder updated");
        destination = cfg.shot_dir;
        break;
    case PATH_SNAPSHOTS:
        title = tr("Snapshot folder");
        message = tr("Snapshot folder updated");
        destination = cfg.snap_dir;
        break;
    case PATH_DISK_SAVES:
        title = tr("Disk save copies folder");
        message = tr("Disk save folder updated; future disk writes will use it.");
        destination = cfg.save_dir;
        break;
    default:
        return;
    }
    if (!choose_folder(title, chosen)) return;
    snprintf(destination, MAX_PATH, "%s", chosen);
    if (kind == PATH_DISK_SAVES) drive_update_save_paths();
    settings_save();
    show_note(message);
}

void do_screenshot(void)
{
    char game[64], ts[32], path[MAX_PATH * 2];
    if (!cfg.shot_dir[0]) {
        char chosen[MAX_PATH];
        if (!choose_folder(tr("Screenshot folder"), chosen)) return;
        snprintf(cfg.shot_dir, MAX_PATH, "%s", chosen);
        settings_save();
    }
    ensure_dir(cfg.shot_dir);
    game_name(game, sizeof game); stamp_now(ts, sizeof ts);
    snprintf(path, sizeof path, "%s\\%s_%s.png", cfg.shot_dir, game, ts);
    if (png_save(path, (sx >= 1 && sx <= 10) ? sx : 1)) show_note(tr("Screenshot saved"));
    else { cfg.shot_dir[0] = 0; settings_save(); ui_error(tr("Could not save screenshot; the selected folder is invalid.")); }
}

static int snap_cmp(const void *a, const void *b) { return strcmp((const char *)b, (const char *)a); }

void snap_scan(void)
{
    static char all[256][MAX_PATH];
    char game[64], pat[MAX_PATH * 2];
    int n = 0, i;
    size_t want;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    snap_count = 0;
    game_name(game, sizeof game);
    want = strlen(game) + 1 + 15 + 4;
    snprintf(pat, sizeof pat, "%s\\%s_*.osn", cfg.snap_dir, game);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { if (n < 256 && strlen(fd.cFileName) == want) snprintf(all[n++], MAX_PATH, "%s", fd.cFileName); } while (FindNextFileA(h, &fd));
    FindClose(h);
    qsort(all, (size_t)n, MAX_PATH, snap_cmp);
    for (i = 0; i < n && i < MAX_SNAPS; i++) snprintf(snap_list[snap_count++], MAX_PATH, "%s\\%s", cfg.snap_dir, all[i]);
}

void do_snapshot_save(void)
{
    char game[64], ts[32], path[MAX_PATH * 2];
    if (mode != MODE_RUN) { show_note(tr("Start a program before saving a snapshot.")); return; }
    ensure_dir(cfg.snap_dir);
    game_name(game, sizeof game); stamp_now(ts, sizeof ts);
    snprintf(path, sizeof path, "%s\\%s_%s.osn", cfg.snap_dir, game, ts);
    if (snap_save(path)) show_note(tr("Snapshot saved"));
    else ui_error(tr("Could not save snapshot to the selected folder."));
}

void do_snapshot_load(const char *path)
{
    if (snap_load(path)) { kbd_clear(); show_note(tr("Snapshot loaded")); }
}

void do_snapshot_load_last(void)
{
    snap_scan();
    if (snap_count) do_snapshot_load(snap_list[0]);
    else show_note(tr("No snapshots for this game"));
}
#endif
