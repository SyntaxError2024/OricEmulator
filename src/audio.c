#include "audio.h"
#include "ay.h"
#include "via.h"
#include "tape.h"
#include "fdc.h"

short ring[RING];
volatile int ring_r, ring_w;
int audio_muted;
double out_phase, cps_base = 1000000.0 / SR;
int mix_sum, mix_n, ay_acc;
static double dc_x, dc_y;
static double tph, bitclk;
static int bitidx, nval, nctr;
static u32 snoise = 12345;

int ring_fill(void) { return (ring_w - ring_r) & (RING - 1); }

int load_sound(double cps)
{
    double amp = 6000.0 * cfg.loadvol / 100.0;
    int s = 0;
    if (!cfg.loadsnd) return 0;
    if (tape_act > 0) {
        int bit = (tape_last >> bitidx) & 1;
        tape_act -= (int)cps;
        tph += (bit ? 2400.0 : 1200.0) / SR; if (tph >= 1.0) tph -= 1.0;
        s += (tph < 0.5) ? (int)amp : -(int)amp;
        bitclk += 1.0;
        if (bitclk >= 18.3) { bitclk -= 18.3; bitidx = (bitidx + 1) & 7; }
    }
    if (gen_state == 2) s += tape_in ? (int)amp : -(int)amp;
    if (disk_act > 0) {
        disk_act -= (int)cps;
        if ((nctr++ & 7) == 0) { snoise = snoise * 1664525u + 1013904223u; nval = (snoise & 0x10000) ? 1 : -1; }
        s += (int)(nval * amp * 0.5);
    }
    if (click_env > 0.01) {
        snoise = snoise * 1664525u + 1013904223u;
        s += (int)(((snoise & 0x10000) ? 1 : -1) * click_env * amp * 1.5);
        click_env *= 0.996;
    }
    return s;
}

void audio_push(int v)
{
    int w = ring_w, nx = (w + 1) & (RING - 1);
    if (nx == ring_r) return;
    ring[w] = (short)v;
    ring_w = nx;
}

void audio_run(int cy)
{
    double cps = cps_base * (1.0 + 0.02 * ((double)ring_fill() - 2048.0) / 8192.0);
    ay_acc += cy;
    while (ay_acc >= 8) {
        ay_acc -= 8;
        mix_sum += ay_tick(); mix_n++;
        out_phase += 8.0;
        while (out_phase >= cps) {
            double x, y;
            int v;
            out_phase -= cps;
            x = (double)mix_sum / (mix_n ? mix_n : 1);
            mix_sum = 0; mix_n = 0;
            y = x - dc_x + 0.997 * dc_y; dc_x = x; dc_y = y;
            v = (int)(y * cfg.volume / 100.0) + (int)(load_sound(cps) * cfg.volume / 100.0);
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            audio_push(v);
        }
    }
}

#ifdef _WIN32
#define NBUF 6
#define ABUFS 512
HWAVEOUT hwo;
static WAVEHDR whdr[NBUF];
static short wbuf[NBUF][ABUFS];
int audio_ok;

static void audio_fill(int i)
{
    int k, avail = ring_fill();
    short last = 0;
    for (k = 0; k < ABUFS; k++) {
        if (k < avail) { last = ring[ring_r]; ring_r = (ring_r + 1) & (RING - 1); wbuf[i][k] = last; }
        else wbuf[i][k] = (short)(last / 2);
    }
}

void audio_init(void)
{
    WAVEFORMATEX wf;
    int i;
    memset(&wf, 0, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = SR;
    wf.wBitsPerSample = 16; wf.nBlockAlign = 2; wf.nAvgBytesPerSec = SR * 2;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return;
    for (i = 0; i < NBUF; i++) {
        memset(&whdr[i], 0, sizeof whdr[i]);
        whdr[i].lpData = (LPSTR)wbuf[i]; whdr[i].dwBufferLength = ABUFS * 2;
        waveOutPrepareHeader(hwo, &whdr[i], sizeof(WAVEHDR));
        memset(wbuf[i], 0, sizeof wbuf[i]);
        waveOutWrite(hwo, &whdr[i], sizeof(WAVEHDR));
    }
    audio_ok = 1;
}

void audio_pump(void)
{
    int i;
    if (!audio_ok) return;
    for (i = 0; i < NBUF; i++)
        if (whdr[i].dwFlags & WHDR_DONE) {
            audio_fill(i);
            whdr[i].dwFlags &= ~WHDR_DONE;
            waveOutWrite(hwo, &whdr[i], sizeof(WAVEHDR));
        }
}
#endif
