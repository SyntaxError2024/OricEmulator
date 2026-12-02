#include "common.h"

Config cfg;
char exe_dir[MAX_PATH], ini_path[MAX_PATH];
int dbg_on;
static int dbg_lines;
static FILE *dbg_f;

typedef struct { const char *english, *french; } Translation;

static const Translation translations[] = {
    { "Nearest (sharp pixels)", "Au plus proche (pixels nets)" },
    { "Bilinear", "Bilineaire" },
    { "Bicubic (Catmull-Rom)", "Bicubique (Catmull-Rom)" },
    { "Scale2x", "Scale2x" },
    { "Scale3x", "Scale3x" },
    { "Eagle", "Eagle" },
    { "Directional smoothing (custom)", "Lissage directionnel (maison)" },
    { "File browser\tF1", "Selecteur de fichiers\tF1" },
    { "ROM (restarts the machine)", "ROM (redemarre la machine)" },
    { "No ROMs in roms\\", "Aucune ROM dans roms\\" },
    { "Hard reset\tF12", "Reinitialisation complete\tF12" },
    { "Soft reset (NMI)\tF11", "Reinitialisation logicielle (NMI)\tF11" },
    { "Rewind tape\tF3", "Rembobiner la K7\tF3" },
    { "Save snapshot\tInsert", "Enregistrer un snapshot\tInser" },
    { "Load last snapshot\tHome", "Recharger le dernier\tDebut" },
    { "No snapshots for this game", "Aucun snapshot pour ce jeu" },
    { "Language changed", "Langue modifiee" },
    { "Pause\tF7", "Pause\tF7" },
    { "Take screenshot (PNG)\tF8", "Capture d'ecran (PNG)\tF8" },
    { "Snapshots (latest for this game)", "Snapshots (derniers du jeu)" },
    { "Fullscreen\tAlt+Enter", "Plein ecran\tAlt+Entree" },
    { "Aspect ratio 4:3 (CRT)\tAlt+A", "Format 4:3 (CRT)\tAlt+A" },
    { "Window size", "Taille de la fenetre" },
    { "CRT effect (scanlines)\tF2", "Effet CRT (scanlines)\tF2" },
    { "   Glow", "   Luminescence" },
    { "   Flicker", "   Scintillement" },
    { "Scaling filter\tF4", "Filtre de mise a l'echelle\tF4" },
    { "GPU rendering (Direct3D 11)", "Rendu GPU (Direct3D 11)" },
    { "Volume", "Volume" },
    { "Tape/disk loading sound", "Son de chargement K7/disquette" },
    { "AZERTY keyboard layout", "Clavier AZERTY (legendes)" },
    { "CPU turbo (original IRQ rate)\tF5", "Turbo CPU (cadence IRQ d'origine)\tF5" },
    { "   CPU turbo factor", "   Facteur du turbo CPU" },
    { "Tape acceleration (instant loading)\tF6", "Acceleration K7 (chargement instantane)\tF6" },
    { "Disk acceleration (turbo during access)\tF6", "Acceleration disquette (turbo pendant les acces)\tF6" },
    { "Full turbo (everything accelerated)\tF10", "Turbo total (tout accelere)\tF10" },
    { "Statistics (title bar)\tF9", "Statistiques (barre de titre)\tF9" },
    { "Diagnostic log (oric.log)", "Journal de diagnostic (oric.log)" },
    { "Settings", "Parametres" },
    { "Language", "Langue" },
    { "English", "English" },
    { "French", "Francais" },
    { "Screenshots folder...", "Dossier des captures d'ecran..." },
    { "Snapshots folder...", "Dossier des snapshots..." },
    { "Disk save copies folder...", "Dossier des copies de disquettes..." },
    { "Quit", "Quitter" },
    { "Turbo: ON", "Turbo: ACTIF" },
    { "Turbo: OFF", "Turbo: DESACTIVE" },
    { "CPU turbo: %s (x%d)", "Turbo CPU: %s (x%d)" },
    { "ON", "ACTIF" },
    { "OFF", "DESACTIVE" },
    { "Paused", "PAUSE" },
    { "Resumed", "REPRISE" },
    { "Tape rewind", "K7 rembobinee" },
    { "Fast loading: ON", "Acces K7/Disque: RAPIDE" },
    { "Fast loading: OFF", "Acces K7/Disque: NORMAL" },
    { "Scanlines: ON", "Scanlines: ON" },
    { "Scanlines: OFF", "Scanlines: OFF" },
    { "Glow: ON", "Luminescence: ACTIF" },
    { "Glow: OFF", "Luminescence: DESACTIVE" },
    { "Flicker: ON", "Scintillement: ACTIF" },
    { "Flicker: OFF", "Scintillement: DESACTIVE" },
    { "Tape loading sound: ON", "Son de chargement: ACTIF" },
    { "Tape loading sound: OFF", "Son de chargement: DESACTIVE" },
    { "Keyboard: AZERTY", "Clavier: AZERTY" },
    { "Keyboard: QWERTY", "Clavier: QWERTY" },
    { "Statistics: ON", "Statistiques: ON" },
    { "Statistics: OFF", "Statistiques: OFF" },
    { "Volume: %d %%", "Volume : %d %%" },
    { "Filter: %s", "Filtre: %s" },
    { "CPU factor: x%d", "Facteur CPU: x%d" },
    { "ROM Atmos not found (atmos.rom, 16384 bytes).", "ROM Atmos introuvable (atmos.rom, 16384 octets)." },
    { "Place it next to oric.exe (or in roms\\) or drop a .rom file here.", "Placez-la a cote de oric.exe (ou dans roms\\) ou glissez un fichier .rom ici." },
    { "The ROM character set could not be read.", "La ROM semble invalide (jeu de caracteres introuvable)." },
    { "ROM Microdisc (microdis.rom) not found.", "ROM Microdisc (microdis.rom) introuvable." },
    { "Invalid ROM.", "ROM invalide." },
    { "Invalid BASIC ROM (expected 16384 bytes).", "ROM BASIC invalide (16384 octets attendus)." },
    { "Direct3D 11 is unavailable; keeping GDI rendering.", "Direct3D 11 indisponible : rendu GDI conserve." },
    { "Hard reset", "Reinitialisation complete" },
    { "Soft reset (NMI)", "Soft Reset (NMI)" },
    { "Tape acceleration: ON", "Turbo K7: ACTIF" },
    { "Tape acceleration: OFF", "Turbo K7: DESACTIVE" },
    { "Disk acceleration: ON", "Turbo Disque: ACTIF" },
    { "Disk acceleration: OFF", "Turbo Disque: DESACTIVE" },
    { "Screenshot folder updated", "Dossier des captures mis a jour" },
    { "Snapshot folder updated", "Dossier des snapshots mis a jour" },
    { "Disk save folder updated; future disk writes will use it.", "Dossier des copies mis a jour; les prochaines ecritures de disquette l'utiliseront." },
    { "Screenshot folder", "Dossier des captures d'ecran" },
    { "Snapshot folder", "Dossier des snapshots" },
    { "Disk save copies folder", "Dossier des copies de disquettes" },
    { "Snapshot unreadable.", "Snapshot illisible." },
    { "Invalid snapshot or created by another emulator version.", "Snapshot invalide ou cree par une autre version de l'emulateur." },
    { "This snapshot was created with different ROMs (BASIC or disk). Select the matching ROMs and try again.", "Ce snapshot a ete cree avec d'autres ROM (BASIC ou disque) : changez de ROM puis recommencez." },
    { "Truncated snapshot.", "Snapshot tronque." },
    { "Could not save screenshot; the selected folder is invalid.", "Impossible d'ecrire la capture : dossier invalide." },
    { "Screenshot saved", "Capture d'ecran enregistree" },
    { "Start a program before saving a snapshot.", "Snapshot : lancez d'abord un programme" },
    { "Snapshot saved", "Snapshot enregistre" },
    { "Could not save snapshot to the selected folder.", "Impossible d'ecrire le snapshot (dossier invalide ?)." },
    { "Snapshot loaded", "Snapshot charge" },
    { "Could not read disk image.", "Impossible de lire la disquette." },
    { "Unsupported disk image format (expected Oric MFM_DISK).", "Format de disquette non supporte (image Oric MFM_DISK requise)." },
    { "Invalid disk image header.", "En-tete de disquette invalide." },
    { "Truncated disk image.", "Image de disquette tronquee." },
    { "Could not read the tape (.tap).", "Impossible de lire la K7 (.tap)." },
    { "Tape image is too short or invalid.", "K7 trop courte ou invalide." },
    { "Could not create disk save copy in the selected folder; disk writes have been disabled.", "Impossible de creer une copie de la disquette; les ecritures ont ete desactivees." },
    { "Could not write the disk save copy; disk writes have been disabled.", "Impossible d'ecrire la copie de la disquette; les ecritures ont ete desactivees." },
    { "Could not create a disk save path. Choose a shorter folder.", "Chemin de sauvegarde trop long. Choisissez un dossier plus court." },
    { "Disk save copy created", "Copie de la disquette enregistree" },
    { "Oric Atmos - %s%s  [%s | F11 NMI | F12 reset | Alt+Enter fullscreen | filter: %s | renderer: %s]", "Oric Atmos - %s%s  [%s | F11 NMI | F12 reinitialiser | Alt+Entree plein ecran | filtre: %s | rendu: %s]" },
    { "file browser", "selecteur" },
    { "Zoom x%d (%dx%d)", "Zoom x%d (%dx%d)" },
    { "Zoom x%d\tAlt+%d   (%dx%d)", "Zoom x%d\tAlt+%d   (%dx%d)" },
    { "Zoom x%d   (%dx%d)", "Zoom x%d   (%dx%d)" },
    { " (%d parts)", " (%d parties)" },
    { " (TURBO)", " (TURBO)" },
    { " (CPU x%d)", " (CPU x%d)" },
    { " (PAUSED)", " (PAUSE)" },
    { "| %.2f MHz | %.0f fps | IRQ %.0f/s | NMI %ld | T1L=%04X ACR=%02X IER=%02X | PC=%04X mem=%d %s",
      "| %.2f MHz | %.0f img/s | IRQ %.0f/s | NMI %ld | T1L=%04X ACR=%02X IER=%02X | PC=%04X mem=%d %s" },
    { "| DISK ctl=%02X cmds=%ld last=%02X err=%02X bytes=%ld track=%d",
      "| DISQUE ctl=%02X cmds=%ld dernier=%02X err=%02X octets=%ld piste=%d" },
    { "Aspect ratio 4:3 (CRT)", "Format 4:3 (CRT)" },
    { "Aspect ratio 1:1 (Pixel-Perfect)", "Format 1:1 (Pixel-Perfect)" },
    { "Shader compilation failed (%s):\n%s", "Compilation du shader (%s) impossible :\n%s" },
    { "Oric", "Oric" },
    { "ERRO: %s\n", "ERREUR: %s\n" },
    { " ORIC ATMOS  -  FILE SELECTOR", " ORIC ATMOS  -  SELECTEUR DE FICHIERS" },
    { "(drives)", "(lecteurs)" },
    { "Rename: %s_", "Renommer: %s_" },
    { " FILE                    TYPE   START  END   SIZE   AUTO  CRC32", " FICHIER                 TYPE   DEBUT  FIN   TAILLE  AUTO  CRC32" },
    { "ROM in use: %.22s", "La rom utilisee: %.22s" },
    { " select a file", " selectionnez un fichier" },
    { "No subfiles", "aucun sous-fichier" },
    { " %-22.22s  %4d sectors                       %08lX", " %-22.22s  %4d sect.                       %08lX" },
    { " %s   %d program(s)   CRC32:%08lX", " %s   %d programme(s)   CRC32:%08lX" },
    { " (no .tap data)", " (pas de donnees .tap)" },
    { " (no .dsk data)", " (pas de donnees .dsk)" },
    { " ENTER:open  F2:rename  DEL:delete  TAB:info", " ENT:ouvrir  F2:renommer  DEL:poubelle  TAB:infos" },
    { " ENTER:run  Up/Down:nav.  TAB:back", " ENT:demarrer  Haut/Bas:nav.  TAB:retour" },
    { "Default ROM: %.30s", "ROM par defaut: %.30s" },
    { "Disk ROM: %.32s", "ROM disque: %.32s" },
    { "Rename: %.34s", "Renomme: %.34s" },
    { "Rename failed", "Echec du renommage" },
    { "Deleted: %.32s", "Supprime: %.32s" },
    { "Delete failed", "Echec de la suppression" },
};

