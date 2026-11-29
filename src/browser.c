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

#ifdef _WIN32
#include <shellapi.h>
#endif

int mode = MODE_NOROM;
int boot_turbo;
int paused;

char rom_list[MAX_ROMS][MAX_PATH];
int rom_count;

/* -----------------------------------------------------------------------
 * Police Oric extraite statiquement de atmos.rom (offset 0x3C78)
 * 96 caracteres (0x20..0x7F), 8 octets chacun (bits 5..0 = pixels)
 * ----------------------------------------------------------------------- */
static const u8 browser_font[96][8] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x08, 0x08, 0x08, 0x08, 0x08, 0x00, 0x08, 0x00}, /* '!' */
    {0x14, 0x14, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00}, /* '"' */
    {0x14, 0x14, 0x3E, 0x14, 0x3E, 0x14, 0x14, 0x00}, /* '#' */
    {0x08, 0x1E, 0x28, 0x1C, 0x0A, 0x3C, 0x08, 0x00}, /* '$' */
    {0x30, 0x32, 0x04, 0x08, 0x10, 0x26, 0x06, 0x00}, /* '%' */
    {0x10, 0x28, 0x28, 0x10, 0x2A, 0x24, 0x1A, 0x00}, /* '&' */
    {0x08, 0x08, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00}, /* '\'' */
    {0x08, 0x10, 0x20, 0x20, 0x20, 0x10, 0x08, 0x00}, /* '(' */
    {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08, 0x00}, /* ')' */
    {0x08, 0x2A, 0x1C, 0x08, 0x1C, 0x2A, 0x08, 0x00}, /* '*' */
    {0x00, 0x08, 0x08, 0x3E, 0x08, 0x08, 0x00, 0x00}, /* '+' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x08, 0x10}, /* ',' */
    {0x00, 0x00, 0x00, 0x3E, 0x00, 0x00, 0x00, 0x00}, /* '-' */
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00}, /* '.' */
    {0x00, 0x02, 0x04, 0x08, 0x10, 0x20, 0x00, 0x00}, /* '/' */
    {0x1C, 0x22, 0x26, 0x2A, 0x32, 0x22, 0x1C, 0x00}, /* '0' */
    {0x08, 0x18, 0x08, 0x08, 0x08, 0x08, 0x1C, 0x00}, /* '1' */
    {0x1C, 0x22, 0x02, 0x04, 0x08, 0x10, 0x3E, 0x00}, /* '2' */
    {0x3E, 0x02, 0x04, 0x0C, 0x02, 0x22, 0x1C, 0x00}, /* '3' */
    {0x04, 0x0C, 0x14, 0x24, 0x3E, 0x04, 0x04, 0x00}, /* '4' */
    {0x3E, 0x20, 0x3C, 0x02, 0x02, 0x22, 0x1C, 0x00}, /* '5' */
    {0x0C, 0x10, 0x20, 0x3C, 0x22, 0x22, 0x1C, 0x00}, /* '6' */
    {0x3E, 0x02, 0x04, 0x08, 0x10, 0x10, 0x10, 0x00}, /* '7' */
    {0x1C, 0x22, 0x22, 0x1C, 0x22, 0x22, 0x1C, 0x00}, /* '8' */
    {0x1C, 0x22, 0x22, 0x1E, 0x02, 0x04, 0x18, 0x00}, /* '9' */
    {0x00, 0x00, 0x08, 0x00, 0x00, 0x08, 0x00, 0x00}, /* ':' */
    {0x00, 0x00, 0x08, 0x00, 0x00, 0x08, 0x08, 0x10}, /* ';' */
    {0x04, 0x08, 0x10, 0x20, 0x10, 0x08, 0x04, 0x00}, /* '<' */
    {0x00, 0x00, 0x3E, 0x00, 0x3E, 0x00, 0x00, 0x00}, /* '=' */
    {0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10, 0x00}, /* '>' */
    {0x1C, 0x22, 0x04, 0x08, 0x08, 0x00, 0x08, 0x00}, /* '?' */
    {0x1C, 0x22, 0x2A, 0x2E, 0x2C, 0x20, 0x1E, 0x00}, /* '@' */
    {0x08, 0x14, 0x22, 0x22, 0x3E, 0x22, 0x22, 0x00}, /* 'A' */
    {0x3C, 0x22, 0x22, 0x3C, 0x22, 0x22, 0x3C, 0x00}, /* 'B' */
    {0x1C, 0x22, 0x20, 0x20, 0x20, 0x22, 0x1C, 0x00}, /* 'C' */
    {0x3C, 0x22, 0x22, 0x22, 0x22, 0x22, 0x3C, 0x00}, /* 'D' */
    {0x3E, 0x20, 0x20, 0x3C, 0x20, 0x20, 0x3E, 0x00}, /* 'E' */
    {0x3E, 0x20, 0x20, 0x3C, 0x20, 0x20, 0x20, 0x00}, /* 'F' */
    {0x1E, 0x20, 0x20, 0x20, 0x26, 0x22, 0x1E, 0x00}, /* 'G' */
    {0x22, 0x22, 0x22, 0x3E, 0x22, 0x22, 0x22, 0x00}, /* 'H' */
    {0x1C, 0x08, 0x08, 0x08, 0x08, 0x08, 0x1C, 0x00}, /* 'I' */
    {0x02, 0x02, 0x02, 0x02, 0x02, 0x22, 0x1C, 0x00}, /* 'J' */
    {0x22, 0x24, 0x28, 0x30, 0x28, 0x24, 0x22, 0x00}, /* 'K' */
    {0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x3E, 0x00}, /* 'L' */
    {0x22, 0x36, 0x2A, 0x2A, 0x22, 0x22, 0x22, 0x00}, /* 'M' */
    {0x22, 0x22, 0x32, 0x2A, 0x26, 0x22, 0x22, 0x00}, /* 'N' */
    {0x1C, 0x22, 0x22, 0x22, 0x22, 0x22, 0x1C, 0x00}, /* 'O' */
    {0x3C, 0x22, 0x22, 0x3C, 0x20, 0x20, 0x20, 0x00}, /* 'P' */
    {0x1C, 0x22, 0x22, 0x22, 0x2A, 0x24, 0x1A, 0x00}, /* 'Q' */
    {0x3C, 0x22, 0x22, 0x3C, 0x28, 0x24, 0x22, 0x00}, /* 'R' */
    {0x1C, 0x22, 0x20, 0x1C, 0x02, 0x22, 0x1C, 0x00}, /* 'S' */
    {0x3E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x00}, /* 'T' */
    {0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x1C, 0x00}, /* 'U' */
    {0x22, 0x22, 0x22, 0x22, 0x22, 0x14, 0x08, 0x00}, /* 'V' */
    {0x22, 0x22, 0x22, 0x2A, 0x2A, 0x36, 0x22, 0x00}, /* 'W' */
    {0x22, 0x22, 0x14, 0x08, 0x14, 0x22, 0x22, 0x00}, /* 'X' */
    {0x22, 0x22, 0x14, 0x08, 0x08, 0x08, 0x08, 0x00}, /* 'Y' */
    {0x3E, 0x02, 0x04, 0x08, 0x10, 0x20, 0x3E, 0x00}, /* 'Z' */
    {0x1E, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1E, 0x00}, /* '[' */
    {0x00, 0x20, 0x10, 0x08, 0x04, 0x02, 0x00, 0x00}, /* '\\' */
    {0x3C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x3C, 0x00}, /* ']' */
    {0x08, 0x14, 0x2A, 0x08, 0x08, 0x08, 0x08, 0x00}, /* '^' */
    {0x0E, 0x10, 0x10, 0x10, 0x3C, 0x10, 0x3E, 0x00}, /* '_' */
    {0x0C, 0x12, 0x2D, 0x29, 0x29, 0x2D, 0x12, 0x0C}, /* '`' */
    {0x00, 0x00, 0x1C, 0x02, 0x1E, 0x22, 0x1E, 0x00}, /* 'a' */
    {0x20, 0x20, 0x3C, 0x22, 0x22, 0x22, 0x3C, 0x00}, /* 'b' */
    {0x00, 0x00, 0x1E, 0x20, 0x20, 0x20, 0x1E, 0x00}, /* 'c' */
    {0x02, 0x02, 0x1E, 0x22, 0x22, 0x22, 0x1E, 0x00}, /* 'd' */
    {0x00, 0x00, 0x1C, 0x22, 0x3E, 0x20, 0x1E, 0x00}, /* 'e' */
    {0x0C, 0x12, 0x10, 0x3C, 0x10, 0x10, 0x10, 0x00}, /* 'f' */
    {0x00, 0x00, 0x1C, 0x22, 0x22, 0x1E, 0x02, 0x1C}, /* 'g' */
    {0x20, 0x20, 0x3C, 0x22, 0x22, 0x22, 0x22, 0x00}, /* 'h' */
    {0x08, 0x00, 0x18, 0x08, 0x08, 0x08, 0x1C, 0x00}, /* 'i' */
    {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x24, 0x18}, /* 'j' */
    {0x20, 0x20, 0x22, 0x24, 0x38, 0x24, 0x22, 0x00}, /* 'k' */
    {0x18, 0x08, 0x08, 0x08, 0x08, 0x08, 0x1C, 0x00}, /* 'l' */
    {0x00, 0x00, 0x36, 0x2A, 0x2A, 0x2A, 0x22, 0x00}, /* 'm' */
    {0x00, 0x00, 0x3C, 0x22, 0x22, 0x22, 0x22, 0x00}, /* 'n' */
    {0x00, 0x00, 0x1C, 0x22, 0x22, 0x22, 0x1C, 0x00}, /* 'o' */
    {0x00, 0x00, 0x3C, 0x22, 0x22, 0x3C, 0x20, 0x20}, /* 'p' */
    {0x00, 0x00, 0x1E, 0x22, 0x22, 0x1E, 0x02, 0x02}, /* 'q' */
    {0x00, 0x00, 0x2E, 0x30, 0x20, 0x20, 0x20, 0x00}, /* 'r' */
    {0x00, 0x00, 0x1E, 0x20, 0x1C, 0x02, 0x3C, 0x00}, /* 's' */
    {0x10, 0x10, 0x3C, 0x10, 0x10, 0x12, 0x0C, 0x00}, /* 't' */
    {0x00, 0x00, 0x22, 0x22, 0x22, 0x26, 0x1A, 0x00}, /* 'u' */
    {0x00, 0x00, 0x22, 0x22, 0x22, 0x14, 0x08, 0x00}, /* 'v' */
    {0x00, 0x00, 0x22, 0x22, 0x2A, 0x2A, 0x36, 0x00}, /* 'w' */
    {0x00, 0x00, 0x22, 0x14, 0x08, 0x14, 0x22, 0x00}, /* 'x' */
    {0x00, 0x00, 0x22, 0x22, 0x22, 0x1E, 0x02, 0x1C}, /* 'y' */
    {0x00, 0x00, 0x3E, 0x04, 0x08, 0x10, 0x3E, 0x00}, /* 'z' */
    {0x0E, 0x18, 0x18, 0x30, 0x18, 0x18, 0x0E, 0x00}, /* '{' */
    {0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08}, /* '|' */
    {0x38, 0x0C, 0x0C, 0x06, 0x0C, 0x0C, 0x38, 0x00}, /* '}' */
    {0x2A, 0x15, 0x2A, 0x15, 0x2A, 0x15, 0x2A, 0x15}, /* '~' */
    {0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F}, /* 0x7F */
};

