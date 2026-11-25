#ifndef BROWSER_H
#define BROWSER_H

#include "common.h"

enum { MODE_NOROM, MODE_RUN, MODE_BROWSER };
extern int mode;
extern int boot_turbo;
extern int paused;

#define MAX_ROMS 24
extern char rom_list[MAX_ROMS][MAX_PATH];
extern int rom_count;

int  capture_font(void);
void roms_init(void);
int  rom_assign(const char *path);
void rom_scan(void);
void switch_rom(const char *path);

/* Analyse des sous-fichiers (exposition pour les tests) */
void parse_tap_subs(const char *path);
void parse_dsk_subs(const char *path);
extern int bnsub;
extern int binfo_sel;

void browser_enter(void);
void browser_leave_resume(void);
void browser_draw(void);
void browser_key(int sc);
void browser_jump(char ch);

#endif /* BROWSER_H */
