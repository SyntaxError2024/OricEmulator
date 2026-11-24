#include "common.h"

const char *filter_names[NFILTERS] = {
    "Nearest (pixels nets)", "Bilinear", "Bicubic (Catmull-Rom)", "Scale2x", "Scale3x", "Eagle",
    "Lissage directionnel (maison)"
};

Config cfg;
char exe_dir[MAX_PATH], ini_path[MAX_PATH];
int dbg_on;
static int dbg_lines;
static FILE *dbg_f;

void dbg_log(const char *fmt, ...)
{
    va_list ap;
    if (!dbg_on || dbg_lines > 20000) return;
    if (!dbg_f) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s/oric.log", exe_dir);
        dbg_f = fopen(path, "w");
        if (!dbg_f) { dbg_on = 0; return; }
    }
    dbg_lines++;
    va_start(ap, fmt);
    vfprintf(dbg_f, fmt, ap);
    va_end(ap);
    fputc('\n', dbg_f);
    fflush(dbg_f);
}

#ifdef _WIN32
static int ini_int(const char *sec, const char *key, int def)
{
    char b[64], d[32];
    snprintf(d, sizeof d, "%d", def);
    GetPrivateProfileStringA(sec, key, d, b, sizeof b, ini_path);
    return (int)strtol(b, NULL, 0);
}
static void ini_str(const char *sec, const char *key, const char *def, char *out, int n)
{
    GetPrivateProfileStringA(sec, key, def, out, n, ini_path);
}
static void ini_put(const char *sec, const char *key, const char *val)
{
    WritePrivateProfileStringA(sec, key, val, ini_path);
}
#else
static int ini_int(const char *s, const char *k, int d) { (void)s; (void)k; return d; }
static void ini_str(const char *s, const char *k, const char *d, char *o, int n) { (void)s; (void)k; snprintf(o, n, "%s", d); }
static void ini_put(const char *s, const char *k, const char *v) { (void)s; (void)k; (void)v; }
#endif

static void ini_puti(const char *sec, const char *key, int v, int hex)
{
    char b[32];
    snprintf(b, sizeof b, hex ? "0x%02X" : "%d", v);
    ini_put(sec, key, b);
}

void settings_save(void)
{
    ini_put("Oric", "rom", cfg.rom);
    ini_put("Oric", "microdisc_rom", cfg.mdrom);
    ini_put("Oric", "browse_dir", cfg.browse);
    ini_put("Oric", "browse_file", cfg.lastfile);
    ini_puti("Oric", "start_in_browser", cfg.start_browser, 0);
    ini_puti("Oric", "fullscreen", cfg.fullscreen, 0);
    ini_puti("Video", "aspect_ratio_43", cfg.aspect_43, 0);
    ini_puti("Oric", "writable_disks", cfg.writable_disks, 0);
    ini_puti("Oric", "cpu_turbo", cfg.cpu_turbo, 0);
    ini_puti("Oric", "fast_tape", cfg.fast_tape, 0);
    ini_puti("Oric", "fast_disk", cfg.fast_disk, 0);
    ini_puti("Keys", "fast_load", cfg.k_fast, 1);
    ini_puti("Keys", "pause", cfg.k_pause, 1);
    ini_puti("Keys", "screenshot", cfg.k_shot, 1);
    ini_puti("Keys", "snapshot_save", cfg.k_snap, 1);
    ini_puti("Keys", "snapshot_load_last", cfg.k_snapload, 1);
    ini_put("Paths", "screenshots", cfg.shot_dir);
    ini_put("Paths", "snapshots", cfg.snap_dir);
    ini_puti("Debug", "log", dbg_on, 0);
    ini_puti("Oric", "cpu_turbo_factor", cfg.cpu_mult, 0);
    ini_puti("Keys", "cpu_turbo", cfg.k_cputurbo, 1);
    ini_puti("Oric", "tape_hook_addr", cfg.hook, 0);
    ini_puti("Sound", "volume", cfg.volume, 0);
    ini_puti("Sound", "loading_sound", cfg.loadsnd, 0);
    ini_puti("Sound", "loading_volume", cfg.loadvol, 0);
    ini_put("Keys", "layout", cfg.azerty ? "azerty" : "qwerty");
    ini_puti("Keys", "hard_reset", cfg.k_hard, 1);
    ini_puti("Keys", "soft_reset_nmi", cfg.k_soft, 1);
    ini_puti("Keys", "browser", cfg.k_browser, 1);
    ini_puti("Keys", "turbo", cfg.k_turbo, 1);
    ini_puti("Keys", "tape_rewind", cfg.k_rewind, 1);
    ini_puti("Keys", "stats", cfg.k_stats, 1);
    ini_puti("Keys", "scanlines", cfg.k_scan, 1);
    ini_puti("Video", "scanlines", cfg.scanlines, 0);
    ini_puti("Video", "scanline_strength", cfg.scan_strength, 0);
    ini_put("Video", "renderer", cfg.renderer == 1 ? "d3d11" : cfg.renderer == 2 ? "gdi" : "auto");
    ini_puti("Video", "crt_glow", cfg.crt_glow, 0);
    ini_puti("Video", "filter", cfg.filter, 0);
    ini_puti("Keys", "filter", cfg.k_aa, 1);
    ini_puti("Video", "crt_flicker", cfg.crt_flicker, 0);
}