/* -----------------------------------------------------------------------
 * CRC32 autonome (polynome IEEE 802.3 / zip : 0xEDB88320)
 * ----------------------------------------------------------------------- */
static u32 crc32_update(u32 crc, const u8 *p, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        u32 b = crc ^ p[i];
        int k;
        for (k = 0; k < 8; k++)
            b = (b >> 1) ^ (0xEDB88320u & (u32)(-(int)(b & 1)));
        crc = (crc >> 8) ^ b;
    }
    return crc;
}

static u32 crc32_buf(const u8 *p, size_t n)
{
    return crc32_update(0xFFFFFFFFu, p, n) ^ 0xFFFFFFFFu;
}

/* -----------------------------------------------------------------------
 * Structures et etat pour le panneau d'informations
 * ----------------------------------------------------------------------- */
typedef struct {
    char name[32];
    int  type;        /* 0=BASIC, 0x80=MC */
    int  autorun;     /* 1 si AUTO */
    int  start, end, size;
    u32  crc;         /* CRC32 des donnees du sous-fichier */
    int  tap_offset;  /* offset dans le .tap pour le boot direct */
} SubFile;

#define MAX_SUBS 64
static SubFile bsubs[MAX_SUBS];
int            bnsub;
static u32     bfile_crc;

/* Zone active : 0 = navigateur, 1 = panneau infos */
static int bzone;
int        binfo_sel;
static int binfo_top;
#define INFO_ROWS 11
u32 info_fb[INFO_FB_H][INFO_FB_W];

