#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <math.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#define COBJMACROS
#include <d3d11.h>
#include <dxgi.h>
#else
#include <strings.h>
#define MAX_PATH 260
#define _stricmp strcasecmp
#endif

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t   s8;

#define NFILTERS 7

enum { APP_LANG_ENGLISH, APP_LANG_FRENCH };

typedef struct {
    char rom[MAX_PATH];        /* ROM BASIC par defaut (vide = recherche auto)   */
    char mdrom[MAX_PATH];      /* ROM Microdisc                                   */
    char browse[MAX_PATH];     /* dernier dossier du selecteur                    */
    char lastfile[MAX_PATH];   /* dernier fichier choisi dans ce dossier           */
    int  start_browser;        /* 1 = demarrer sur le selecteur                   */
    int  fullscreen;
    int  aspect_43;            /* 1 = format 4:3 (CRT), 0 = 1:1 (Pixel-Perfect)   */
    int  volume;               /* 0..100                                          */
    int  loadsnd;              /* son de chargement K7/disquette                  */
    int  loadvol;              /* 0..100 (volume du son de chargement, faible)    */
    int  azerty;               /* 1 = lettres selon legendes AZERTY               */
    int  writable_disks;
    int  hook;                 /* adresse du vecteur lecture octet K7, 0 = auto   */
    int  k_hard, k_soft, k_browser, k_turbo, k_rewind, k_stats, k_scan;   /* scancodes */
    int  scanlines, scan_strength;   /* effet CRT (F2) et sa force 0..100 */
    int  crt_glow, crt_flicker;      /* halo 0..100, scintillement 0..100 */
    int  filter, k_aa;               /* filtre de mise a l'echelle (F4 = suivant) */
    int  fast_tape, fast_disk, k_fast;   /* acceleration K7 / disquette (F6 : les deux) */
    int  k_pause, k_shot, k_snap, k_snapload;   /* pause, capture d'ecran, snapshot */
    char shot_dir[MAX_PATH], snap_dir[MAX_PATH], save_dir[MAX_PATH], tape_dir[MAX_PATH];  /* output folders */
    int  language;
    int  renderer;                   /* 0 = auto (GPU si possible), 1 = Direct3D 11, 2 = GDI (CPU) */
    int  cpu_turbo, cpu_mult, k_cputurbo;   /* turbo CPU a cadence IRQ d'origine (F5), facteur */
} Config;

extern Config cfg;
extern char exe_dir[MAX_PATH], ini_path[MAX_PATH];
extern int dbg_on;

void dbg_log(const char *fmt, ...);
const char *tr(const char *english);
const char *filter_name(int filter);
void ui_error(const char *msg);
void settings_load(void);
void settings_save(void);
u8 *file_read(const char *path, size_t *size);
const char *base_name(const char *p);
int has_ext(const char *name, const char *ext);

#endif /* COMMON_H */
