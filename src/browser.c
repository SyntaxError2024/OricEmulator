#include "browser.h"
#include "bus.h"
#include "cpu.h"
#include "ula.h"
#include "fdc.h"
#include "tape.h"
#include "audio.h"
#include "keyboard.h"
#include "machine.h"
#include "render.h"

int mode = MODE_NOROM;
int boot_turbo;
int paused;

char rom_list[MAX_ROMS][MAX_PATH];
int rom_count;

typedef struct { char name[MAX_PATH]; int dir, kind; } Ent;
static Ent *ents;
static int nent, nalloc, bsel, btop;
static char bdir[MAX_PATH], bmsg[64], blast[MAX_PATH];
static int saved_hires;
#define LIST_ROWS 21

static int find_in_dirs(const char *name, char *out)
{
    static const char *sub[] = { "", "roms\\", "rom\\", "ROMS\\", "ROM\\" };
    int i;
    for (i = 0; i < 5; i++) {
        FILE *f;
        snprintf(out, MAX_PATH, "%s\\%s%s", exe_dir, sub[i], name);
        f = fopen(out, "rb");
        if (f) { fclose(f); return 1; }
    }
    return 0;
}

static int rom_load_basic(const char *path)
{
    size_t n;
    u8 *b = file_read(path, &n);
    if (!b || n < 8192) { free(b); return 0; }
    memset(rom_basic, 0xFF, sizeof rom_basic);
    if (n >= 16384) memcpy(rom_basic, b + (n - 16384), 16384);
    else memcpy(rom_basic + (16384 - n), b, n);
    free(b);
    have_basic = 1;
    {
        char low[MAX_PATH];
        size_t k;
        snprintf(low, sizeof low, "%s", base_name(path));
        for (k = 0; low[k]; k++) if (low[k] >= 'A' && low[k] <= 'Z') low[k] = (char)(low[k] + 32);
        rom_is_azerty = strstr(low, "azerty") != NULL;
    }
    detect_hook();
    return 1;
}

static int rom_load_disk(const char *path)
{
    size_t n;
    u8 *b = file_read(path, &n);
    if (!b || n < 512 || n > 65536) { free(b); return 0; }
    if (n > 8192) { memcpy(rom_disk, b + (n - 8192), 8192); rom_disk_size = 8192; }
    else { memcpy(rom_disk, b, n); rom_disk_size = (int)n; }
    dbg_log("ROM disque chargee : %s (%u octets dans le fichier, %d utilises)", path, (unsigned)n, rom_disk_size);
    have_disk = 1;
    free(b);
    return 1;
}

int rom_assign(const char *path)
{
    size_t n;
    u8 *b = file_read(path, &n);
    free(b);
    if (!b) return 0;
    if (n >= 16384) return rom_load_basic(path) ? 1 : 0;
    return rom_load_disk(path) ? 2 : 0;
}

void roms_init(void)
{
    char p[MAX_PATH];
    static const char *names[] = { "atmos.rom", "basic11b.rom", "basic11.rom", "oric1.rom", NULL };
    static const char *dn[] = { "dos.rom", "microdis.rom", "microdisc.rom", NULL };
    int i;
    have_basic = 0; have_disk = 0; rom_disk_size = 0;
    if (cfg.rom[0] && rom_load_basic(cfg.rom)) { }
    else {
        cfg.rom[0] = 0;
        for (i = 0; names[i] && !have_basic; i++)
            if (find_in_dirs(names[i], p) && rom_load_basic(p)) snprintf(cfg.rom, MAX_PATH, "%s", p);
    }
    if (!(cfg.mdrom[0] && rom_load_disk(cfg.mdrom))) {
        cfg.mdrom[0] = 0;
        for (i = 0; dn[i] && !have_disk; i++)
            if (find_in_dirs(dn[i], p) && rom_load_disk(p)) snprintf(cfg.mdrom, MAX_PATH, "%s", p);
    }
}

int capture_font(void)
{
    int i;
    disk_on = 0; md_ctl = 0;
    machine_hard_reset();
    audio_muted = 1;
    for (i = 0; i < 200; i++) emu_frame();
    audio_muted = 0;
    memcpy(bram, ram, sizeof bram);
    return bram[0xB400 + 'A' * 8 + 1] != 0;
}