/* Etat du renommage inline */
static int  brename;
static char brename_buf[MAX_PATH];
static int  brename_len;

typedef struct { char name[MAX_PATH]; int dir, kind; } Ent;
static Ent *ents;
static int nent, nalloc, bsel, btop;
static char bdir[MAX_PATH], bmsg[64], blast[MAX_PATH];
static int saved_hires;
#define LIST_ROWS 15

/* -----------------------------------------------------------------------
 * Helpers
 * ----------------------------------------------------------------------- */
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

/* Convertit un nom hote en chaine affichable par la police Oric :
   remplace tout octet hors [0x20..0x7E] par '?' */
static void to_oric_name(const char *src, char *dst, int maxlen)
{
    int i;
    for (i = 0; i < maxlen - 1 && src[i]; i++) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = (c >= 0x20 && c <= 0x7E) ? (char)c : '?';
    }
    dst[i] = 0;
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
        rom_numpad_shift = rom_is_azerty && (rom_basic[0x3FA0] != '1' && rom_basic[0x3FE0] == '1');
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
    if (rom_assign(path) != 1) { ui_error(tr("Invalid BASIC ROM (expected 16384 bytes).")); return; }
    snprintf(cfg.rom, MAX_PATH, "%s", path);
    settings_save();
    capture_font();
    if (mode == MODE_BROWSER) { vram = bram; hires_mode = 0; machine_running = 0; browser_draw(); }
    else boot_machine(had_disk, 0);
}

/* -----------------------------------------------------------------------
 * Analyse des sous-fichiers .tap
 * ----------------------------------------------------------------------- */
void parse_tap_subs(const char *path)
{
    size_t n;
    u8 *data;
    size_t i;
    bnsub = 0;
    data = file_read(path, &n);
    if (!data) return;
    bfile_crc = crc32_buf(data, n);
    i = 0;
    while (i < n - 10 && bnsub < MAX_SUBS) {
        size_t j, name_start, k;
        int end_addr, start_addr, data_size;
        SubFile *sf;
        /* Cherche une sequence de sync 0x16...0x24 */
        if (data[i] != 0x16) { i++; continue; }
        j = i;
        while (j < n && data[j] == 0x16) j++;
        if (j >= n || data[j] != 0x24) { i = j; continue; }
        /* En-tete : 9 octets */
        if (j + 1 + 9 > n) break;
        sf = &bsubs[bnsub];
        sf->tap_offset = (int)i;
        sf->type    = data[j + 1 + 2];
        sf->autorun = (data[j + 1 + 3] == 0xC7 || data[j + 1 + 3] == 0x80) ? 1 : 0;
        end_addr    = (data[j + 1 + 4] << 8) | data[j + 1 + 5];
        start_addr  = (data[j + 1 + 6] << 8) | data[j + 1 + 7];
        sf->start   = start_addr;
        sf->end     = end_addr;
        sf->size    = end_addr - start_addr + 1;
        /* Nom (chaine nulle apres les 9 octets d'en-tete) */
        name_start = j + 1 + 9;
        k = name_start;
        while (k < n && data[k] != 0) k++;
        {
            size_t len = k - name_start;
            if (len >= sizeof sf->name) len = sizeof sf->name - 1;
            memcpy(sf->name, data + name_start, len);
            sf->name[len] = 0;
        }
        /* Avance apres les donnees et calcule le CRC32 du sous-fichier */
        data_size = sf->size;
        if (data_size < 0) data_size = 0;
        {
            size_t data_start = k + 1;
            size_t avail = (data_start < n) ? (n - data_start) : 0;
            size_t len = ((size_t)data_size <= avail) ? (size_t)data_size : avail;
            sf->crc = crc32_buf(data + data_start, len);
        }
        bnsub++;
        i = k + 1 + (size_t)data_size;
    }
    free(data);
}

