#ifdef _WIN32
#include "common.h"
#include "bus.h"
#include "cpu.h"
#include "via.h"
#include "ay.h"
#include "fdc.h"
#include "tape.h"
#include "ula.h"
#include "audio.h"
#include "keyboard.h"
#include "snap.h"
#include "browser.h"
#include "render.h"
#include "machine.h"

enum {
    IDM_BROWSER = 100, IDM_ASPECT, IDM_HARD, IDM_NMI, IDM_FULL, IDM_CRT, IDM_GLOW, IDM_FLICK, IDM_TURBO,
    IDM_LOADSND, IDM_AZERTY, IDM_REWIND, IDM_STATS, IDM_QUIT, IDM_CPUTURBO, IDM_GPU, IDM_LOG, IDM_FASTTAPE, IDM_FASTDISK, IDM_PAUSE, IDM_SHOT, IDM_SNAPSAVE, IDM_SNAPLAST,
    IDM_LANG_EN, IDM_LANG_FR, IDM_PATH_SHOTS, IDM_PATH_SNAPS, IDM_PATH_SAVES, IDM_SETTINGS,
    IDM_VOL = 200, IDM_MULT = 250, IDM_SIZE = 300, IDM_FILTER = 400, IDM_ROM = 500, IDM_SNAP = 600
};

static const int mult_list[4] = { 2, 4, 8, 16 };

static void handle_files(char names[][MAX_PATH], int n)
{
    int i, did = 0, d = 0, tap = -1, rom = -1;
    for (i = 0; i < n; i++) {
        if (tape_part_no(names[i]) >= -1 && (tap < 0 || tape_part_no(names[i]) < tape_part_no(names[tap]))) tap = i;
        else if (has_ext(names[i], ".rom") && rom < 0) rom = i;
    }
    if (tap >= 0 && have_basic) {
        if (tape_load(names[tap])) { boot_machine(0, 1); did = 1; }
    }
    if (!did) {
        for (i = 0; i < n && d < 4; i++)
            if (has_ext(names[i], ".dsk")) { if (!d) { for (d = 0; d < 4; d++) drive_eject(d); d = 0; } if (drive_load(d, names[i])) d++; }
        if (d > 0) {
            if (!have_disk) ui_error(tr("ROM Microdisc (microdis.rom) not found."));
            else { boot_machine(1, 0); did = 1; }
        }
    }
    if (!did && rom >= 0) {
        int kind = rom_assign(names[rom]);
        if (kind == 1) {
            snprintf(cfg.rom, MAX_PATH, "%s", names[rom]);
            settings_save();
            capture_font();
            if (mode == MODE_NOROM) { mode = MODE_RUN; renderer_apply(); }
            boot_machine(0, 0);
            did = 1;
        } else if (kind == 2) {
            snprintf(cfg.mdrom, MAX_PATH, "%s", names[rom]);
            did = 1;
        } else ui_error(tr("Invalid ROM."));
    }
    if (did) settings_save();
}

enum {
    IDC_SET_LANG = 1001, IDC_SET_SHOT, IDC_SET_SNAP, IDC_SET_SAVE, IDC_SET_TAPE,
    IDC_SET_BROWSE_SHOT, IDC_SET_BROWSE_SNAP, IDC_SET_BROWSE_SAVE, IDC_SET_BROWSE_TAPE
};

static int set_dlg_done, set_dlg_ok;

static void browse_into_edit(HWND dlg, int edit_id)
{
    char path[MAX_PATH] = "";
    BROWSEINFOA bi;
    LPITEMIDLIST pidl;
    GetDlgItemTextA(dlg, edit_id, path, MAX_PATH);
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = dlg;
    bi.lpszTitle = tr("Select folder");
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderA(&bi);
    if (pidl) {
        if (SHGetPathFromIDListA(pidl, path)) SetDlgItemTextA(dlg, edit_id, path);
        CoTaskMemFree(pidl);
    }
}

