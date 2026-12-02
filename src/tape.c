#include "tape.h"
#include "render.h"
#include "via.h"

u8 *tape;
size_t tape_len, tape_pos;
int tape_act;
u8 tape_last;
int pending_run;
long hook_frame;
char tape_name[MAX_PATH];
int tape_parts;
static u8 *rec_buf;
static size_t rec_len, rec_cap;
static int rec_cy, rec_state, rec_bit;
static u8 rec_byte;

int gen_state, gen_phase, gen_bit, gen_leader, gen_curbit, gen_gapbytes, gen_isgap, gen_gap_used;
size_t gen_pos, gen_gap_at;
u8 gen_byte;
double gen_t;
long gen_idle;

void tape_set_level(int l) { tape_in = l; cb1_update(); }

int tape_part_no(const char *name)
{
    const char *d = strrchr(name, '.');
    int i, v = 0;
    if (!d) return -2;
    if (_stricmp(d, ".tap") == 0) return -1;
    if ((d[1] != 't' && d[1] != 'T') || (d[2] != 'a' && d[2] != 'A') || !d[3]) return -2;
    for (i = 3; d[i]; i++) { if (d[i] < '0' || d[i] > '9' || i > 5) return -2; v = v * 10 + (d[i] - '0'); }
    return v;
}

int tape_load(const char *path)
{
    size_t n, i, total = 0;
    u8 *all = NULL;
    char cur[MAX_PATH];
    const char *dot = strrchr(path, '.'), *sep1 = strrchr(path, '\\'), *sep2 = strrchr(path, '/');
    int baselen, part, next;
    if (sep2 > sep1) sep1 = sep2;
    baselen = (dot && (!sep1 || dot > sep1)) ? (int)(dot - path) : (int)strlen(path);
    next = tape_part_no(path) + 1;
    if (next < 1) next = 1;
    tape_parts = 0;
    for (part = 0; part < 1000; part++) {
        u8 *b, *nb;
        if (part == 0) snprintf(cur, sizeof cur, "%s", path);
        else snprintf(cur, sizeof cur, "%.*s.ta%d", baselen, path, next++);
        b = file_read(cur, &n);
        if (!b) { if (part == 0) { ui_error(tr("Could not read the tape (.tap).")); return 0; } break; }
        nb = (u8 *)realloc(all, total + n);
        if (!nb) { free(b); free(all); return 0; }
        all = nb; memcpy(all + total, b, n); total += n; free(b);
        tape_parts++;
    }
    if (total < 8) { free(all); ui_error(tr("Tape image is too short or invalid.")); return 0; }
    free(tape);
    tape = all; tape_len = total; tape_pos = 0; n = total;
    snprintf(tape_name, MAX_PATH, "%s", path);
    pending_run = 0;
    i = 0;
    while (i < n && tape[i] == 0x16) i++;
    if (i >= 3 && i + 4 < n && tape[i] == 0x24) {
        u8 type = tape[i + 3], autorun = tape[i + 4];
        if (type == 0x00 && autorun == 0) pending_run = 1;
    }
    return 1;
}

static int gen_bit_value(void)
{
    int i = gen_bit, ones, k;
    if (gen_isgap) return 1;
    if (i == 0) return 0;
    if (i <= 8) return (gen_byte >> (i - 1)) & 1;
    if (i == 9) { for (ones = 0, k = 0; k < 8; k++) ones += (gen_byte >> k) & 1; return (1 + ones) & 1; }
    return 1;
}

static void gen_load_byte(void)
{
    if (gen_leader > 0) { gen_leader--; gen_byte = 0x16; gen_isgap = 0; }
    else if (gen_gapbytes > 0) { gen_gapbytes--; gen_isgap = 1; gen_byte = 0xFF; }
    else if (gen_pos < tape_len) {
        if (gen_pos == gen_gap_at && !gen_gap_used) {
            gen_gap_used = 1; gen_gapbytes = GEN_GAP - 1; gen_isgap = 1; gen_byte = 0xFF;
        } else { gen_isgap = 0; gen_byte = tape[gen_pos++]; }
    }
    else { gen_state = 0; tape_set_level(0); }
}

void gen_halt(void)
{
    gen_state = 0; gen_idle = 0;
    if (tape_in) tape_set_level(0);
}