/* -----------------------------------------------------------------------
 * Analyse du repertoire Sedoric d'un .dsk
 * Format : header MFM_DISK (256 oct), pistes de 6400 oct,
 *          repertoire sur piste 20 secteur 4 (chaine via oct[0..1])
 * ----------------------------------------------------------------------- */

/* Cherche un secteur dans une piste brute (retourne pointeur ou NULL) */
static const u8 *dsk_find_sector(const u8 *track, int sector_num)
{
    int i;
    for (i = 0; i < 6400 - 8; i++) {
        if (track[i] == 0xA1 && track[i+1] == 0xA1 && track[i+2] == 0xA1 && track[i+3] == 0xFE) {
            /* ID address mark : track, side, sector, size */
            int sec = track[i + 6];
            int j;
            if (sec != sector_num) { i += 7; continue; }
            /* Cherche data address mark 0xA1 0xA1 0xA1 0xFB */
            for (j = i + 8; j < 6400 - 4 - 256; j++) {
                if (track[j] == 0xA1 && track[j+1] == 0xA1 && track[j+2] == 0xA1 && track[j+3] == 0xFB)
                    return track + j + 4;
            }
        }
    }
    return NULL;
}

static const u8 *dsk_read_sector(const u8 *data, size_t n, int tracks, int sides, int raw_track, int sector_num)
{
    int side = (raw_track >> 7) & 1;
    int trk = raw_track & 0x7F;
    size_t track_off;
    const u8 *sec;
    if (side >= sides || trk >= tracks) return NULL;
    track_off = 256u + (size_t)6400u * (size_t)(tracks * side + trk);
    if (track_off + 6400u > n) return NULL;
    sec = dsk_find_sector(data + track_off, sector_num);
    if (!sec || sec + 256 > data + n) return NULL;
    return sec;
}

void parse_dsk_subs(const char *path)
{
    size_t n;
    u8 *data;
    int sides, tracks, track_num, sector_num, e;
    bnsub = 0;
    data = file_read(path, &n);
    if (!data) return;
    bfile_crc = crc32_buf(data, n);
    if (n < 256 || memcmp(data, "MFM_DISK", 8) != 0) { free(data); return; }
    sides  = (int)(data[8]  | (data[9]  << 8) | (data[10] << 16) | (data[11] << 24));
    tracks = (int)(data[12] | (data[13] << 8) | (data[14] << 16) | (data[15] << 24));
    if (sides < 1 || sides > 2 || tracks < 1) { free(data); return; }

    /* Repertoire Sedoric : piste 20, secteur 4 */
    track_num = 20;
    sector_num = 4;

    while (bnsub < MAX_SUBS) {
        const u8 *sec;
        int entry_count;

        if (track_num == 0 && sector_num == 0) break;
        sec = dsk_read_sector(data, n, tracks, sides, track_num, sector_num);
        if (!sec) break;

        /* oct[0..1] = prochain track/sector ; oct[2] = nbre d'entrees */
        entry_count = sec[2];
        (void)entry_count; /* on parcourt jusqu'au bout */
        for (e = 0; bnsub < MAX_SUBS; e++) {
            const u8 *entry = sec + 16 + e * 16;
            char name[10], ext[4];
            SubFile *sf;
            int i, dt, ds;
            const u8 *dsec;
            if (entry + 16 > sec + 256) break;
            /* Entree invalide : premier octet 0x00 ou 0xFF = fin */
            if (entry[0] == 0xFF || entry[0] == 0x00) break;
            /* Flags : bit 7 de entry[15] = supprime */
            if (entry[15] & 0x80) continue;

            sf = &bsubs[bnsub];
            /* Nom : 9 octets espace-paddes, extension : 3 octets */
            for (i = 0; i < 9; i++) name[i] = (entry[i] >= 0x20 && entry[i] <= 0x7E) ? (char)entry[i] : '?';
            name[9] = 0;
            /* Retire les espaces de fin */
            for (i = 8; i >= 0 && name[i] == ' '; i--) name[i] = 0;
            for (i = 0; i < 3; i++) ext[i] = (entry[9+i] >= 0x20 && entry[9+i] <= 0x7E) ? (char)entry[9+i] : '?';
            ext[3] = 0;
            for (i = 2; i >= 0 && ext[i] == ' '; i--) ext[i] = 0;
            if (ext[0])
                snprintf(sf->name, sizeof sf->name, "%s.%s", name, ext);
            else
                snprintf(sf->name, sizeof sf->name, "%s", name);
            sf->type    = 0;
            sf->autorun = 0;
            sf->size    = (int)entry[14]; /* repli en secteurs */
            sf->start   = 0;
            sf->end     = 0;
            sf->crc     = 0;
            sf->tap_offset = 0;

            /* Lecture du descripteur Sedoric pour debut/fin/type/auto/CRC */
            dt = entry[12];
            ds = entry[13];
            dsec = dsk_read_sector(data, n, tracks, sides, dt, ds);
            if (dsec && dsec[2] == 0xFF) {
                int nsec = dsec[10] | (dsec[11] << 8);
                int byte_size;
                size_t rem;
                u32 crc = 0xFFFFFFFFu;
                int desc_guard = 0;
                sf->type    = (dsec[3] & 0x80) ? 0 : 0x80;
                sf->autorun = (dsec[3] & 0x01) ? 1 : 0;
                sf->start   = dsec[4] | (dsec[5] << 8);
                sf->end     = dsec[6] | (dsec[7] << 8);
                byte_size   = (sf->end >= sf->start) ? (sf->end - sf->start + 1) : 0;
                if (byte_size > 0 && (nsec <= 0 || byte_size <= nsec * 256))
                    sf->size = byte_size;
                else if (nsec > 0)
                    sf->size = nsec * 256;
                rem = (size_t)sf->size;
                while (dsec && rem > 0 && desc_guard++ < 32) {
                    int idx;
                    for (idx = 12; idx + 1 < 256 && rem > 0; idx += 2) {
                        int st = dsec[idx], ss = dsec[idx + 1];
                        const u8 *fsec;
                        size_t chunk;
                        if ((st == 0 && ss == 0) || (st == 0xFF && ss == 0xFF)) break;
                        fsec = dsk_read_sector(data, n, tracks, sides, st, ss);
                        if (!fsec) break;
                        chunk = (rem > 256) ? 256 : rem;
                        crc = crc32_update(crc, fsec, chunk);
                        rem -= chunk;
                    }
                    dt = dsec[0]; ds = dsec[1];
                    if (dt == 0 && ds == 0) break;
                    dsec = dsk_read_sector(data, n, tracks, sides, dt, ds);
                }
                sf->crc = crc ^ 0xFFFFFFFFu;
            }
            bnsub++;
        }
        /* Chaine vers le secteur suivant */
        track_num  = sec[0];
        sector_num = sec[1];
        if (track_num == 0 && sector_num == 0) break;
    }
    free(data);
}