void rom_scan(void)
{
#ifdef _WIN32
    char pat[MAX_PATH + 16];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    rom_count = 0;
    snprintf(pat, sizeof pat, "%s\\roms\\*.rom", exe_dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        char path[MAX_PATH];
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        snprintf(path, sizeof path, "%s\\roms\\%s", exe_dir, fd.cFileName);
        if (_stricmp(path, cfg.mdrom) == 0) continue;
        if (rom_count < MAX_ROMS) snprintf(rom_list[rom_count++], MAX_PATH, "%s", path);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#endif
}

void switch_rom(const char *path)
{
    int had_disk = disk_on;
    if (rom_assign(path) != 1) { ui_error("ROM BASIC invalide (16384 octets attendus)."); return; }
    snprintf(cfg.rom, MAX_PATH, "%s", path);
    settings_save();
    capture_font();
    if (mode == MODE_BROWSER) { vram = bram; hires_mode = 0; machine_running = 0; browser_draw(); }
    else boot_machine(had_disk, 0);
}

static void ent_add(const char *name, int dir, int kind)
{
    if (nent >= nalloc) {
        nalloc = nalloc ? nalloc * 2 : 256;
        ents = (Ent *)realloc(ents, sizeof(Ent) * (size_t)nalloc);
    }
    snprintf(ents[nent].name, MAX_PATH, "%s", name);
    ents[nent].dir = dir; ents[nent].kind = kind;
    nent++;
}

static int ent_cmp(const void *a, const void *b)
{
    const Ent *x = (const Ent *)a, *y = (const Ent *)b;
    if (strcmp(x->name, "..") == 0) return -1;
    if (strcmp(y->name, "..") == 0) return 1;
    if (x->dir != y->dir) return y->dir - x->dir;
    return _stricmp(x->name, y->name);
}

static void browser_restore_sel(void)
{
    int i;
    bsel = 0; btop = 0;
    if (blast[0])
        for (i = 0; i < nent; i++)
            if (_stricmp(ents[i].name, blast) == 0) { bsel = i; break; }
    btop = bsel - LIST_ROWS / 2;
    if (btop > nent - LIST_ROWS) btop = nent - LIST_ROWS;
    if (btop < 0) btop = 0;
}

static void browser_scan(void)
{
    nent = 0; bsel = 0; btop = 0;
#ifdef _WIN32
    if (!bdir[0]) {
        DWORD m = GetLogicalDrives();
        int i;
        for (i = 0; i < 26; i++)
            if (m & (1u << i)) { char d[4] = { (char)('A' + i), ':', '\\', 0 }; ent_add(d, 1, 0); }
        browser_restore_sel();
        return;
    }
    {
        char pat[MAX_PATH + 4];
        WIN32_FIND_DATAA fd;
        HANDLE h;
        snprintf(pat, sizeof pat, "%s*", bdir);
        ent_add("..", 1, 0);
        h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
                if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ent_add(fd.cFileName, 1, 0);
                else if (has_ext(fd.cFileName, ".rom")) ent_add(fd.cFileName, 0, 1);
                else if (has_ext(fd.cFileName, ".dsk")) ent_add(fd.cFileName, 0, 2);
                else if (has_ext(fd.cFileName, ".tap")) ent_add(fd.cFileName, 0, 3);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
    qsort(ents, (size_t)nent, sizeof(Ent), ent_cmp);
    browser_restore_sel();
#endif
}

static void bput(int row, int ink, int paper, const char *s)
{
    u8 *p = &bram[0xBB80 + row * 40];
    int i, end = 0;
    p[0] = (u8)(16 + paper); p[1] = (u8)ink;
    for (i = 0; i < 38; i++) {
        char ch = ' ';
        if (!end && s[i]) { ch = s[i]; if ((unsigned char)ch < 32 || (unsigned char)ch > 126) ch = '?'; }
        else end = 1;
        p[2 + i] = (u8)ch;
    }
}

void browser_draw(void)
{
    char line[MAX_PATH + 16];
    int r, i;
    const char *rn = cfg.rom[0] ? base_name(cfg.rom) : "(aucune)";
    memset(&bram[0xBB80], 0x20, 1120);
    bput(0, 7, 4, " ORIC ATMOS  -  SELECTEUR DE FICHIERS");
    if (!bdir[0]) snprintf(line, sizeof line, "(lecteurs)");
    else {
        size_t n = strlen(bdir);
        if (n > 37) snprintf(line, sizeof line, "...%s", bdir + n - 34);
        else snprintf(line, sizeof line, "%s", bdir);
    }
    bput(1, 6, 0, line);
    bput(2, 4, 0, "--------------------------------------");
    for (r = 0; r < LIST_ROWS; r++) {
        i = btop + r;
        if (i >= nent) { bput(3 + r, 7, 0, ""); continue; }
        {
            Ent *e = &ents[i];
            int ink = e->dir ? 3 : (e->kind == 1 ? 2 : e->kind == 2 ? 6 : 5);
            const char *tag = e->dir ? "" : (e->kind == 1 ? "ROM" : e->kind == 2 ? "DSK" : "TAP");
            char nm[MAX_PATH + 4], full[MAX_PATH * 2];
            int isdef = 0;
            if (e->dir) snprintf(nm, sizeof nm, "[%s]", e->name); else snprintf(nm, sizeof nm, "%s", e->name);
            if (e->kind == 1) {
                snprintf(full, sizeof full, "%s%s", bdir, e->name);
                isdef = (_stricmp(full, cfg.rom) == 0);
            }
            snprintf(line, sizeof line, "%c%-31.31s %3s", isdef ? '*' : ' ', nm, tag);
            if (i == bsel) bput(3 + r, 0, 7, line); else bput(3 + r, ink, 0, line);
        }
    }
    bput(24, 4, 0, "--------------------------------------");
    snprintf(line, sizeof line, "ROM: %s", rn);
    bput(25, 2, 0, line);
    bput(26, 7, 0, "ENTREE:choisir  RETOUR:dossier parent");
    bput(27, 3, 0, bmsg[0] ? bmsg : "ECHAP:BASIC seul  F1:selecteur");
}

void browser_enter(void)
{
    if (mode != MODE_BROWSER) { saved_hires = hires_mode; }
    hires_mode = 0; vram = bram; mode = MODE_BROWSER;
    bmsg[0] = 0;
    if (bdir[0] && nent > 0 && bsel < nent)
        snprintf(blast, MAX_PATH, "%s", ents[bsel].name);
    if (!bdir[0]) {
        snprintf(blast, MAX_PATH, "%s", cfg.lastfile);
        snprintf(bdir, MAX_PATH, "%s", cfg.browse[0] ? cfg.browse : exe_dir);
        { size_t n = strlen(bdir); if (n && bdir[n - 1] != '\\') { bdir[n] = '\\'; bdir[n + 1] = 0; } }
    }
    browser_scan();
    browser_draw();
    update_title();
}

void browser_leave_resume(void)
{
    vram = ram; hires_mode = saved_hires; mode = MODE_RUN; update_title();
}

static void browser_parent(void)
{
    size_t n = strlen(bdir);
    if (!n) return;
    if (n == 3 && bdir[1] == ':') { snprintf(blast, MAX_PATH, "%s", bdir); bdir[0] = 0; return; }
    bdir[n - 1] = 0;
    {
        char *p = strrchr(bdir, '\\');
        snprintf(blast, MAX_PATH, "%s", p ? p + 1 : bdir);
        if (p) p[1] = 0; else bdir[0] = 0;
    }
}

static void browser_select(void)
{
    Ent *e;
    char path[MAX_PATH * 2];
    if (!nent) return;
    e = &ents[bsel];
    bmsg[0] = 0;
    if (e->dir) {
        blast[0] = 0;
        if (!strcmp(e->name, "..")) browser_parent();
        else if (!bdir[0]) snprintf(bdir, MAX_PATH, "%s", e->name);
        else { size_t n = strlen(bdir); snprintf(bdir + n, MAX_PATH - n, "%s\\", e->name); }
        snprintf(cfg.browse, MAX_PATH, "%s", bdir);
        browser_scan(); browser_draw();
        return;
    }
    snprintf(path, sizeof path, "%s%s", bdir, e->name);
    snprintf(cfg.browse, MAX_PATH, "%s", bdir);
    snprintf(cfg.lastfile, MAX_PATH, "%s", e->name);
    snprintf(blast, MAX_PATH, "%s", e->name);
    if (e->kind == 1) {
        int kind = rom_assign(path);
        if (kind == 1) {
            snprintf(cfg.rom, MAX_PATH, "%s", path);
            settings_save();
            capture_font();
            vram = bram; hires_mode = 0;
            machine_running = 0;
            snprintf(bmsg, sizeof bmsg, "ROM par defaut: %.30s", e->name);
        } else if (kind == 2) {
            snprintf(cfg.mdrom, MAX_PATH, "%s", path);
            settings_save();
            snprintf(bmsg, sizeof bmsg, "ROM disque: %.32s", e->name);
        } else snprintf(bmsg, sizeof bmsg, "ROM invalide");
        browser_draw();
    } else if (e->kind == 2) {
        if (!have_disk) { ui_error("ROM Microdisc (microdis.rom) introuvable."); return; }
        if (drive_load(0, path)) { settings_save(); boot_machine(1, 0); }
    } else {
        if (tape_load(path)) { settings_save(); boot_machine(0, 1); }
    }
}

void browser_jump(char ch)
{
    int i, n = nent;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    for (i = 1; i <= n; i++) {
        int k = (bsel + i) % n;
        char c0 = ents[k].name[0];
        if (c0 >= 'a' && c0 <= 'z') c0 = (char)(c0 - 32);
        if (c0 == ch) { bsel = k; break; }
    }
    if (bsel < btop) btop = bsel;
    if (bsel >= btop + LIST_ROWS) btop = bsel - LIST_ROWS + 1;
    browser_draw();
}

void browser_key(int sc)
{
    int n = nent;
    switch (sc) {
    case 0x48: case 0xE048: if (bsel > 0) bsel--; break;
    case 0x50: case 0xE050: if (bsel < n - 1) bsel++; break;
    case 0x49: case 0xE049: bsel -= LIST_ROWS - 1; if (bsel < 0) bsel = 0; break;
    case 0x51: case 0xE051: bsel += LIST_ROWS - 1; if (bsel > n - 1) bsel = n - 1; break;
    case 0xE047: bsel = 0; break;
    case 0xE04F: bsel = n - 1; break;
    case 0x1C: case 0xE01C: browser_select(); return;
    case 0x0E: case 0xE04B: browser_parent(); browser_scan(); browser_draw(); return;
    case 0x01:
        if (machine_running) browser_leave_resume();
        else boot_machine(0, 0);
        return;
    default: return;
    }
    if (bsel < btop) btop = bsel;
    if (bsel >= btop + LIST_ROWS) btop = bsel - LIST_ROWS + 1;
    browser_draw();
}
