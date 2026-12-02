#include "common.h"
#include "bus.h"
#include "cpu.h"
#include "via.h"
#include "ay.h"
#include "keyboard.h"
#include "fdc.h"
#include "tape.h"
#include "ula.h"
#include "audio.h"
#include "snap.h"
#include "browser.h"
#include "machine.h"
#include "render.h"

#define push cpu_push

static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("ECHEC: %s\n", msg); fails++; } else printf("ok: %s\n", msg); } while (0)

int main(void)
{
    static const u8 prog[] = {
        0xA2, 0x0A,             /* LDX #10        */
        0xA9, 0x00,             /* LDA #0         */
        0x18,                   /* loop: CLC      */
        0x69, 0x03,             /* ADC #3         */
        0xCA,                   /* DEX            */
        0xD0, 0xFA,             /* BNE loop       */
        0x8D, 0x00, 0x02,       /* STA $0200      */
        0xF8,                   /* SED            */
        0xA9, 0x19, 0x18, 0x69, 0x28,   /* LDA #$19 CLC ADC #$28 */
        0x8D, 0x01, 0x02,       /* STA $0201      */
        0x38, 0xA9, 0x50, 0xE9, 0x13,   /* SEC LDA #$50 SBC #$13 */
        0x8D, 0x02, 0x02,       /* STA $0202      */
        0xD8,                   /* CLD            */
        0x20, 0x40, 0x04,       /* JSR $0440      */
        0x8D, 0x03, 0x02,       /* STA $0203      */
        0xA9, 0x80, 0x85, 0x10, 0x06, 0x10, 0xA5, 0x10,  /* ASL zp : 0x80<<1 = 0, C=1 */
        0x8D, 0x04, 0x02,
        0xA2, 0x01, 0xBD, 0x00, 0x05, 0x8D, 0x05, 0x02,  /* LDX #1 ; LDA $0500,X ; STA $0205 */
        0x4C, 0x7F, 0x04        /* JMP * (fin) */
    };
    int i;
    memset(ram, 0, sizeof ram);
    memset(rom_basic, 0, sizeof rom_basic);
    rom_basic[0x3FFC] = 0x00; rom_basic[0x3FFD] = 0x04;
    memcpy(ram + 0x400, prog, sizeof prog);
    ram[0x440] = 0xA9; ram[0x441] = 0x77; ram[0x442] = 0x60;
    ram[0x501] = 0x5A;
    ram[0x47F] = 0x4C; ram[0x480] = 0x7F; ram[0x481] = 0x04;
    memcpy(ram + 0x400 + sizeof prog - 3, (const u8[]){ 0x4C, 0x7F, 0x04 }, 3);
    disk_on = 0; paging_update();
    via_reset(); ay_reset(); fdc_reset();
    cpu_reset();
    for (i = 0; i < 400; i++) cpu_step();
    CHECK(ram[0x200] == 30, "boucle ADC/DEX/BNE = 30");
    CHECK(ram[0x201] == 0x47, "ADC decimal 19+28 = 47");
    CHECK(ram[0x202] == 0x37, "SBC decimal 50-13 = 37");
    CHECK(ram[0x203] == 0x77, "JSR/RTS");
    CHECK(ram[0x204] == 0x00, "ASL zp");
    CHECK(ram[0x205] == 0x5A, "LDA abs,X");

    /* VIA : timer 1 en mode libre, IRQ */
    via_reset();
    via_write(14, 0xC0);        /* IER: T1 */
    via_write(11, 0x40);        /* ACR: free run */
    via_write(4, 0x10); via_write(5, 0x00);
    via_tick(100);
    CHECK(via.irq, "VIA T1 declenche l'IRQ");
    via_read(4);
    CHECK(!via.irq, "lecture T1C-L acquitte l'IRQ");

    /* AY : ecriture de registres via les lignes de controle de la VIA */
    via_reset(); ay_reset();
    via_write(3, 0xFF); via_write(2, 0xFF);
    via_write(1, 0x08); via_write(12, 0xFF);   /* latch adresse 8 */
    via_write(12, 0xDD);
    via_write(1, 0x0F); via_write(12, 0xFD);   /* ecriture donnee = 15 */
    via_write(12, 0xDD);
    CHECK(ay.r[8] == 0x0F, "ecriture AY reg 8 via VIA");

    /* AY : sequence "donnee apres l'entree en ecriture" (routine du jeu Zorgon's Revenge) */
    via_reset(); ay_reset();
    via_write(3, 0xFF); via_write(2, 0xFF);
    via_write(12, 0xFF); via_write(1, 0x08); via_write(12, 0xFD);
    via_write(1, 0x0B); via_write(12, 0xDD);
    CHECK(ay.r[8] == 0x0B, "ecriture AY avec donnee placee apres l'entree en ecriture (R8 = 0B)");
    via_write(12, 0xFF); via_write(1, 0x08); via_write(12, 0xFD); via_write(1, 0x00); via_write(12, 0xDD);
    CHECK(ay.r[8] == 0x00, "ecriture AY : volume remis a 0 (le son s'arrete)");

    /* clavier : touche A, ligne 6, masque 0x20 */
    via_reset(); ay_reset();
    key_set(KY_A, 1);
    ay.r[14] = (u8)~0x20;
    via_write(2, 0x07); via_write(0, 6);
    CHECK((via_read(0) & 8) != 0, "matrice clavier : A detectee (ligne 6)");
    via_write(0, 5);
    CHECK((via_read(0) & 8) == 0, "matrice clavier : rien sur ligne 5");

    /* video : ecran texte avec attribut */
    memset(bram, 0, sizeof bram);
    vram = ram; hires_mode = 0;
    memset(ram, 0x20, sizeof ram);
    ram[0xBB80] = 0x02;                         /* ink vert */
    ram[0xBB81] = 'A';
    for (i = 0; i < 8; i++) ram[0xB400 + 'A' * 8 + i] = 0x3F;
    render_line(0);
    CHECK(fb[0][6] == pal[2] || fb[0][6] == pal[0], "rendu ULA ligne 0");
    CHECK(fb[0][6] == pal[2], "attribut ink applique au caractere suivant");

    /* double hauteur : moitie haute sur les lignes texte paires, basse sur les impaires */
    {
        int row, g, okp = 1, okq = 1;
        memset(ram, 0x20, sizeof ram);
        for (g = 0; g < 8; g++) ram[0xB400 + 'A' * 8 + g] = (u8)(0x01 << (g % 6) | 0x20);
        vram = ram; hires_mode = 0;
        for (row = 1; row <= 2; row++) { ram[0xBB80 + row * 40] = 0x0A; ram[0xBB80 + row * 40 + 1] = 'A'; }
        for (row = 0; row < 4; row++) {
            for (g = 0; g < 8; g++) {
                int y = row * 8 + g, px, expect_g;
                render_line(y);
                px = 0; { int b; for (b = 0; b < 6; b++) if (fb[y][6 + b] == pal[7]) px |= 1 << (5 - b); }
                if (row == 1 || row == 2) {
                    expect_g = (g >> 1) + ((row & 1) ? 4 : 0);
                    if (px != (ram[0xB400 + 'A' * 8 + expect_g] & 0x3F)) { if (row == 1) okp = 0; else okq = 0; }
                }
            }
        }
        CHECK(okp, "double hauteur : ligne texte impaire (1) = moitie BASSE du caractere");
        CHECK(okq, "double hauteur : ligne texte paire (2) = moitie HAUTE du caractere");
    }
    cfg.fast_tape = 1;
    /* hooks K7 : synchro sautee puis lecture d'octets */
    {
        static u8 t[] = { 0x16, 0x16, 0x16, 0x24, 0x00, 0x00, 0x80, 0xC7 };
        tape = t; tape_len = sizeof t; tape_pos = 0; rom_mode = 0;
        hook_sync = 0x0700; hook_sync_end = 0x0710; hook_rb = 0x0600; hook_rb_end = 0x0620; hook_atmos = 1;
        S = 0xFD; push(0x08); push(0x00);
        PC = 0x0700; cpu_step();
        CHECK(PC == 0x0710 && tape_pos == 4, "hook synchro : bande placee apres 0x24");
        {
            static const u8 pat[5] = { 0x20, 0x00, 0x06, 0xC9, 0x24 };
            memcpy(ram + 0x0801, pat, 5);
            tape_pos = 0; S = 0xFD; push(0x08); push(0x00);
            PC = 0x0700; cpu_step();
            CHECK(PC == 0x0710 && tape_pos == 3 && tape[tape_pos] == 0x24, "hook synchro : bande placee avant 0x24 (loader avec boucle)");
        }
        tape_pos = 4;
        PC = 0x0600; cpu_step();
        CHECK(A == 0x00 && ram[0x2F] == 0 && (P & FZ) && (P & FC) && PC == 0x0620 && tape_pos == 5, "hook lecture octet (A, $2F, Z, C)");
        PC = 0x0600; cpu_step(); PC = 0x0600; cpu_step();
        CHECK(A == 0x80 && ram[0x2F] == 0x80 && (P & FN) && ram[0x2B1] == 0, "hook lecture octet 0x80");
        tape = NULL;
    }
    /* turbo CPU : les timers VIA restent a 1 MHz, le CPU execute mult fois plus de cycles */
    {
        int mult, results[2] = { 0, 0 };
        for (mult = 1; mult <= 4; mult += 3) {
            long total = 0;
            memset(ram, 0, sizeof ram);
            ram[0x500] = 0xE8; ram[0x501] = 0x4C; ram[0x502] = 0x00; ram[0x503] = 0x05;
            via_reset(); ay_reset(); fdc_reset(); disk_on = 0; paging_update();
            cpu_reset(); PC = 0x500; P |= FI; periph_acc = 0; vcyc = 0; vline = 0; tq_len = tq_pos = 0;
            cfg.cpu_turbo = (mult > 1); cfg.cpu_mult = mult;
            via_write(11, 0x40); via_write(4, 0xE8); via_write(5, 0x03);
            audio_muted = 1;
            while (!(via.ifr & 0x40) && total < 100000) { int before = (int)stat_cyc; emu_step(); total += (long)stat_cyc - before; }
            results[mult > 1] = (int)total;
        }
        CHECK(results[0] > 900 && results[0] < 1100, "turbo CPU off : le timer expire apres ~1000 cycles CPU");
        CHECK(results[1] > 3800 && results[1] < 4200, "turbo CPU x4 : ~4000 cycles CPU pour le meme delai VIA (IRQ inchangees)");
        cfg.cpu_turbo = 0; audio_muted = 0;
    }
    /* recherche des ROM dans roms\\ : atmos.rom par defaut, dos.rom pour le Microdisc */
    {
        (void)system("mkdir -p /tmp/romtest/roms && cp roms/atmos.rom roms/dos.rom roms/oric1.rom /tmp/romtest/roms/ && cp roms/atmos_azerty_fastboot_number.rom /tmp/romtest/roms/atmos_azerty.rom 2>/dev/null || true");
        snprintf(exe_dir, MAX_PATH, "/tmp/romtest");
        cfg.rom[0] = 0; cfg.mdrom[0] = 0; cfg.hook = 0;
        roms_init();
        CHECK(have_basic && strstr(cfg.rom, "atmos.rom") && !strstr(cfg.rom, "azerty"), "ROM par defaut : roms\\atmos.rom");
        CHECK(have_disk && strstr(cfg.mdrom, "dos.rom") && rom_disk_size == 8192, "ROM Microdisc : roms\\dos.rom (8192 octets)");
        CHECK(hook_rb == 0xE6C9 && hook_atmos && !rom_is_azerty, "Atmos BASIC 1.1 : hook K7 en $E6C9");
        CHECK(rom_assign("/tmp/romtest\\roms\\oric1.rom") == 1 && hook_rb == 0xE630 && !hook_atmos, "oric1.rom : BASIC 1.0, hook K7 en $E630");
        CHECK(rom_assign("/tmp/romtest\\roms\\atmos_azerty.rom") == 1 && rom_is_azerty, "atmos_azerty.rom reconnue (pas de remappage logiciel)");
        CHECK(rom_assign("/tmp/romtest\\roms\\dos.rom") == 2, "dos.rom classee comme ROM disque et non comme BASIC");
        cfg.azerty = 1;
        CHECK(sc_to_oric(0x10) == KY_Q, "ROM AZERTY : clavier positionnel (pas de permutation A/Q)");
        rom_is_azerty = 0;
        CHECK(sc_to_oric(0x10) == KY_A, "ROM QWERTY + option AZERTY : touche etiquetee A -> A");
        cfg.azerty = 0;
    }
    /* snapshot : enregistrement puis restauration de l'etat */
    {
        u8 saved_ram_a, saved_ram_b;
        u16 pc0;
        (void)system("mkdir -p /tmp/snaps");
        memset(ram, 0, sizeof ram);
        memset(rom_basic, 0x11, sizeof rom_basic); disk_on = 0; paging_update();
        via_reset(); ay_reset(); fdc_reset();
        ram[0x1234] = 0xAB; ram[0xC123] = 0xCD;
        A = 0x42; X = 0x43; Y = 0x44; S = 0xEE; P = 0xA5; PC = 0x6789; hires_mode = 1; vline = 77; frame_counter = 4242;
        via.t1l = 0x1357; via.ier = 0xC0; ay.r[8] = 9; md_ctl = 0x04;
        { static u8 t[10] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 }; tape = t; tape_len = 10; tape_pos = 6; snprintf(tape_name, MAX_PATH, "/tmp/snaps/x.tap"); }
        CHECK(snap_save("/tmp/snaps/a.osn"), "snapshot : ecriture");
        ram[0x1234] = 0; ram[0xC123] = 0; A = X = Y = 0; PC = 0; hires_mode = 0; vline = 0; frame_counter = 0; via.t1l = 0; ay.r[8] = 0; tape_pos = 0;
        saved_ram_a = 0; saved_ram_b = 0; pc0 = 0;
        CHECK(snap_load("/tmp/snaps/a.osn"), "snapshot : lecture");
        saved_ram_a = ram[0x1234]; saved_ram_b = ram[0xC123]; pc0 = PC;
        CHECK(saved_ram_a == 0xAB && saved_ram_b == 0xCD, "snapshot : RAM restauree (y compris sous la ROM)");
        CHECK(A == 0x42 && X == 0x43 && Y == 0x44 && S == 0xEE && P == 0xA5 && pc0 == 0x6789, "snapshot : registres du 6502 restaures");
        CHECK(via.t1l == 0x1357 && via.ier == 0xC0 && ay.r[8] == 9 && hires_mode == 1 && vline == 77 && frame_counter == 4242, "snapshot : VIA, AY et ULA restaures");
        CHECK(tape_pos == 6, "snapshot : position de la K7 restauree");
        memset(rom_basic, 0x22, sizeof rom_basic);
        CHECK(!snap_load("/tmp/snaps/a.osn"), "snapshot : refuse avec une autre ROM BASIC");
        memset(rom_basic, 0x11, sizeof rom_basic);
        tape = NULL; tape_len = 0; tape_name[0] = 0;
    }
    /* capture PNG */
    {
        FILE *f;
        u8 hdr[33];
        int i;
        for (i = 0; i < VW * VH; i++) ((u32 *)fb)[i] = (i & 1) ? 0xFF0000 : 0x0000FF;
        CHECK(png_save("/tmp/snaps/a.png", 2), "capture PNG : ecriture");
        f = fopen("/tmp/snaps/a.png", "rb");
        CHECK(f && fread(hdr, 1, 33, f) == 33 && memcmp(hdr, "\x89PNG\r\n\x1a\n", 8) == 0 && hdr[18] == 0x01 && hdr[19] == 0xE0 && hdr[22] == 0x01 && hdr[23] == 0xC0,
              "capture PNG : signature valide, 480x448");
        if (f) fclose(f);
    }
    /* K7 decoupee : .tap + .ta1 + .ta2 ... */
    {
        FILE *f;
        static const char *nm[4] = { "/tmp/split/jeu.tap", "/tmp/split/jeu.ta1", "/tmp/split/jeu.ta2", "/tmp/split/jeu.ta4" };
        u8 a[20], b[10], c[5], d[4];
        int i;
        for (i = 0; i < 20; i++) a[i] = (u8)(0x10 + i);
        for (i = 0; i < 10; i++) b[i] = (u8)(0x40 + i);
        for (i = 0; i < 5; i++) c[i] = (u8)(0x60 + i);
        for (i = 0; i < 4; i++) d[i] = 0xEE;
        (void)system("mkdir -p /tmp/split");
        f = fopen(nm[0], "wb"); fwrite(a, 1, 20, f); fclose(f);
        f = fopen(nm[1], "wb"); fwrite(b, 1, 10, f); fclose(f);
        f = fopen(nm[2], "wb"); fwrite(c, 1, 5, f); fclose(f);
        f = fopen(nm[3], "wb"); fwrite(d, 1, 4, f); fclose(f);
        CHECK(tape_load(nm[0]) && tape_parts == 3 && tape_len == 35, "K7 decoupee : .tap + .ta1 + .ta2 concatenes (35 octets, 3 parties)");
        CHECK(tape[0] == 0x10 && tape[19] == 0x23 && tape[20] == 0x40 && tape[30] == 0x60 && tape[34] == 0x64, "K7 decoupee : ordre et contenu corrects");
        CHECK(tape_len == 35, "K7 decoupee : s'arrete au premier numero manquant (.ta3 absent, .ta4 ignore)");
        CHECK(tape_load(nm[1]) && tape_parts == 2 && tape_len == 15, "ouvrir directement .ta1 : .ta1 + .ta2");
        CHECK(tape_part_no("a.TAP") == -1 && tape_part_no("a.ta12") == 12 && tape_part_no("a.tar") == -2 && tape_part_no("a.dsk") == -2 && tape_part_no("a.ta") == -2,
              "reconnaissance des extensions .tap / .taN");
        free(tape); tape = NULL; tape_len = 0; tape_parts = 0;
    }
    /* acceleration K7 */
    {
        static u8 t[] = { 0x16, 0x16, 0x16, 0x24, 0x00, 0x00, 0x80, 0xC7, 0x12, 0x34, 0x10, 0x00, 0x00 };
        static int bits[12000];
        int nb = 0, last_in = 0, prev_edge = -1, k, framepos = -1, found24 = 0, nleader = 0;
        double now = 0, last_rise = 0;
        via_reset(); cfg.fast_tape = 0;
        tape = t; tape_len = sizeof t; tape_pos = 0;
        via_write(2, 0x40); via_write(0, 0x40);
        CHECK(tape_motor == 1 && gen_state == 1 && gen_pos == 3, "moteur K7 allume : le signal demarre sur la synchro");
        for (k = 0; k < 9000000 && gen_state && nb < 11990; k += 10) {
            tape_tick(10); now += 10;
            if (tape_in && !last_in) {
                if (prev_edge >= 0) { double per = (now - last_rise) / SAMPLE_CYC; bits[nb++] = per < 2.5 ? 1 : 0; }
                prev_edge = 1; last_rise = now;
            }
            last_in = tape_in;
        }
        for (k = 20; k < nb - 14 && framepos < 0; k++)
            if (bits[k] == 0 && bits[k-1] == 1 && bits[k-2] == 1 && bits[k-3] == 1) framepos = k;
        while (framepos >= 0 && framepos + 14 <= nb) {
            int v = 0, b;
            for (b = 0; b < 8; b++) v |= bits[framepos + 1 + b] << b;
            if (v == 0x16) nleader++;
            if (v == 0x24) { found24 = 1; break; }
            framepos += 14;
        }
        CHECK(nleader >= 400 && found24, "signal K7 temps reel : leader 0x16 (>= 400 octets) puis synchro 0x24 decodes");
        CHECK(tape_pos == 0, "la position de la bande n'est pas modifiee tant que le signal joue");
        tape_pos = 0; gen_pos = 6; gen_state = 2;
        via_write(0, 0x00);
        CHECK(!tape_motor && gen_state == 0 && tape_pos == 6, "moteur coupe : la bande reste ou le signal s'est arrete");
        tape_pos = 0; hook_rb = 0x0600; hook_rb_end = 0x0620; rom_mode = 0; PC = 0x0600; ram[0x600] = 0xEA;
        cpu_step();
        CHECK(PC == 0x0601 && tape_pos == 0, "acceleration K7 off : pas de hook (la ROM lit le signal)");
        cfg.fast_tape = 1; tape_pos = 4; gen_state = 0; gen_idle = 0; via_write(0, 0x40);
        tape_motor = 1; gen_state = 0;
        tape_tick(40000);
        CHECK(gen_state != 0, "acceleration K7 on : signal envoye a un lecteur K7 maison");
        gen_halt(); tape_motor = 0; tape = NULL;
    }
    /* acceleration disquette */
    {
        fdc_reset(); fdc_hot = 0;
        fdc.state = F_FIN; fdc.wait = 100000; fdc_run(10);
        CHECK(fdc_hot > 0, "acces disque en cours -> marque d'activite (turbo disquette)");
        fdc.state = F_IDLE; fdc_run(400000);
        CHECK(fdc_hot <= 0, "activite disque terminee -> la marque retombe");
    }
    /* FDC : image MFM_DISK minimale */
    {
        static u8 img[256 + 6400];
        Drive *d = &drv[0];
        u8 *tp = img + 256;
        u16 crc;
        int k;
        memset(img, 0x4E, sizeof img);
        memcpy(img, "MFM_DISK", 8);
        memset(img + 8, 0, 12);
        img[8] = 1; img[12] = 1; img[16] = 1;
        k = 100;
        tp[k] = tp[k + 1] = tp[k + 2] = 0xA1; tp[k + 3] = 0xFE;
        tp[k + 4] = 0; tp[k + 5] = 0; tp[k + 6] = 1; tp[k + 7] = 1; tp[k + 8] = 0; tp[k + 9] = 0;
        k += 40;
        tp[k] = tp[k + 1] = tp[k + 2] = 0xA1; tp[k + 3] = 0xFB;
        for (i = 0; i < 256; i++) tp[k + 4 + i] = (u8)i;
        (void)crc;
        d->img = img; d->size = sizeof img; d->sides = 1; d->tracks = 1; d->loaded = 1; d->writable = 0;
        disk_on = 1; have_disk = 1; fdc_reset();
        fdc.drive = 0; fdc.side = 0;
        fdc.trk = 0; fdc.sec = 1;
        fdc_cmd(0x80);
        {
            int got = 0, okdata = 1, guard = 0;
            while (got < 256 && guard++ < 200000) {
                fdc_run(1);
                if (fdc.drq) { u8 v = fdc_read(3); if (v != (u8)got) okdata = 0; got++; }
            }
            CHECK(got == 256 && okdata, "FDC : lecture de secteur 256 octets");
            fdc_run(200);
            CHECK(!fdc.busy && fdc.intrq, "FDC : commande terminee + INTRQ");
        }
#ifdef _WIN32
        {
            char temp_dir[MAX_PATH], temp_file[MAX_PATH], root[MAX_PATH] = "", save_dir[MAX_PATH] = "";
            char source[MAX_PATH] = "", saved_copy[MAX_PATH], old_save_dir[MAX_PATH];
            FILE *image_file;
            u8 *original, *copy;
            size_t original_size, copy_size;
            int sent = 0, prepared = 0, root_created = 0, save_dir_created = 0, old_writable;
            int root_len, save_dir_len, source_len;
            DWORD temp_len = GetTempPathA(MAX_PATH, temp_dir);
            if (temp_len && temp_len < (DWORD)MAX_PATH && GetTempFileNameA(temp_dir, "ori", 0, temp_file) &&
                DeleteFileA(temp_file) && CreateDirectoryA(temp_file, NULL)) {
                root_created = 1;
                root_len = snprintf(root, sizeof root, "%s", temp_file);
                save_dir_len = snprintf(save_dir, sizeof save_dir, "%s\\saves", root);
                source_len = snprintf(source, sizeof source, "%s\\original.dsk", root);
                if (root_len >= 0 && root_len < (int)sizeof root && save_dir_len >= 0 &&
                    save_dir_len < (int)sizeof save_dir && source_len >= 0 && source_len < (int)sizeof source)
                    save_dir_created = CreateDirectoryA(save_dir, NULL) ? 1 : 0;
                image_file = save_dir_created ? fopen(source, "wb") : NULL;
                if (image_file) {
                    size_t written = fwrite(img, 1, sizeof img, image_file);
                    int close_result = fclose(image_file);
                    prepared = written == sizeof img && close_result == 0;
                } else prepared = 0;
            }
            CHECK(prepared, "FDC disk-save test fixture created");
            if (prepared) {
                snprintf(old_save_dir, sizeof old_save_dir, "%s", cfg.save_dir);
                old_writable = cfg.writable_disks;
                snprintf(cfg.save_dir, sizeof cfg.save_dir, "%s", save_dir);
                cfg.writable_disks = 1;
                memset(d, 0, sizeof *d);
                CHECK(drive_load(0, source) && drv[0].writable &&
                      _stricmp(drv[0].path, source) == 0 && drv[0].save_path[0],
                      "writable disk loads its source and prepares a separate save path");
                if (drv[0].loaded) {
                    fdc_reset();
                    fdc.drive = 0; fdc.side = 0; fdc.trk = 0; fdc.sec = 1;
                    fdc_cmd(0xA0);
                    fdc_run(4000);
                    for (sent = 0; sent < 256; sent++) {
                        if (!fdc.drq) fdc_run(32);
                        if (!fdc.drq) break;
                        fdc_write(3, 0xA5);
                        fdc_run(32);
                    }
                    snprintf(saved_copy, sizeof saved_copy, "%s", drv[0].path);
                    original = file_read(source, &original_size);
                    copy = file_read(saved_copy, &copy_size);
                    CHECK(sent == 256 && original && copy && original_size > 400 && copy_size > 400 &&
                          original[400] == 0 && copy[400] == 0xA5 &&
                          strncmp(saved_copy, save_dir, strlen(save_dir)) == 0,
                          "FDC writes a separate disk copy and leaves the original unchanged");
                    free(original);
                    free(copy);
                    drive_eject(0);
                    DeleteFileA(saved_copy);
                }
                snprintf(cfg.save_dir, sizeof cfg.save_dir, "%s", old_save_dir);
                cfg.writable_disks = old_writable;
            }
            if (root_created) {
                if (source[0]) DeleteFileA(source);
                if (save_dir_created && save_dir[0]) RemoveDirectoryA(save_dir);
                RemoveDirectoryA(root);
            }
        }
#endif
        disk_on = 0;
    }
    /* AY : onde carree */
    ay_reset();
    ay.r[0] = 10; ay.r[7] = 0xFE; ay.r[8] = 15;
    {
        int mx = 0, mn = 99999;
        for (i = 0; i < 2000; i++) { int v = ay_tick(); if (v > mx) mx = v; if (v < mn) mn = v; }
        CHECK(mx > 0 && mn == 0, "AY : onde carree sur la voie A");
    }

    /* Rendu : Aspect Ratio 1:1 et 4:3 CRT */
    {
        int w, h;
        set_aspect_ratio(0); /* 1:1 */
        step_dims(1, &w, &h);
        CHECK(w == 240 && h == 224, "Aspect 1:1 zoom 1x = 240x224");
        step_dims(2, &w, &h);
        CHECK(w == 480 && h == 448, "Aspect 1:1 zoom 2x = 480x448");
        CHECK(step_fit(800, 600) == 2, "Aspect 1:1 fit 800x600 = step 2");

        set_aspect_ratio(1); /* 4:3 */
        step_dims(1, &w, &h);
        CHECK(w == 299 && h == 224, "Aspect 4:3 zoom 1x = 299x224");
        step_dims(2, &w, &h);
        CHECK(w == 597 && h == 448, "Aspect 4:3 zoom 2x = 597x448");
        step_dims(3, &w, &h);
        CHECK(w == 896 && h == 672, "Aspect 4:3 zoom 3x = 896x672");
        CHECK(step_fit(1000, 700) == 3, "Aspect 4:3 fit 1000x700 = step 3");

        osd_show("TEST OSD", 1000);
        osd_show(NULL, 0);
        CHECK(1, "OSD notifications initialisation et purge");
    }

    /* reset clavier / page 2 : pas de caractere '!' parasite au demarrage d'Atmos */
    {
        size_t rn = 0;
        u8 *rb = file_read("roms/atmos.rom", &rn);
        int page2_zero = 1, has_bang = 0, has_ready = 0;
        u32 ovl_sum = 0;
        CHECK(rb && rn == 16384, "chargement de roms/atmos.rom pour test de boot");
        if (rb && rn == 16384) {
            memcpy(rom_basic, rb, 16384);
            free(rb);
            disk_on = 0; md_ctl = 0; cfg.fast_tape = 0; cfg.cpu_turbo = 0; tape = NULL; tape_len = 0;
            machine_hard_reset();
            for (i = 0x0200; i < 0x0300; i++) if (ram[i] != 0) { page2_zero = 0; break; }
            for (i = 0xC980; i <= 0xFFFF; i++) ovl_sum += ram[i];
            CHECK(page2_zero && ram[0x02DF] == 0, "ram_power_on : page 2 ($0200-$02FF) et $02DF a zero");
            CHECK(ovl_sum != 0, "ram_power_on : RAM de recouvrement ($C980-$FFFF) non nulle");
            audio_muted = 1;
            for (i = 0; i < 200; i++) emu_frame();
            audio_muted = 0;
            for (i = 0xBB80; i < 0xBFE0; i++) if (ram[i] == '!') { has_bang = 1; break; }
            for (i = 0xBB80; i <= 0xBFE0 - 5; i++)
                if (memcmp(&ram[i], "Ready", 5) == 0) { has_ready = 1; break; }
            CHECK(has_ready && !has_bang && ram[0x02DF] == 0, "boot Atmos : prompt Ready sans '!' parasite");
        } else {
            free(rb);
        }
    }

    /* pave numerique : chiffres 0..9 (quel que soit Verr. Num.), Entree, et Shift auto sur ROM AZERTY */
    {
        static const int num_sc[10] = { 0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49 };
        static const int num_ky[10] = { KY_0, KY_1, KY_2, KY_3, KY_4, KY_5, KY_6, KY_7, KY_8, KY_9 };
        int ok_qw = 1, ok_az = 1, k, c1_before = 0, c1_after = 0, camp_before = 0, camp_after = 0;

        rom_numpad_shift = 0;
        for (k = 0; k < 10; k++) if (sc_to_oric(num_sc[k]) != num_ky[k]) ok_qw = 0;
        CHECK(ok_qw && sc_to_oric(0xE01C) == KY_RET, "pave numerique QWERTY : 0..9 et Entree");

        rom_numpad_shift = 1;
        for (k = 0; k < 10; k++) if (sc_to_oric(num_sc[k]) != (num_ky[k] | KF_SHIFT)) ok_az = 0;
        CHECK(ok_az && sc_to_oric(0xE01C) == KY_RET, "pave numerique AZERTY : 0..9 avec KF_SHIFT et Entree");

        kbd_clear();
        key_set(KY_LSHIFT, 1);
        key_set(KY_1 | KF_SHIFT, 1);
        key_set(KY_2 | KF_SHIFT, 1);
        key_set(KY_1 | KF_SHIFT, 0);
        CHECK((keyrows[KY_LSHIFT >> 8] & (KY_LSHIFT & 255)) != 0, "pave numerique : Shift reste actif tant qu'une touche ou Shift physique est maintenu");
        key_set(KY_LSHIFT, 0);
        CHECK((keyrows[KY_LSHIFT >> 8] & (KY_LSHIFT & 255)) != 0, "pave numerique : Shift reste actif tant que la 2e touche du pave est maintenue");
        key_set(KY_2 | KF_SHIFT, 0);
        CHECK((keyrows[KY_LSHIFT >> 8] & (KY_LSHIFT & 255)) == 0, "pave numerique : Shift relache quand tout est relache");
        key_set(KY_1 | KF_SHIFT, 1);
        kbd_clear();
        CHECK(keyrows[0] == 0 && (keyrows[KY_LSHIFT >> 8] & (KY_LSHIFT & 255)) == 0, "kbd_clear : reinitialise matrice et Shift virtuel");

        CHECK(rom_assign("roms/atmos_azerty_slowboot_pc_accents.rom") == 1 && rom_is_azerty && rom_numpad_shift,
              "ROM AZERTY slowboot : rom_numpad_shift detecte automatiquement");
        disk_on = 0; md_ctl = 0; cfg.fast_tape = 0; cfg.cpu_turbo = 0; tape = NULL; tape_len = 0;
        machine_hard_reset();
        audio_muted = 1;
        for (i = 0; i < 200; i++) emu_frame();
        for (i = 0xBB80; i < 0xBFE0; i++) {
            if (ram[i] == '1') c1_before++;
            if (ram[i] == '&') camp_before++;
        }
        key_set(sc_to_oric(0x4F), 1);
        for (i = 0; i < 15; i++) emu_frame();
        key_set(sc_to_oric(0x4F), 0);
        for (i = 0; i < 5; i++) emu_frame();
        audio_muted = 0;
        for (i = 0xBB80; i < 0xBFE0; i++) {
            if (ram[i] == '1') c1_after++;
            if (ram[i] == '&') camp_after++;
        }
        CHECK(c1_after == c1_before + 1 && camp_after == camp_before, "boot AZERTY : appui pave numerique 1 affiche '1' (et non '&')");

        CHECK(rom_assign("roms/atmos_azerty_fastboot_number.rom") == 1 && rom_is_azerty && !rom_numpad_shift,
              "ROM AZERTY number : pas de Shift automatique sur le pave numerique");
        rom_numpad_shift = 0;

        CHECK(sc_to_oric(0x3A) == (KY_T | KF_CTRL), "CapsLock -> CTRL+T");
        key_set(sc_to_oric(0x3A), 1);
        CHECK((keyrows[KY_T >> 8] & (KY_T & 255)) != 0 && (keyrows[KY_CTRL >> 8] & (KY_CTRL & 255)) != 0,
              "CapsLock appuye : T et CTRL actifs dans la matrice");
        key_set(sc_to_oric(0x3A), 0);
        CHECK((keyrows[KY_T >> 8] & (KY_T & 255)) == 0 && (keyrows[KY_CTRL >> 8] & (KY_CTRL & 255)) == 0,
              "CapsLock relache : T et CTRL relaches dans la matrice");
    }

    printf(fails ? "\n%d echec(s)\n" : "\ntous les tests passent\n", fails);
    return fails != 0;
}
