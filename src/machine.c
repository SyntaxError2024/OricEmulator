#include "machine.h"
#include "bus.h"
#include "cpu.h"
#include "via.h"
#include "ay.h"
#include "fdc.h"
#include "tape.h"
#include "ula.h"
#include "audio.h"
#include "keyboard.h"
#include "browser.h"
#include "render.h"

int machine_running;
int periph_acc;

void emu_step(void)
{
    int cy = cpu_step(), pcy, mult = cfg.cpu_turbo ? cfg.cpu_mult : 1;
    stat_cyc += cy;
    if (mult > 1) { periph_acc += cy; pcy = periph_acc / mult; periph_acc -= pcy * mult; }
    else pcy = cy;
    if (pcy > 0) {
        via_tick(pcy);
        fdc_run(pcy);
        tape_tick(pcy);
        video_run(pcy);
        if (!audio_muted) audio_run(pcy);
    }
    if (tq_delay > 0) tq_delay -= pcy;
    if (tape_act > 0 && audio_muted) tape_act -= pcy;
}

static void housekeeping(void)
{
    if (tape && tape_pos > 0) hook_frame = hook_frame ? hook_frame : frame_counter;
    if (pending_run && tape && tape_pos >= tape_len && tq_pos >= tq_len && tape_act <= 0) {
        type_str("RUN\r", 1);
        pending_run = 0;
    }
}

void emu_frame(void)
{
    frame_done = 0;
    while (!frame_done) emu_step();
    housekeeping();
}

void video_only_frame(void)
{
    frame_done = 0;
    while (!frame_done) video_run(64);
}

void machine_hard_reset(void)
{
    ram_power_on();
    md_ctl = 0;
    paging_update();
    via_reset(); ay_reset(); fdc_reset();
    memset(keyrows, 0, sizeof keyrows);
    hires_mode = 0; next_sixty = 0; frame_lines = 312; vline = 0; vcyc = 0;
    vsync_lvl = 0; tq_len = tq_pos = 0; tq_delay = 0;
    tape_act = 0; periph_acc = 0; ay_acc = 0; gen_state = 0; tape_in = 0; fdc_hot = 0; mix_sum = mix_n = 0; out_phase = 0;
    ring_r = ring_w = 0;
    cpu_reset();
}

void machine_nmi(void) { cpu_nmi(); }

void boot_machine(int use_disk, int autotape)
{
    paused = 0;
    disk_on = use_disk && have_disk && drv[0].loaded;
    dbg_log("--- DEMARRAGE : disque=%d (ROM disque %s, %d octets, lecteur 0 %s) BASIC=%s", disk_on, have_disk ? "chargee" : "ABSENTE", rom_disk_size,
            drv[0].loaded ? drv[0].path : "vide", cfg.rom);
    fdc_ncmd = fdc_nbytes = 0;
    machine_hard_reset();
    vram = ram; mode = MODE_RUN; machine_running = 1;
    boot_turbo = 0;
    hook_frame = 0;
    if (autotape && tape_len) {
        tape_pos = 0;
        type_str("CLOAD\"\"\r", 2400000);
        boot_turbo = 125;
    } else if (tape) {
        tape_pos = 0;
    }
    update_title();
}