void settings_load(void)
{
    char t[32];
    ini_str("Oric", "rom", "", cfg.rom, MAX_PATH);
    ini_str("Oric", "microdisc_rom", "", cfg.mdrom, MAX_PATH);
    ini_str("Oric", "browse_dir", exe_dir, cfg.browse, MAX_PATH);
    ini_str("Oric", "browse_file", "", cfg.lastfile, MAX_PATH);
    cfg.start_browser  = ini_int("Oric", "start_in_browser", 1);
    cfg.fullscreen     = ini_int("Oric", "fullscreen", 0);
    cfg.aspect_43      = ini_int("Video", "aspect_ratio_43", 1);
    cfg.writable_disks = ini_int("Oric", "writable_disks", 1);
    cfg.cpu_turbo      = ini_int("Oric", "cpu_turbo", 0);
    cfg.fast_tape      = ini_int("Oric", "fast_tape", 1);
    cfg.fast_disk      = ini_int("Oric", "fast_disk", 1);
    cfg.k_fast         = ini_int("Keys", "fast_load", 0x40);        /* F6  */
    cfg.k_pause        = ini_int("Keys", "pause", 0x41);            /* F7  */
    cfg.k_shot         = ini_int("Keys", "screenshot", 0x42);       /* F8  (Impr. ecran fonctionne aussi) */
    cfg.k_snap         = ini_int("Keys", "snapshot_save", 0xE052);  /* Inser */
    cfg.k_snapload     = ini_int("Keys", "snapshot_load_last", 0xE047);   /* Debut */
    ini_str("Paths", "screenshots", "", cfg.shot_dir, MAX_PATH);
    {
        char def[MAX_PATH];
        snprintf(def, sizeof def, "%s/snapshots", exe_dir);
        ini_str("Paths", "snapshots", def, cfg.snap_dir, MAX_PATH);
    }
    dbg_on             = ini_int("Debug", "log", 0);
    cfg.cpu_mult       = ini_int("Oric", "cpu_turbo_factor", 4);
    if (cfg.cpu_mult < 2) cfg.cpu_mult = 2;
    if (cfg.cpu_mult > 64) cfg.cpu_mult = 64;
    cfg.k_cputurbo     = ini_int("Keys", "cpu_turbo", 0x3F);        /* F5  */
    cfg.hook           = ini_int("Oric", "tape_hook_addr", 0);
    cfg.volume         = ini_int("Sound", "volume", 80);
    cfg.loadsnd        = ini_int("Sound", "loading_sound", 1);
    cfg.loadvol        = ini_int("Sound", "loading_volume", 25);
    ini_str("Keys", "layout", "qwerty", t, sizeof t);
    cfg.azerty         = (_stricmp(t, "azerty") == 0);
    cfg.k_hard         = ini_int("Keys", "hard_reset", 0x58);      /* F12 */
    cfg.k_soft         = ini_int("Keys", "soft_reset_nmi", 0x57);  /* F11 */
    cfg.k_browser      = ini_int("Keys", "browser", 0x3B);         /* F1  */
    cfg.k_turbo        = ini_int("Keys", "turbo", 0x44);           /* F10 */
    cfg.k_rewind       = ini_int("Keys", "tape_rewind", 0x3D);     /* F3  */
    cfg.k_scan         = ini_int("Keys", "scanlines", 0x3C);       /* F2  */
    cfg.scanlines      = ini_int("Video", "scanlines", 0);
    cfg.scan_strength  = ini_int("Video", "scanline_strength", 55);
    ini_str("Video", "renderer", "auto", t, sizeof t);
    cfg.renderer       = (_stricmp(t, "gdi") == 0) ? 2 : (_stricmp(t, "d3d11") == 0) ? 1 : 0;
    cfg.crt_glow       = ini_int("Video", "crt_glow", 40);
    cfg.filter         = ini_int("Video", "filter", -1);
    if (cfg.filter < 0) cfg.filter = ini_int("Video", "antialias", 0) ? 1 : 0;
    if (cfg.filter >= NFILTERS) cfg.filter = 0;
    cfg.k_aa           = ini_int("Keys", "filter", ini_int("Keys", "antialias", 0x3E));   /* F4  */
    cfg.crt_flicker    = ini_int("Video", "crt_flicker", 35);
    if (cfg.crt_glow < 0) cfg.crt_glow = 0;
    if (cfg.crt_glow > 100) cfg.crt_glow = 100;
    if (cfg.crt_flicker < 0) cfg.crt_flicker = 0;
    if (cfg.crt_flicker > 100) cfg.crt_flicker = 100;
    if (cfg.scan_strength < 0) cfg.scan_strength = 0;
    if (cfg.scan_strength > 100) cfg.scan_strength = 100;
    if (cfg.k_rewind == cfg.k_scan) cfg.k_rewind = 0x3D;
    cfg.k_stats        = ini_int("Keys", "stats", 0x43);           /* F9  */
    if (cfg.volume < 0) cfg.volume = 0;
    if (cfg.volume > 100) cfg.volume = 100;
    if (cfg.loadvol < 0) cfg.loadvol = 0;
    if (cfg.loadvol > 100) cfg.loadvol = 100;
    settings_save();
}

u8 *file_read(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    u8 *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    b = (u8 *)malloc(n ? (size_t)n : 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); fclose(f); return NULL; }
    fclose(f);
    *size = (size_t)n;
    return b;
}

const char *base_name(const char *p)
{
    const char *a = strrchr(p, '\\'), *b = strrchr(p, '/');
    if (b > a) a = b;
    return a ? a + 1 : p;
}

int has_ext(const char *name, const char *ext)
{
    const char *d = strrchr(name, '.');
    return d && _stricmp(d, ext) == 0;
}