/* -----------------------------------------------------------------------
 * Dispatche l'analyse selon le type d'entree selectionnee
 * ----------------------------------------------------------------------- */
static void parse_subs(void)
{
    char path[MAX_PATH * 2];
    bnsub = 0; bfile_crc = 0;
    binfo_sel = 0; binfo_top = 0;
    if (!nent || bsel < 0 || bsel >= nent) return;
    if (ents[bsel].dir) return;
    snprintf(path, sizeof path, "%s%s", bdir, ents[bsel].name);
    if (ents[bsel].kind == 3) parse_tap_subs(path);
    else if (ents[bsel].kind == 2) parse_dsk_subs(path);
}

/* -----------------------------------------------------------------------
 * Gestion de la liste d'entrees
 * ----------------------------------------------------------------------- */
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
    parse_subs();
}

/* -----------------------------------------------------------------------
 * Affichage
 * ----------------------------------------------------------------------- */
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
    char line[MAX_PATH + 32];
    int r, i;
    memset(&bram[0xBB80], 0x20, 1120);

    /* Ligne 0 : en-tete */
    bput(0, 7, 4, tr(" ORIC ATMOS  -  FILE SELECTOR"));

    /* Ligne 1 : chemin */
    if (!bdir[0]) snprintf(line, sizeof line, "%s", tr("(drives)"));
    else {
        size_t n = strlen(bdir);
        char safe[MAX_PATH];
        to_oric_name(bdir, safe, sizeof safe);
        if (n > 37) snprintf(line, sizeof line, "...%s", safe + strlen(safe) - 34 < safe ? safe : safe + strlen(safe) - 34);
        else snprintf(line, sizeof line, "%s", safe);
    }
    bput(1, 6, 0, line);

    /* Ligne 2 : separateur */
    bput(2, 4, 0, "--------------------------------------");

    /* Lignes 3..17 : entrees (LIST_ROWS = 15) */
    for (r = 0; r < LIST_ROWS; r++) {
        char nm[MAX_PATH + 4], nm_safe[MAX_PATH + 4];
        i = btop + r;
        if (i >= nent) { bput(3 + r, 7, 0, ""); continue; }
        {
            Ent *e = &ents[i];
            int ink = e->dir ? 3 : (e->kind == 1 ? 2 : e->kind == 2 ? 6 : 5);
            const char *tag = e->dir ? "   " : (e->kind == 1 ? "ROM" : e->kind == 2 ? "DSK" : "TAP");
            int isdef = 0;
            to_oric_name(e->name, nm_safe, sizeof nm_safe);
            if (e->dir) snprintf(nm, sizeof nm, "[%s]", nm_safe);
            else snprintf(nm, sizeof nm, "%s", nm_safe);
            if (e->kind == 1) {
                char full[MAX_PATH * 2];
                snprintf(full, sizeof full, "%s%s", bdir, e->name);
                isdef = (_stricmp(full, cfg.rom) == 0);
            }
            snprintf(line, sizeof line, "%c%-31.31s %3s", isdef ? '*' : ' ', nm, tag);
            /* Focus : navigateur (bzone==0) inverse la selection */
            if (i == bsel)
                bput(3 + r, bzone == 0 ? 0 : 7, bzone == 0 ? 7 : 1, line);
            else
                bput(3 + r, ink, 0, line);
        }
    }

    /* Ligne 18 : separateur avant le panneau d'informations */
    bput(18, 4, 0, "--------------------------------------");
    browser_draw_info();

    /* Ligne 18 : message / statut / saisie rename */
    if (brename) {
        snprintf(line, sizeof line, tr("Rename: %s_"), brename_buf);
        bput(18, 3, 0, line);
    } else if (bmsg[0]) bput(18, 3, 0, bmsg);
}

/* Dessine un caractere de browser_font a sa taille d'origine (6x8) dans info_fb */
static void draw_orig_char(int x0, int y0, unsigned char ch, u32 fg)
{
    const u8 *g;
    int row, dx;
    if (ch < 32 || ch > 126) ch = '?';
    g = browser_font[ch - 32];
    for (row = 0; row < 8; row++) {
        u8 bits = g[row];
        for (dx = 0; dx < 6; dx++) {
            if ((bits >> (5 - dx)) & 1)
                info_fb[y0 + row][x0 + dx] = fg;
        }
    }
}