void gen_start(void)
{
    size_t p = tape_pos;
    gen_state = 0; gen_leader = 0; gen_idle = 0;
    gen_gap_at = (size_t)-1; gen_gap_used = 0; gen_gapbytes = 0; gen_isgap = 0;
    if (tape_in) tape_set_level(0);
    if (!tape || p >= tape_len) return;
    if (tape[p] == 0x16) {
        size_t q = p;
        while (q < tape_len && tape[q] == 0x16) q++;
        if (q < tape_len && tape[q] == 0x24 && q > p) {
            size_t z = q + 10;
            while (z < tape_len && tape[z] != 0) z++;
            gen_gap_at = z + 1;
            p = q; gen_leader = GEN_LEADER;
        }
    }
    gen_pos = p; gen_state = 1; gen_t = 20000;
}

void gen_stop(void)
{
    if (gen_state && gen_pos > tape_pos) {
        size_t q, r;
        tape_pos = gen_pos;
        q = tape_pos; r = tape_pos;
        while (q > 0 && tape[q - 1] == 0x16) q--;
        while (r < tape_len && tape[r] == 0x16) r++;
        if (r < tape_len && tape[r] == 0x24 && r > q) tape_pos = q;
    }
    gen_halt();
}

void tape_tick(int cy)
{
    if (!tape_motor) return;
    rec_cy += cy;
    if (!gen_state) {
        if (cfg.fast_tape && tape && tape_pos < tape_len) { gen_idle += cy; if (gen_idle > 30000) gen_start(); }
        return;
    }
    gen_t -= cy;
    while (gen_t <= 0 && gen_state) {
        if (gen_state == 1) { gen_state = 2; gen_phase = 2; gen_bit = 13; }
        if (gen_phase == 0) {
            tape_set_level(1); gen_phase = 1; gen_t += SAMPLE_CYC;
        } else if (gen_phase == 1) {
            tape_set_level(0); gen_phase = 2; gen_t += SAMPLE_CYC * (gen_curbit ? 1 : 2);
        } else {
            gen_bit++;
            if (gen_bit > 13) { gen_load_byte(); gen_bit = 0; if (!gen_state) break; }
            gen_curbit = gen_bit_value(); gen_phase = 0;
        }
    }
}

static void rec_push(u8 b)
{
    if (rec_len >= rec_cap) {
        size_t nc = rec_cap ? rec_cap * 2 : 4096;
        u8 *nb = (u8 *)realloc(rec_buf, nc);
        if (!nb) return;
        rec_buf = nb; rec_cap = nc;
    }
    rec_buf[rec_len++] = b;
}

void tape_rec_edge(int level)
{
    int dt, bit;
    if (!level) return;
    dt = rec_cy;
    rec_cy = 0;
    if (dt < 200 || dt > 1500) return;
    bit = (dt < 560) ? 1 : 0;
    switch (rec_state) {
    case 0: /* attente bit de start (0) */
        if (bit == 0) { rec_state = 1; rec_bit = 0; rec_byte = 0; }
        break;
    case 1: /* 8 bits de donnees LSB-first */
        if (bit) rec_byte |= (u8)(1 << rec_bit);
        if (++rec_bit >= 8) rec_state = 2;
        break;
    case 2: /* bit de parite */
        rec_state = 3;
        break;
    case 3: /* bit de stop (1) */
        if (bit == 1) { rec_push(rec_byte); rec_state = 0; }
        else { rec_state = 1; rec_bit = 0; rec_byte = 0; }
        break;
    }
}

void tape_rec_flush(void)
{
    char name[64] = "tape", path[MAX_PATH], note[128];
    size_t i = 0;
    int n = 0, suffix = 1;
    FILE *f;
    if (rec_len > 0 && cfg.tape_dir[0]) {
        CreateDirectoryA(cfg.tape_dir, NULL);
        while (i < rec_len && rec_buf[i] == 0x16) i++;
        if (i + 10 < rec_len && rec_buf[i] == 0x24) {
            i += 10;
            while (i < rec_len && rec_buf[i] != 0 && n < (int)sizeof(name) - 1) {
                char c = (char)rec_buf[i++];
                if (c < 32 || c > 126 || strchr("\\/:*?\"<>|", c)) c = '_';
                name[n++] = c;
            }
            while (n > 0 && name[n - 1] == ' ') n--;
            if (n > 0) name[n] = 0;
        }
        snprintf(path, MAX_PATH, "%s\\%s.tap", cfg.tape_dir, name);
        while (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES && suffix < 1000)
            snprintf(path, MAX_PATH, "%s\\%s_%d.tap", cfg.tape_dir, name, suffix++);
        f = fopen(path, "wb");
        if (f) {
            fwrite(rec_buf, 1, rec_len, f);
            fclose(f);
            snprintf(note, sizeof note, tr("Tape saved: %s.tap"), name);
            show_note(note);
        }
    }
    rec_len = 0; rec_state = 0; rec_cy = 0;
}