const char *tr(const char *english)
{
    size_t i;
    if (cfg.language != APP_LANG_FRENCH) return english;
    for (i = 0; i < sizeof translations / sizeof translations[0]; i++)
        if (strcmp(english, translations[i].english) == 0)
            return translations[i].french;
    return english;
}

const char *filter_name(int filter)
{
    static const char *const names[NFILTERS] = {
        "Nearest (sharp pixels)", "Bilinear", "Bicubic (Catmull-Rom)", "Scale2x",
        "Scale3x", "Eagle", "Directional smoothing (custom)"
    };
    if (filter < 0 || filter >= NFILTERS) filter = 0;
    return tr(names[filter]);
}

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
    ini_put("Paths", "disk_saves", cfg.save_dir);
    ini_put("Paths", "tape_recordings", cfg.tape_dir);
    ini_put("Oric", "language", cfg.language == APP_LANG_FRENCH ? "french" : "english");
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
        snprintf(def, sizeof def, "%s/saves", exe_dir);
        ini_str("Paths", "disk_saves", def, cfg.save_dir, MAX_PATH);
        ini_str("Paths", "tape_recordings", def, cfg.tape_dir, MAX_PATH);
    }
    ini_str("Oric", "language", "english", t, sizeof t);
    cfg.language = (_stricmp(t, "french") == 0 || _stricmp(t, "fr") == 0) ? APP_LANG_FRENCH : APP_LANG_ENGLISH;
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