/* Dessine un caractere de browser_font en demi-taille (3x4) dans info_fb */
static void draw_small_char(int x0, int y0, unsigned char ch, u32 fg)
{
    const u8 *g;
    int row, dx;
    if (ch < 32 || ch > 126) ch = '?';
    g = browser_font[ch - 32];
    /* On echantillonne 1 ligne sur 2 (lignes 0,2,4,6) et 1 pixel sur 2 */
    for (row = 0; row < 4; row++) {
        u8 bits = g[row * 2];
        for (dx = 0; dx < 3; dx++) {
            /* bits 5,3,1 -> dx 0,1,2 (echantillonnage pair) */
            if ((bits >> (5 - dx * 2)) & 1)
                info_fb[y0 + row][x0 + dx] = fg;
        }
    }
}

void browser_draw_info(void)
{
    int r, y, x;
    for (y = 0; y < INFO_FB_H; y++)
        for (x = 0; x < INFO_FB_W; x++)
            info_fb[y][x] = pal[0];

    /* ---- px 0-7 : nom fichier + nb programmes en police normale ---- */
    {
        char info_line[160];
        int col;
        if (nent && bsel < nent && !ents[bsel].dir) {
            if (bnsub > 0)
                snprintf(info_line, sizeof info_line,
                    tr(" %s   %d program(s)   CRC32:%08lX"),
                    ents[bsel].name, bnsub, (unsigned long)bfile_crc);
            else {
                const char *hint =
                    (ents[bsel].kind == 3) ? tr(" (no .tap data)") :
                    (ents[bsel].kind == 2) ? tr(" (no .dsk data)") : "";
                snprintf(info_line, sizeof info_line,
                    " %s   %s%s", ents[bsel].name, tr("No subfiles"), hint);
            }
        } else {
            snprintf(info_line, sizeof info_line, "%s", tr(" select a file"));
        }
        for (col = 0; col < 80 && info_line[col]; col++)
            draw_orig_char(col * 6, 0, (unsigned char)info_line[col], pal[6]);
    }

    /* ---- px 8-15 : espace vide (deja noir) ---- */

    /* ---- px 16-23 : entete colonnes en police normale ---- */
    if (bnsub > 0) {
        const char *hdr = tr(" FILE                    TYPE   START  END   SIZE   AUTO  CRC32");
        int col;
        for (col = 0; col < 80 && hdr[col]; col++)
            draw_orig_char(col * 6, 16, (unsigned char)hdr[col], pal[6]);
    }

    /* ---- px 24-31 : espace vide (deja noir) ---- */

    /* ---- px 32-119 : liste des sous-fichiers (INFO_ROWS lignes de 8px) ---- */
    for (r = 0; r < INFO_ROWS; r++) {
        int idx = binfo_top + r;
        int is_sel = (bzone == 1 && idx == binfo_sel);
        u32 bg = is_sel ? pal[7] : pal[0];
        u32 fg = is_sel ? pal[0] : pal[7];
        int y0 = 32 + r * 8;
        int dy;
        for (dy = 0; dy < 8; dy++)
            for (x = 0; x < INFO_FB_W; x++)
                info_fb[y0 + dy][x] = bg;

        if (idx < bnsub) {
            SubFile *sf = &bsubs[idx];
            char sfname[32], line[96];
            int col;
            to_oric_name(sf->name, sfname, sizeof sfname);
            if ((nent && bsel < nent && ents[bsel].kind == 3) || sf->start || sf->end) {
                snprintf(line, sizeof line, " %-22.22s  %-5s  $%04X-$%04X  %5d  %-4s  %08lX",
                    sfname,
                    sf->type == 0x80 ? "MC   " : "BASIC",
                    sf->start, sf->end, sf->size,
                    sf->autorun ? "AUTO" : "    ",
                    (unsigned long)sf->crc);
            } else {
                snprintf(line, sizeof line, tr(" %-22.22s  %4d sectors                       %08lX"),
                    sfname, sf->size, (unsigned long)sf->crc);
            }
            for (col = 0; col < 80 && line[col]; col++)
                draw_orig_char(col * 6, y0, (unsigned char)line[col], fg);
        }
    }

    /* ---- px 120-127 : aide en police normale 8px, blanc=touche jaune=fonction ---- */
    {
        const char *help_nav  = tr(" ENTER:open  F2:rename  DEL:delete  TAB:info");
        const char *help_info = tr(" ENTER:run  Up/Down:nav.  TAB:back");
        const char *help = (bzone == 1) ? help_info : help_nav;
        int col;
        int in_key = 1; /* 1=avant ':', 0=apres ':' */
        for (col = 0; col < 80 && help[col]; col++) {
            u32 color;
            if (help[col] == ':') {
                in_key = 0;
                color = pal[7]; /* blanc sur ':' */
            } else if (!in_key && help[col] == ' ') {
                in_key = 1;
                color = pal[7]; /* espace blanc */
            } else {
                color = in_key ? pal[7] : pal[6]; /* blanc=touche  jaune=fonction */
            }
            draw_orig_char(col * 6, 120, (unsigned char)help[col], color);
        }
    }

    /* ---- px 128-135 : espace vide entre l'aide et la ROM ---- */

    /* ---- px 136-143 : ROM active en police normale 8px ---- */
    {
        char rom_line[64];
        int col;
        const char *rn = cfg.rom[0] ? base_name(cfg.rom) : "(aucune)";
        snprintf(rom_line, sizeof rom_line, tr("ROM in use: %.22s"), rn);
        for (col = 0; col < 80 && rom_line[col]; col++)
            draw_orig_char(col * 6, 136, (unsigned char)rom_line[col], pal[5]);
    }
}
/* -----------------------------------------------------------------------
 * Entree / sortie du navigateur
 * ----------------------------------------------------------------------- */