static LRESULT CALLBACK SettingsDlgProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    switch (m) {
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_SET_BROWSE_SHOT: browse_into_edit(h, IDC_SET_SHOT); return 0;
        case IDC_SET_BROWSE_SNAP: browse_into_edit(h, IDC_SET_SNAP); return 0;
        case IDC_SET_BROWSE_SAVE: browse_into_edit(h, IDC_SET_SAVE); return 0;
        case IDC_SET_BROWSE_TAPE: browse_into_edit(h, IDC_SET_TAPE); return 0;
        case IDOK:     set_dlg_ok = 1; set_dlg_done = 1; return 0;
        case IDCANCEL: set_dlg_ok = 0; set_dlg_done = 1; return 0;
        }
        break;
    case WM_CLOSE:
        set_dlg_ok = 0; set_dlg_done = 1;
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static void show_settings_dialog(HWND parent)
{
    static int reg = 0;
    WNDCLASSA wc;
    HWND dlg, cb;
    HFONT hf = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    RECT pr;
    int W = 460, H = 240, x, y, i;
    const char *labels[4];
    const char *vals[4];
    int eids[4] = { IDC_SET_SHOT, IDC_SET_SNAP, IDC_SET_SAVE, IDC_SET_TAPE };
    int bids[4] = { IDC_SET_BROWSE_SHOT, IDC_SET_BROWSE_SNAP, IDC_SET_BROWSE_SAVE, IDC_SET_BROWSE_TAPE };
    MSG msg;

    if (!reg) {
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = SettingsDlgProc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = "OricSettingsDlg";
        RegisterClassA(&wc);
        reg = 1;
    }
    GetWindowRect(parent, &pr);
    x = pr.left + ((pr.right - pr.left) - W) / 2;
    y = pr.top + ((pr.bottom - pr.top) - H) / 2;
    dlg = CreateWindowExA(WS_EX_DLGMODALFRAME, "OricSettingsDlg", tr("Settings"),
        WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, W, H, parent, NULL, GetModuleHandleA(NULL), NULL);
    if (!dlg) return;

    CreateWindowA("STATIC", tr("Language:"), WS_CHILD | WS_VISIBLE, 14, 16, 120, 20, dlg, NULL, NULL, NULL);
    cb = CreateWindowA("COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_TABSTOP,
        145, 13, 180, 100, dlg, (HMENU)(UINT_PTR)IDC_SET_LANG, NULL, NULL);
    SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)tr("English"));
    SendMessageA(cb, CB_ADDSTRING, 0, (LPARAM)tr("French"));
    SendMessageA(cb, CB_SETCURSEL, cfg.language == APP_LANG_FRENCH ? 1 : 0, 0);

    labels[0] = tr("Screenshots:"); vals[0] = cfg.shot_dir;
    labels[1] = tr("Snapshots:");   vals[1] = cfg.snap_dir;
    labels[2] = tr("Disk saves:");  vals[2] = cfg.save_dir;
    labels[3] = tr("Tape saves:");  vals[3] = cfg.tape_dir;
    for (i = 0; i < 4; i++) {
        int ry = 48 + i * 32;
        CreateWindowA("STATIC", labels[i], WS_CHILD | WS_VISIBLE, 14, ry + 3, 125, 20, dlg, NULL, NULL, NULL);
        CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", vals[i], WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP,
            145, ry, 255, 22, dlg, (HMENU)(UINT_PTR)eids[i], NULL, NULL);
        CreateWindowA("BUTTON", "...", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            406, ry, 32, 22, dlg, (HMENU)(UINT_PTR)bids[i], NULL, NULL);
    }
    CreateWindowA("BUTTON", tr("OK"), WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP,
        268, 180, 80, 26, dlg, (HMENU)(UINT_PTR)IDOK, NULL, NULL);
    CreateWindowA("BUTTON", tr("Cancel"), WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        358, 180, 80, 26, dlg, (HMENU)(UINT_PTR)IDCANCEL, NULL, NULL);

    for (HWND c = GetWindow(dlg, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        SendMessageA(c, WM_SETFONT, (WPARAM)hf, TRUE);

    EnableWindow(parent, FALSE);
    ShowWindow(dlg, SW_SHOW);
    set_dlg_done = 0; set_dlg_ok = 0;
    while (!set_dlg_done && GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageA(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
    if (set_dlg_ok) {
        int sel = (int)SendMessageA(cb, CB_GETCURSEL, 0, 0);
        cfg.language = (sel == 1) ? APP_LANG_FRENCH : APP_LANG_ENGLISH;
        GetDlgItemTextA(dlg, IDC_SET_SHOT, cfg.shot_dir, MAX_PATH);
        GetDlgItemTextA(dlg, IDC_SET_SNAP, cfg.snap_dir, MAX_PATH);
        GetDlgItemTextA(dlg, IDC_SET_SAVE, cfg.save_dir, MAX_PATH);
        GetDlgItemTextA(dlg, IDC_SET_TAPE, cfg.tape_dir, MAX_PATH);
        settings_save();
        update_title();
        if (mode == MODE_BROWSER) browser_draw();
        show_note(tr("Settings saved"));
    }
    EnableWindow(parent, TRUE);
    DestroyWindow(dlg);
    SetForegroundWindow(parent);
}

static void run_command(int id)
{
    switch (id) {
    case IDM_BROWSER:
        if (mode == MODE_BROWSER) { if (machine_running) browser_leave_resume(); }
        else if (mode == MODE_RUN) { kbd_clear(); browser_enter(); }
        break;
    case IDM_ASPECT: set_aspect_ratio(!cfg.aspect_43); break;
    case IDM_HARD: if (mode != MODE_NOROM) boot_machine(disk_on, 0); break;
    case IDM_NMI: if (mode == MODE_RUN) machine_nmi(); break;
    case IDM_FULL: toggle_fullscreen(); break;
    case IDM_CRT:
        cfg.scanlines = !cfg.scanlines;
        show_note(tr(cfg.scanlines ? "Scanlines: ON" : "Scanlines: OFF"));
        break;
    case IDM_GLOW:
        cfg.crt_glow = cfg.crt_glow ? 0 : 40;
        show_note(tr(cfg.crt_glow ? "Glow: ON" : "Glow: OFF"));
        break;
    case IDM_FLICK:
        cfg.crt_flicker = cfg.crt_flicker ? 0 : 35;
        show_note(tr(cfg.crt_flicker ? "Flicker: ON" : "Flicker: OFF"));
        break;
    case IDM_TURBO:
        turbo = !turbo;
        update_title();
        show_note(tr(turbo ? "Turbo: ON" : "Turbo: OFF"));
        break;
    case IDM_CPUTURBO:
        cfg.cpu_turbo = !cfg.cpu_turbo;
        update_title();
        {
            char msg[64];
            snprintf(msg, sizeof msg, tr("CPU turbo: %s (x%d)"), tr(cfg.cpu_turbo ? "ON" : "OFF"), cfg.cpu_mult);
            show_note(msg);
        }
        break;
    case IDM_PAUSE:
        if (mode == MODE_RUN) {
            paused = !paused;
            update_title();
            show_note(tr(paused ? "Paused" : "Resumed"));
        }
        break;
    case IDM_SHOT: do_screenshot(); break;
    case IDM_SNAPSAVE: do_snapshot_save(); break;
    case IDM_SNAPLAST: do_snapshot_load_last(); break;
    case IDM_LANG_EN:
    case IDM_LANG_FR:
        cfg.language = id == IDM_LANG_FR ? APP_LANG_FRENCH : APP_LANG_ENGLISH;
        update_title();
        if (mode == MODE_BROWSER) browser_draw();
        show_note(tr("Language changed"));
        break;
    case IDM_PATH_SHOTS: choose_storage_folder(PATH_SCREENSHOTS); break;
    case IDM_PATH_SNAPS: choose_storage_folder(PATH_SNAPSHOTS); break;
    case IDM_PATH_SAVES: choose_storage_folder(PATH_DISK_SAVES); break;
    case IDM_SETTINGS: show_settings_dialog(hwnd); break;
    case IDM_FASTTAPE:
        cfg.fast_tape = !cfg.fast_tape;
        show_note(tr(cfg.fast_tape ? "Tape acceleration: ON" : "Tape acceleration: OFF"));
        break;
    case IDM_FASTDISK:
        cfg.fast_disk = !cfg.fast_disk;
        show_note(tr(cfg.fast_disk ? "Disk acceleration: ON" : "Disk acceleration: OFF"));
        break;
    case IDM_LOG: dbg_on = !dbg_on; if (dbg_on) dbg_log("journal active"); break;
    case IDM_GPU:
        cfg.renderer = use_gpu ? 2 : 1;
        renderer_apply();
        if (cfg.renderer == 1 && !use_gpu) { cfg.renderer = 2; ui_error(tr("Direct3D 11 is unavailable; keeping GDI rendering.")); }
        break;
    case IDM_LOADSND:
        cfg.loadsnd = !cfg.loadsnd;
        show_note(tr(cfg.loadsnd ? "Tape loading sound: ON" : "Tape loading sound: OFF"));
        break;
    case IDM_AZERTY:
        cfg.azerty = !cfg.azerty;
        show_note(tr(cfg.azerty ? "Keyboard: AZERTY" : "Keyboard: QWERTY"));
        break;
    case IDM_REWIND:
        tape_pos = 0;
        show_note(tr("Tape rewind"));
        break;
    case IDM_STATS:
        show_stats = !show_stats;
        stat_cyc = stat_irq = stat_nmi = stat_frames = 0;
        update_title();
        show_note(tr(show_stats ? "Statistics: ON" : "Statistics: OFF"));
        break;
    case IDM_QUIT: DestroyWindow(hwnd); return;
    default:
        if (id >= IDM_VOL && id < IDM_VOL + 5) {
            cfg.volume = (id - IDM_VOL) * 25;
            char vmsg[32];
            snprintf(vmsg, sizeof vmsg, tr("Volume: %d %%"), cfg.volume);
            show_note(vmsg);
        }
        else if (id >= IDM_ROM && id < IDM_ROM + rom_count) { switch_rom(rom_list[id - IDM_ROM]); return; }
        else if (id >= IDM_SNAP && id < IDM_SNAP + snap_count) { do_snapshot_load(snap_list[id - IDM_SNAP]); return; }
        else if (id >= IDM_FILTER && id < IDM_FILTER + NFILTERS) {
            cfg.filter = id - IDM_FILTER;
            update_title();
            char fmsg[64];
            snprintf(fmsg, sizeof fmsg, tr("Filter: %s"), filter_name(cfg.filter));
            show_note(fmsg);
        }
        else if (id >= IDM_MULT && id < IDM_MULT + 4) {
            cfg.cpu_mult = mult_list[id - IDM_MULT];
            update_title();
            char mmsg[64];
            snprintf(mmsg, sizeof mmsg, tr("CPU factor: x%d"), cfg.cpu_mult);
            show_note(mmsg);
        }
        else if (id >= IDM_SIZE && id <= IDM_SIZE + MAX_STEP) set_window_step(id - IDM_SIZE);
        break;
    }
    settings_save();
}

static void show_context_menu(int x, int y)
{
    HMENU m = CreatePopupMenu(), sz = CreatePopupMenu(), vol = CreatePopupMenu(), mu = CreatePopupMenu(), fl = CreatePopupMenu(), rm = CreatePopupMenu(), sn = CreatePopupMenu();
    MONITORINFO mi;
    char t[64];
    int st, i, fw, fh, maxw, maxh, id, a, b;
#define CHK(c) ((c) ? MF_CHECKED : 0)
    mi.cbSize = sizeof mi;
    GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    frame_extra(&fw, &fh);
    maxw = (mi.rcWork.right - mi.rcWork.left) - fw; maxh = (mi.rcWork.bottom - mi.rcWork.top) - fh;
    for (st = 1; st <= MAX_STEP; st++) {
        step_dims(st, &a, &b);
        if (st > 1 && (a > maxw || b > maxh)) break;
        if (st <= 5)
            snprintf(t, sizeof t, tr("Zoom x%d\tAlt+%d   (%dx%d)"), st, st, a, b);
        else
            snprintf(t, sizeof t, tr("Zoom x%d   (%dx%d)"), st, a, b);
        AppendMenuA(sz, MF_STRING | CHK(!fullscreen && sx == st), IDM_SIZE + st, t);
    }
    for (i = 0; i < 5; i++) {
        snprintf(t, sizeof t, "%d %%", i * 25);
        AppendMenuA(vol, MF_STRING | CHK((cfg.volume + 12) / 25 == i), IDM_VOL + i, t);
    }
    rom_scan();
    for (i = 0; i < rom_count; i++)
        AppendMenuA(rm, MF_STRING | CHK(_stricmp(rom_list[i], cfg.rom) == 0), IDM_ROM + i, base_name(rom_list[i]));
    if (!rom_count) AppendMenuA(rm, MF_STRING | MF_GRAYED, 0, tr("No ROMs in roms\\"));
    for (i = 0; i < 4; i++) {
        snprintf(t, sizeof t, "x%d", mult_list[i]);
        AppendMenuA(mu, MF_STRING | CHK(cfg.cpu_mult == mult_list[i]), IDM_MULT + i, t);
    }
    for (i = 0; i < NFILTERS; i++) AppendMenuA(fl, MF_STRING | CHK(cfg.filter == i), IDM_FILTER + i, filter_name(i));
    snap_scan();
    AppendMenuA(sn, MF_STRING, IDM_SNAPSAVE, tr("Save snapshot\tInsert"));
    AppendMenuA(sn, MF_STRING | (snap_count ? 0 : MF_GRAYED), IDM_SNAPLAST, tr("Load last snapshot\tHome"));
    AppendMenuA(sn, MF_SEPARATOR, 0, NULL);
    for (i = 0; i < snap_count; i++) {
        const char *nm = base_name(snap_list[i]);
        size_t gl = strlen(nm) - 4 - 15;
        snprintf(t, sizeof t, "%.4s-%.2s-%.2s   %.2s:%.2s:%.2s", nm + gl, nm + gl + 4, nm + gl + 6, nm + gl + 9, nm + gl + 11, nm + gl + 13);
        AppendMenuA(sn, MF_STRING, IDM_SNAP + i, t);
    }
    if (!snap_count) AppendMenuA(sn, MF_STRING | MF_GRAYED, 0, tr("No snapshots for this game"));

    /* Tape / Disk / ROM */
    AppendMenuA(m, MF_STRING, IDM_BROWSER, tr("File browser\tF1"));
    AppendMenuA(m, MF_POPUP, (UINT_PTR)rm, tr("ROM (restarts the machine)"));
    AppendMenuA(m, MF_STRING, IDM_REWIND, tr("Rewind tape\tF3"));
    AppendMenuA(m, MF_STRING | CHK(cfg.fast_tape), IDM_FASTTAPE, tr("Tape acceleration (instant loading)\tF6"));
    AppendMenuA(m, MF_STRING | CHK(cfg.fast_disk), IDM_FASTDISK, tr("Disk acceleration (turbo during access)\tF6"));
    AppendMenuA(m, MF_STRING | CHK(cfg.loadsnd), IDM_LOADSND, tr("Tape/disk loading sound"));
    AppendMenuA(m, MF_SEPARATOR, 0, NULL);

    /* Machine / CPU / Memory */
    AppendMenuA(m, MF_STRING | CHK(paused), IDM_PAUSE, tr("Pause\tF7"));
    AppendMenuA(m, MF_STRING, IDM_HARD, tr("Hard reset\tF12"));
    AppendMenuA(m, MF_STRING, IDM_NMI, tr("Soft reset (NMI)\tF11"));
    AppendMenuA(m, MF_POPUP, (UINT_PTR)sn, tr("Snapshots (latest for this game)"));
    AppendMenuA(m, MF_STRING | CHK(cfg.cpu_turbo), IDM_CPUTURBO, tr("CPU turbo (original IRQ rate)\tF5"));
    AppendMenuA(m, MF_POPUP, (UINT_PTR)mu, tr("   CPU turbo factor"));
    AppendMenuA(m, MF_STRING | CHK(turbo), IDM_TURBO, tr("Full turbo (everything accelerated)\tF10"));
    AppendMenuA(m, MF_SEPARATOR, 0, NULL);

    /* Display / Video */
    AppendMenuA(m, MF_STRING, IDM_SHOT, tr("Take screenshot (PNG)\tF8"));
    AppendMenuA(m, MF_STRING | CHK(fullscreen), IDM_FULL, tr("Fullscreen\tAlt+Enter"));
    AppendMenuA(m, MF_STRING | CHK(cfg.aspect_43), IDM_ASPECT, tr("Aspect ratio 4:3 (CRT)\tAlt+A"));
    AppendMenuA(m, MF_POPUP | (fullscreen ? MF_GRAYED : 0), (UINT_PTR)sz, tr("Window size"));
    AppendMenuA(m, MF_STRING | CHK(cfg.scanlines), IDM_CRT, tr("CRT effect (scanlines)\tF2"));
    AppendMenuA(m, MF_STRING | CHK(cfg.crt_glow), IDM_GLOW, tr("   Glow"));
    AppendMenuA(m, MF_STRING | CHK(cfg.crt_flicker), IDM_FLICK, tr("   Flicker"));
    AppendMenuA(m, MF_POPUP, (UINT_PTR)fl, tr("Scaling filter\tF4"));
    AppendMenuA(m, MF_STRING | CHK(use_gpu), IDM_GPU, tr("GPU rendering (Direct3D 11)"));
    AppendMenuA(m, MF_SEPARATOR, 0, NULL);

    /* Audio / Input / System */
    AppendMenuA(m, MF_POPUP, (UINT_PTR)vol, tr("Volume"));
    AppendMenuA(m, MF_STRING | CHK(cfg.azerty), IDM_AZERTY, tr("AZERTY keyboard layout"));
    AppendMenuA(m, MF_STRING | CHK(show_stats), IDM_STATS, tr("Statistics (title bar)\tF9"));
    AppendMenuA(m, MF_STRING | CHK(dbg_on), IDM_LOG, tr("Diagnostic log (oric.log)"));
    AppendMenuA(m, MF_STRING, IDM_SETTINGS, tr("Settings..."));
    AppendMenuA(m, MF_SEPARATOR, 0, NULL);
    AppendMenuA(m, MF_STRING, IDM_QUIT, tr("Quit"));
    SetForegroundWindow(hwnd);
    id = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, x, y, 0, hwnd, NULL);
    PostMessageA(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (id) run_command(id);
#undef CHK
}

static void on_key(WPARAM vk, LPARAM l, int down)
{
    int sc = (int)((l >> 16) & 0xFF);
    int repeat = down && (l & (1 << 30)) != 0;
    if (l & (1 << 24)) sc |= 0xE000;
    if (mode == MODE_NOROM) return;
    if (!down && (vk == VK_SNAPSHOT || sc == 0xE037)) { do_screenshot(); return; }
    if (down && !repeat && sc == cfg.k_shot) { do_screenshot(); return; }
    if (down && (GetKeyState(VK_MENU) & 0x8000)) {
        if (!repeat && (sc == 0x1C || sc == 0xE01C)) {
            toggle_fullscreen();
            return;
        }
        if (!repeat && (vk == 'A' || sc == 0x1E)) {
            set_aspect_ratio(!cfg.aspect_43);
            return;
        }
        if (!repeat) {
            int target_st = 0;
            if (vk == '1' || sc == 0x02 || vk == VK_NUMPAD1) target_st = 1;
            else if (vk == '2' || sc == 0x03 || vk == VK_NUMPAD2) target_st = 2;
            else if (vk == '3' || sc == 0x04 || vk == VK_NUMPAD3) target_st = 3;
            else if (vk == '4' || sc == 0x05 || vk == VK_NUMPAD4) target_st = 4;
            else if (vk == '5' || sc == 0x06 || vk == VK_NUMPAD5) target_st = 5;
            if (target_st > 0) {
                set_window_step(target_st);
                return;
            }
            if (vk == VK_UP || vk == VK_PRIOR) {
                cfg.volume += 10;
                if (cfg.volume > 100) cfg.volume = 100;
                settings_save();
                char vmsg[32];
                snprintf(vmsg, sizeof vmsg, tr("Volume: %d %%"), cfg.volume);
                show_note(vmsg);
                return;
            }
            if (vk == VK_DOWN || vk == VK_NEXT) {
                cfg.volume -= 10;
                if (cfg.volume < 0) cfg.volume = 0;
                settings_save();
                char vmsg[32];
                snprintf(vmsg, sizeof vmsg, tr("Volume: %d %%"), cfg.volume);
                show_note(vmsg);
                return;
            }
        }
    }
    if (mode == MODE_BROWSER) {
        if (down) {
            if (sc == cfg.k_browser && !repeat) {
                if (machine_running) browser_leave_resume();
            } else browser_key(sc);
        }
        return;
    }
    if (down && !repeat) {
        if (sc == cfg.k_browser) { kbd_clear(); browser_enter(); return; }
        if (sc == cfg.k_hard)    { boot_machine(disk_on, 0); show_note(tr("Hard reset")); return; }
        if (sc == cfg.k_soft)    { machine_nmi(); show_note(tr("Soft reset (NMI)")); return; }
        if (sc == cfg.k_turbo)   { turbo = !turbo; update_title(); show_note(tr(turbo ? "Turbo: ON" : "Turbo: OFF")); return; }
        if (sc == cfg.k_rewind)  { tape_pos = 0; show_note(tr("Tape rewind")); return; }
        if (sc == cfg.k_pause)   { paused = !paused; update_title(); show_note(tr(paused ? "Paused" : "Resumed")); return; }
        if (sc == cfg.k_snap)    { do_snapshot_save(); return; }
        if (sc == cfg.k_snapload) { do_snapshot_load_last(); return; }
        if (sc == cfg.k_fast)    { int on = !(cfg.fast_tape && cfg.fast_disk); cfg.fast_tape = cfg.fast_disk = on; settings_save(); show_note(tr(on ? "Fast loading: ON" : "Fast loading: OFF")); return; }
        if (sc == cfg.k_scan)    { cfg.scanlines = !cfg.scanlines; settings_save(); show_note(tr(cfg.scanlines ? "Scanlines: ON" : "Scanlines: OFF")); return; }
        if (sc == cfg.k_aa)      { cfg.filter = (cfg.filter + 1) % NFILTERS; settings_save(); update_title(); char fmsg[64]; snprintf(fmsg, sizeof fmsg, tr("Filter: %s"), filter_name(cfg.filter)); show_note(fmsg); return; }
        if (sc == cfg.k_cputurbo) { cfg.cpu_turbo = !cfg.cpu_turbo; settings_save(); update_title(); char cmsg[64]; snprintf(cmsg, sizeof cmsg, tr("CPU turbo: %s (x%d)"), tr(cfg.cpu_turbo ? "ON" : "OFF"), cfg.cpu_mult); show_note(cmsg); return; }
        if (sc == cfg.k_stats)   { show_stats = !show_stats; stat_cyc = stat_irq = stat_nmi = stat_frames = 0; update_title(); show_note(tr(show_stats ? "Statistics: ON" : "Statistics: OFF")); return; }
    }
    if (sc == cfg.k_browser || sc == cfg.k_hard || sc == cfg.k_soft || sc == cfg.k_turbo || sc == cfg.k_rewind || sc == cfg.k_stats || sc == cfg.k_scan || sc == cfg.k_aa || sc == cfg.k_cputurbo || sc == cfg.k_fast ||
        sc == cfg.k_pause || sc == cfg.k_shot || sc == cfg.k_snap || sc == cfg.k_snapload) return;
    if (repeat) return;
    key_set(sc_to_oric(sc), down);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SIZE: layout_update(); return 0;
    case WM_GETMINMAXINFO:
        if (!fullscreen) {
            MINMAXINFO *mm = (MINMAXINFO *)l;
            int fw, fh, a, b;
            frame_extra(&fw, &fh);
            step_dims(1, &a, &b);
            mm->ptMinTrackSize.x = a + fw;
            mm->ptMinTrackSize.y = b + fh;
        }
        return 0;
    case WM_SIZING: {
        RECT *r = (RECT *)l;
        MONITORINFO mi;
        int fw, fh, cw, ch, maxw, maxh, st, best = 1, bestd = 1 << 30, a, b, target_w, target_h;
        frame_extra(&fw, &fh);
        cw = (r->right - r->left) - fw; ch = (r->bottom - r->top) - fh;
        mi.cbSize = sizeof mi;
        GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        maxw = (mi.rcWork.right - mi.rcWork.left) - fw; maxh = (mi.rcWork.bottom - mi.rcWork.top) - fh;
        for (st = 1; st <= MAX_STEP; st++) {
            int d;
            step_dims(st, &a, &b);
            if (st > 1 && (a > maxw || b > maxh)) break;
            d = abs(a - cw) + abs(b - ch);
            if (d < bestd) { bestd = d; best = st; }
        }
        step_dims(best, &a, &b);
        target_w = a + fw; target_h = b + fh;
        switch (w) {
        case WMSZ_LEFT: case WMSZ_TOPLEFT: case WMSZ_BOTTOMLEFT: r->left = r->right - target_w; break;
        default: r->right = r->left + target_w; break;
        }
        switch (w) {
        case WMSZ_TOP: case WMSZ_TOPLEFT: case WMSZ_TOPRIGHT: r->top = r->bottom - target_h; break;
        default: r->bottom = r->top + target_h; break;
        }
        return TRUE;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc = BeginPaint(h, &ps);
        if (use_gpu && mode != MODE_NOROM) { EndPaint(h, &ps); gpu_present(); return 0; }
        GetClientRect(h, &rc);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        if (mode == MODE_NOROM) {
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
            const char *missing = tr("ROM Atmos not found (atmos.rom, 16384 bytes).");
            const char *instructions = tr("Place it next to oric.exe (or in roms\\) or drop a .rom file here.");
            TextOutA(dc, 20, 20, missing, (int)strlen(missing));
            TextOutA(dc, 20, 44, instructions, (int)strlen(instructions));
        } else present_dc(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (m == WM_SYSKEYDOWN && w == VK_F4) break;
        on_key(w, l, 1); return 0;
    case WM_KEYUP: case WM_SYSKEYUP:
        on_key(w, l, 0); return 0;
    case WM_CHAR:
        if (mode == MODE_BROWSER && w > 32 && w < 127) browser_jump((char)w);
        return 0;
    case WM_KILLFOCUS: kbd_clear(); return 0;
    case WM_CONTEXTMENU: {
        int px = (int)(short)LOWORD(l), py = (int)(short)((l >> 16) & 0xFFFF);
        if (l == -1) { POINT pt; GetCursorPos(&pt); px = pt.x; py = pt.y; }
        show_context_menu(px, py);
        return 0;
    }
    case WM_SETCURSOR:
        if (fullscreen && LOWORD(l) == HTCLIENT) { SetCursor(NULL); return TRUE; }
        break;
    case WM_DROPFILES: {
        HDROP hd = (HDROP)w;
        static char names[8][MAX_PATH];
        UINT n = DragQueryFileA(hd, 0xFFFFFFFF, NULL, 0), i;
        int c = 0;
        for (i = 0; i < n && c < 8; i++) { DragQueryFileA(hd, i, names[c], MAX_PATH); c++; }
        DragFinish(hd);
        handle_files(names, c);
        SetForegroundWindow(h);
        SetFocus(h);
        return 0;
    }
    }
    return DefWindowProcA(h, m, w, l);
}

static LONGLONG qpc(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cl, int ns)
{
    WNDCLASSA wc;
    MSG msg;
    LARGE_INTEGER fq;
    LONGLONG freq, next_t, stat_t0 = 0;
    char *p;
    int i, cw, ch, wx, wy;
    RECT wa, rc;
    (void)hp; (void)cl; (void)ns;

    GetModuleFileNameA(NULL, exe_dir, MAX_PATH);
    p = strrchr(exe_dir, '\\'); if (p) *p = 0;
    snprintf(ini_path, MAX_PATH, "%s\\settings.ini", exe_dir);
    settings_load();

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "OricAtmosEmu"; wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    RegisterClassA(&wc);

    SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    {
        int fw, fh, a, b;
        frame_extra(&fw, &fh);
        step_dims(step_fit((wa.right - wa.left) - fw, (wa.bottom - wa.top) - fh), &a, &b);
        cw = a; ch = b;
    }
    rc.left = 0; rc.top = 0; rc.right = cw; rc.bottom = ch;
    AdjustWindowRect(&rc, WIN_STYLE, FALSE);
    wx = wa.left + ((wa.right - wa.left) - (rc.right - rc.left)) / 2;
    wy = wa.top + ((wa.bottom - wa.top) - (rc.bottom - rc.top)) / 2;
    hwnd = CreateWindowExA(0, "OricAtmosEmu", "Oric Atmos", WIN_STYLE | WS_VISIBLE,
                           wx, wy, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, hi, NULL);
    DragAcceptFiles(hwnd, TRUE);
    timeBeginPeriod(1);
    audio_init();
    QueryPerformanceFrequency(&fq); freq = fq.QuadPart;
    layout_update();

    roms_init();
    if (!have_basic) { mode = MODE_NOROM; InvalidateRect(hwnd, NULL, TRUE); }
    else {
        if (!capture_font()) ui_error(tr("The ROM character set could not be read."));
        mode = MODE_RUN;
        renderer_apply();
        if (cfg.fullscreen) toggle_fullscreen();
        {
            static char names[8][MAX_PATH];
            int c = 0;
            for (i = 1; i < __argc && c < 8; i++) { snprintf(names[c], MAX_PATH, "%s", __argv[i]); c++; }
            if (c) handle_files(names, c);
            else if (cfg.start_browser) { vram = bram; browser_enter(); }
            else boot_machine(0, 0);
        }
    }

    next_t = qpc();
    for (;;) {
        LONGLONG now, frame_ticks;
        int n;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg); DispatchMessageA(&msg);
        }
        audio_pump();
        if (mode == MODE_NOROM) { Sleep(20); continue; }
        now = qpc();
        if (note[0] && GetTickCount() > note_until) { note[0] = 0; update_title(); }
        if (show_stats && now - stat_t0 >= freq) {
            double dt = (double)(now - stat_t0) / (double)freq;
            snprintf(stats_str, sizeof stats_str, tr(
                     "| %.2f MHz | %.0f fps | IRQ %.0f/s | NMI %ld | T1L=%04X ACR=%02X IER=%02X | PC=%04X mem=%d %s"),
                     stat_cyc / dt / 1e6, stat_frames / dt, stat_irq / dt, stat_nmi,
                     via.t1l, via.acr, via.ier, PC, rom_mode, "");
            if (disk_on)
                snprintf(stats_str + strlen(stats_str), sizeof stats_str - strlen(stats_str), tr(
                         "| DISK ctl=%02X cmds=%ld last=%02X err=%02X bytes=%ld track=%d"),
                         md_ctl, fdc_ncmd, fdc_lastcmd, fdc_laststatus, fdc_nbytes, fdc.head[fdc.drive]);
            update_title();
            stat_cyc = stat_irq = stat_frames = 0; stat_t0 = now;
        }
        frame_ticks = freq * frame_lines * 64 / 1000000;
        if (now < next_t) {
            if (next_t - now > freq / 1000) Sleep(1);
            continue;
        }
        n = (mode == MODE_RUN && (turbo || boot_turbo > 0 ||
                                  (cfg.fast_tape && gen_state && tape_motor) ||
                                  (cfg.fast_disk && disk_on && fdc_hot > 0))) ? 8 : 1;
        if (mode == MODE_RUN && paused) {
        } else if (mode == MODE_RUN) {
            audio_muted = (n > 1);
            for (i = 0; i < n; i++) { emu_frame(); if (boot_turbo > 0) boot_turbo--; }
        } else {
            video_only_frame();
        }
        present();
        next_t += frame_ticks;
        if (n > 1 || now - next_t > freq / 8) next_t = now + frame_ticks;
    }
done:
    settings_save();
    gpu_shutdown();
    if (audio_ok) { waveOutReset(hwo); waveOutClose(hwo); }
    timeEndPeriod(1);
    return 0;
}
#endif