void browser_enter(void)
{
    int c;
    if (mode != MODE_BROWSER) { saved_hires = hires_mode; }
    hires_mode = 0; vram = bram; mode = MODE_BROWSER;
    bmsg[0] = 0; brename = 0; brename_len = 0; brename_buf[0] = 0;
    bzone = 0;

    /* Copie la police Oric statique dans bram pour un rendu independant de la ROM */
    for (c = 0; c < 96; c++) {
        int row;
        for (row = 0; row < 8; row++)
            bram[0xB400 + (c + 0x20) * 8 + row] = browser_font[c][row];
    }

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

/* -----------------------------------------------------------------------
 * Navigation dossier
 * ----------------------------------------------------------------------- */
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

/* -----------------------------------------------------------------------
 * Selection d'un fichier (Entree en zone navigateur)
 * ----------------------------------------------------------------------- */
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
            /* Restaure la police statique apres capture_font qui ecrase bram */
            {
                int c2, row;
                for (c2 = 0; c2 < 96; c2++)
                    for (row = 0; row < 8; row++)
                        bram[0xB400 + (c2 + 0x20) * 8 + row] = browser_font[c2][row];
            }
            machine_running = 0;
            snprintf(bmsg, sizeof bmsg, tr("Default ROM: %.30s"), e->name);
        } else if (kind == 2) {
            snprintf(cfg.mdrom, MAX_PATH, "%s", path);
            settings_save();
            snprintf(bmsg, sizeof bmsg, tr("Disk ROM: %.32s"), e->name);
        } else snprintf(bmsg, sizeof bmsg, "%s", tr("Invalid ROM."));
        browser_draw();
    } else if (e->kind == 2) {
        if (!have_disk) { ui_error(tr("ROM Microdisc (microdis.rom) not found.")); return; }
        if (drive_load(0, path)) { settings_save(); boot_machine(1, 0); }
    } else {
        if (tape_load(path)) { settings_save(); boot_machine(0, 1); }
    }
}

/* -----------------------------------------------------------------------
 * Lancement direct d'un sous-fichier .tap ou .dsk
 * ----------------------------------------------------------------------- */
static void boot_on_subfile(void)
{
    char path[MAX_PATH * 2];
    SubFile *sf;
    if (binfo_sel < 0 || binfo_sel >= bnsub) return;
    sf = &bsubs[binfo_sel];
    if (!nent || bsel >= nent || ents[bsel].dir) return;
    snprintf(path, sizeof path, "%s%s", bdir, ents[bsel].name);
    if (ents[bsel].kind == 3) {
        /* TAP : charge et positionne la tete sur le sous-fichier choisi */
        if (tape_load(path)) {
            snprintf(cfg.lastfile, MAX_PATH, "%s", ents[bsel].name);
            settings_save();
            pending_run = sf->type == 0 && !sf->autorun;
            boot_machine(0, 1);
            tape_pos = (size_t)sf->tap_offset;
        }
    } else if (ents[bsel].kind == 2) {
        char command[64];
        if (!have_disk) { ui_error(tr("ROM Microdisc (microdis.rom) not found.")); return; }
        if (!drive_load(0, path)) return;
        snprintf(cfg.lastfile, MAX_PATH, "%s", ents[bsel].name);
        settings_save();
        boot_machine(1, 0);
        snprintf(command, sizeof command, sf->type == 0x80 ? "LOAD\"%s\"\r" : "RUN\"%s\"\r", sf->name);
        type_str(command, 2400000);
    }
}

/* -----------------------------------------------------------------------
 * Renommage inline
 * ----------------------------------------------------------------------- */
static void rename_start(void)
{
    if (!nent || bsel >= nent || ents[bsel].dir) return;
    brename = 1;
    snprintf(brename_buf, sizeof brename_buf, "%s", ents[bsel].name);
    brename_len = (int)strlen(brename_buf);
    browser_draw();
}

static void rename_confirm(void)
{
#ifdef _WIN32
    char old_path[MAX_PATH * 2], new_path[MAX_PATH * 2];
    if (!brename || !brename_len) { brename = 0; browser_draw(); return; }
    snprintf(old_path, sizeof old_path, "%s%s", bdir, ents[bsel].name);
    snprintf(new_path, sizeof new_path, "%s%s", bdir, brename_buf);
    if (MoveFileA(old_path, new_path)) {
        snprintf(blast, MAX_PATH, "%s", brename_buf);
        snprintf(bmsg, sizeof bmsg, tr("Rename: %.34s"), brename_buf);
    } else {
        snprintf(bmsg, sizeof bmsg, "%s", tr("Rename failed"));
    }
#else
    char old_path[MAX_PATH * 2], new_path[MAX_PATH * 2];
    if (!brename || !brename_len) { brename = 0; browser_draw(); return; }
    snprintf(old_path, sizeof old_path, "%s%s", bdir, ents[bsel].name);
    snprintf(new_path, sizeof new_path, "%s%s", bdir, brename_buf);
    if (rename(old_path, new_path) == 0) {
        snprintf(blast, MAX_PATH, "%s", brename_buf);
        snprintf(bmsg, sizeof bmsg, tr("Rename: %.34s"), brename_buf);
    } else {
        snprintf(bmsg, sizeof bmsg, "%s", tr("Rename failed"));
    }
#endif
    brename = 0;
    browser_scan();
    browser_draw();
}

static void rename_cancel(void)
{
    brename = 0;
    browser_draw();
}

static void rename_char(char ch)
{
    if (!brename) return;
    if (ch == '\b' || ch == 8) {
        /* Retour arriere */
        if (brename_len > 0) { brename_buf[--brename_len] = 0; browser_draw(); }
        return;
    }
    if ((unsigned char)ch < 0x20 || (unsigned char)ch > 0x7E) return;
    if (brename_len < (int)sizeof(brename_buf) - 2) {
        brename_buf[brename_len++] = ch;
        brename_buf[brename_len]   = 0;
        browser_draw();
    }
}

/* -----------------------------------------------------------------------
 * Envoi a la corbeille
 * ----------------------------------------------------------------------- */
static void delete_to_trash(void)
{
    char path[MAX_PATH * 2];
    if (!nent || bsel >= nent || ents[bsel].dir) return;
    snprintf(path, sizeof path, "%s%s", bdir, ents[bsel].name);
#ifdef _WIN32
    {
        /* SHFileOperationA necessite une double terminaison nulle */
        char buf[MAX_PATH * 2 + 2];
        SHFILEOPSTRUCTA op;
        snprintf(buf, sizeof buf - 1, "%s", path);
        buf[strlen(buf) + 1] = 0; /* double null */
        memset(&op, 0, sizeof op);
        op.wFunc  = FO_DELETE;
        op.pFrom  = buf;
        op.fFlags = (FILEOP_FLAGS)(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT);
        if (SHFileOperationA(&op) == 0) {
            snprintf(bmsg, sizeof bmsg, tr("Deleted: %.32s"), ents[bsel].name);
        } else {
            snprintf(bmsg, sizeof bmsg, "%s", tr("Delete failed"));
        }
    }
#else
    /* Linux : suppression directe (pas de corbeille portable sans libgio) */
    if (remove(path) == 0)
        snprintf(bmsg, sizeof bmsg, tr("Deleted: %.32s"), ents[bsel].name);
    else
        snprintf(bmsg, sizeof bmsg, "%s", tr("Delete failed"));
#endif
    if (bsel > 0) bsel--;
    snprintf(blast, MAX_PATH, nent > 0 ? ents[bsel < nent ? bsel : 0].name : "");
    browser_scan();
    browser_draw();
}

/* -----------------------------------------------------------------------
 * Saut alphabetique
 * ----------------------------------------------------------------------- */
void browser_jump(char ch)
{
    int i, n;
    if (brename) { rename_char(ch); return; }
    if (bzone == 1) return;
    n = nent;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    for (i = 1; i <= n; i++) {
        int k = (bsel + i) % n;
        char c0 = ents[k].name[0];
        if (c0 >= 'a' && c0 <= 'z') c0 = (char)(c0 - 32);
        if (c0 == ch) { bsel = k; break; }
    }
    if (bsel < btop) btop = bsel;
    if (bsel >= btop + LIST_ROWS) btop = bsel - LIST_ROWS + 1;
    parse_subs();
    browser_draw();
}

/* -----------------------------------------------------------------------
 * Gestion des touches
 * ----------------------------------------------------------------------- */
void browser_key(int sc)
{
    int n = nent;

    /* Pendant le renommage, Entree/Echap sont captures ici */
    if (brename) {
        switch (sc) {
        case 0x1C: case 0xE01C: rename_confirm(); return;
        case 0x01:               rename_cancel();  return;
        default: return; /* les caracteres tapables arrivent via browser_jump */
        }
    }

    switch (sc) {

    /* ---- Navigation zone navigateur ---- */
    case 0x48: case 0xE048:
        if (bzone == 0) {
            if (bsel > 0) { bsel--; parse_subs(); }
        } else {
            if (binfo_sel > 0) { binfo_sel--; if (binfo_sel < binfo_top) binfo_top = binfo_sel; browser_draw(); return; }
        }
        break;
    case 0x50: case 0xE050:
        if (bzone == 0) {
            if (bsel < n - 1) { bsel++; parse_subs(); }
        } else {
            if (binfo_sel < bnsub - 1) { binfo_sel++; if (binfo_sel >= binfo_top + INFO_ROWS) binfo_top = binfo_sel - INFO_ROWS + 1; browser_draw(); return; }
        }
        break;
    case 0x49: case 0xE049:
        if (bzone == 0) { bsel -= LIST_ROWS - 1; if (bsel < 0) bsel = 0; parse_subs(); }
        break;
    case 0x51: case 0xE051:
        if (bzone == 0) { bsel += LIST_ROWS - 1; if (bsel > n - 1) bsel = n - 1; parse_subs(); }
        break;
    case 0xE047:
        if (bzone == 0) { bsel = 0; parse_subs(); }
        break;
    case 0xE04F:
        if (bzone == 0) { bsel = n - 1; parse_subs(); }
        break;

    /* ---- Entree ---- */
    case 0x1C: case 0xE01C:
        if (bzone == 1) { boot_on_subfile(); return; }
        browser_select();
        return;

    /* ---- Retour arriere / fleche gauche ---- */
    case 0x0E: case 0xE04B:
        if (bzone == 1) { bzone = 0; browser_draw(); return; }
        browser_parent(); browser_scan(); browser_draw();
        return;

    /* ---- Tab : basculer de zone ---- */
    case 0x0F:
        if (bnsub > 0 || (nent && bsel < nent && !ents[bsel].dir))
            bzone = !bzone;
        browser_draw();
        return;

    /* ---- F2 : renommer ---- */
    case 0x3C:
        rename_start();
        return;

    /* ---- DEL / suppr : corbeille (scancodes 0x53 et 0xE053) ---- */
    case 0x53: case 0xE053:
        if (bzone == 0) { delete_to_trash(); return; }
        return;

    /* ---- Echap ---- */
    case 0x01:
        if (bzone == 1) { bzone = 0; browser_draw(); return; }
        if (machine_running) browser_leave_resume();
        else boot_machine(0, 0);
        return;

    default: return;
    }

    /* Mise a jour de btop apres navigation dans la liste */
    if (bsel < btop) btop = bsel;
    if (bsel >= btop + LIST_ROWS) btop = bsel - LIST_ROWS + 1;
    browser_draw();
}
