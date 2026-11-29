#include "render.h"
#include "ula.h"
#include "bus.h"
#include "cpu.h"
#include "via.h"
#include "fdc.h"
#include "tape.h"
#include "browser.h"

int sx = 1, sy = 1, dest_x, dest_y, disp_w = VW, disp_h = VH, fullscreen, turbo;
int show_stats;
char note[96];
DWORD note_until;
char stats_str[320];

#ifdef _WIN32

HWND hwnd;
BITMAPINFO bmi;
u32 *scaled;
static u32 *hbuf, *inter;
int use_gpu;
static WINDOWPLACEMENT wp_saved;
static LONG_PTR style_saved;

void step_dims(int st, int *ox, int *oy)
{
    *oy = VH * st;
    *ox = cfg.aspect_43 ? (int)((VH * st * 4 + 1) / 3) : (VW * st);
}

int step_fit(int W, int H)
{
    int st, best = 1, w, h;
    for (st = 1; st <= MAX_STEP; st++) {
        step_dims(st, &w, &h);
        if (w <= W && h <= H) best = st;
    }
    return best;
}

void frame_extra(int *fw, int *fh)
{
    RECT r;
    r.left = r.top = r.right = r.bottom = 0;
    AdjustWindowRect(&r, WIN_STYLE, FALSE);
    *fw = r.right - r.left; *fh = r.bottom - r.top;
}

void layout_update(void)
{
    RECT rc;
    int W, H, st;
    if (!hwnd) return;
    GetClientRect(hwnd, &rc);
    W = rc.right; H = rc.bottom;
    st = step_fit(W, H);
    if (st < 1) st = 1;
    sx = st;
    sy = st;

    if (fullscreen) {
        if (cfg.aspect_43) {
            if (W * 3 > H * 4) {
                disp_h = H;
                disp_w = (int)((H * 4 + 1) / 3);
            } else {
                disp_w = W;
                disp_h = (int)((W * 3 + 1) / 4);
            }
        } else {
            disp_w = VW * sx;
            disp_h = VH * sy;
        }
    } else {
        step_dims(st, &disp_w, &disp_h);
    }
    dest_x = (W - disp_w) / 2; dest_y = (H - disp_h) / 2;
    if (dest_x < 0) dest_x = 0;
    if (dest_y < 0) dest_y = 0;

    if (use_gpu) {
        free(scaled); free(hbuf); scaled = NULL; hbuf = NULL;
        gpu_resize();
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }
    free(scaled); free(hbuf);
    scaled = (u32 *)malloc((size_t)(VW * sx) * (size_t)(VH * sy) * 4);
    hbuf = (u32 *)malloc((size_t)(VW * sx) * (size_t)(VH * 3) * 4);
    if (!inter) inter = (u32 *)malloc((size_t)(VW * 3) * (size_t)(VH * 3) * 4);
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = VW * sx; bmi.bmiHeader.biHeight = -(VH * sy);
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    InvalidateRect(hwnd, NULL, TRUE);
}

static u32 mulc(u32 p, u32 m)
{
    return (((p & 0xFF00FF) * m >> 8) & 0xFF00FF) | (((p & 0x00FF00) * m >> 8) & 0x00FF00);
}

static u32 mixc(u32 a, u32 b, u32 w)
{
    u32 iw = 256 - w;
    u32 rb = (((a & 0xFF00FF) * iw + (b & 0xFF00FF) * w + 0x800080) >> 8) & 0xFF00FF;
    u32 g  = (((a & 0x00FF00) * iw + (b & 0x00FF00) * w + 0x008000) >> 8) & 0x00FF00;
    return rb | g;
}

static u32 mix4(u32 a, u32 b, u32 c, u32 d, const int *w)
{
    int sh, res = 0;
    for (sh = 16; sh >= 0; sh -= 8) {
        int v = (int)((a >> sh) & 255) * w[0] + (int)((b >> sh) & 255) * w[1] +
                (int)((c >> sh) & 255) * w[2] + (int)((d >> sh) & 255) * w[3] + 128;
        v >>= 8;
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        res |= v << sh;
    }
    return (u32)res;
}

static u32 pxc(int x, int y)
{
    if (x < 0) x = 0; else if (x >= VW) x = VW - 1;
    if (y < 0) y = 0; else if (y >= VH) y = VH - 1;
    return fb[y][x];
}

static void filt_nearest(void)
{
    int y, x, k;
    size_t stride = (size_t)(VW * sx);
    for (y = 0; y < VH; y++) {
        u32 *row = scaled + (size_t)y * sy * stride;
        for (x = 0; x < VW; x++) { u32 p = fb[y][x]; for (k = 0; k < sx; k++) row[x * sx + k] = p; }
        for (k = 1; k < sy; k++) memcpy(row + (size_t)k * stride, row, stride * 4);
    }
}

static int aa_w(int n, int j)
{
    double d = 0.5 - (j + 0.5) / n;
    if (d < 0) d = -d;
    return (int)(256.0 * d);
}

static void hsmooth(u32 *dst, const u32 *src)
{
    int x, j, aw[MAX_STEP + 1];
    for (j = 0; j < sx; j++) aw[j] = aa_w(sx, j);
    for (x = 0; x < VW; x++) {
        u32 c = src[x], l = src[x > 0 ? x - 1 : x], r = src[x < VW - 1 ? x + 1 : x];
        for (j = 0; j < sx; j++) {
            u32 n = (j < sx / 2) ? l : r;
            dst[x * sx + j] = aw[j] ? mixc(c, n, (u32)aw[j]) : c;
        }
    }
}

static void filt_bilinear(void)
{
    int y, x, k, av[MAX_STEP + 1];
    size_t stride = (size_t)(VW * sx);
    for (k = 0; k < sy; k++) av[k] = aa_w(sy, k);
    for (y = 0; y < VH; y++) hsmooth(hbuf + (size_t)y * stride, fb[y]);
    for (y = 0; y < VH; y++)
        for (k = 0; k < sy; k++) {
            u32 *dst = scaled + ((size_t)y * sy + k) * stride;
            const u32 *c = hbuf + (size_t)y * stride;
            const u32 *n = hbuf + (size_t)((k < sy / 2) ? (y > 0 ? y - 1 : y) : (y < VH - 1 ? y + 1 : y)) * stride;
            if (!av[k]) memcpy(dst, c, stride * 4);
            else for (x = 0; x < (int)stride; x++) dst[x] = mixc(c[x], n[x], (u32)av[k]);
        }
}

static void cubic_tables(int n, int *boff, int w[][4])
{
    int j;
    for (j = 0; j < n; j++) {
        double p = (j + 0.5) / n - 0.5, t, t2, t3, c[4];
        int i, sum = 0;
        if (p < 0) { boff[j] = -1; t = p + 1.0; } else { boff[j] = 0; t = p; }
        t2 = t * t; t3 = t2 * t;
        c[0] = -0.5 * t3 + t2 - 0.5 * t;
        c[1] = 1.5 * t3 - 2.5 * t2 + 1.0;
        c[2] = -1.5 * t3 + 2.0 * t2 + 0.5 * t;
        c[3] = 0.5 * t3 - 0.5 * t2;
        for (i = 0; i < 4; i++) { w[j][i] = (int)floor(c[i] * 256.0 + 0.5); sum += w[j][i]; }
        w[j][1] += 256 - sum;
    }
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void filt_bicubic(void)
{
    int y, x, j, k, bo[MAX_STEP + 1], bw[MAX_STEP + 1][4];
    size_t stride = (size_t)(VW * sx);
    if (stride * VH * sy > 4000000u || sx != sy) { filt_bilinear(); return; }
    cubic_tables(sx, bo, bw);
    for (y = 0; y < VH; y++) {
        u32 *dst = hbuf + (size_t)y * stride;
        for (x = 0; x < VW; x++)
            for (j = 0; j < sx; j++) {
                int b = x + bo[j];
                dst[x * sx + j] = mix4(fb[y][clampi(b - 1, 0, VW - 1)], fb[y][clampi(b, 0, VW - 1)],
                                       fb[y][clampi(b + 1, 0, VW - 1)], fb[y][clampi(b + 2, 0, VW - 1)], bw[j]);
            }
    }
    for (y = 0; y < VH; y++)
        for (k = 0; k < sy; k++) {
            u32 *dst = scaled + ((size_t)y * sy + k) * stride;
            int b = y + bo[k];
            const u32 *r0 = hbuf + (size_t)clampi(b - 1, 0, VH - 1) * stride, *r1 = hbuf + (size_t)clampi(b, 0, VH - 1) * stride;
            const u32 *r2 = hbuf + (size_t)clampi(b + 1, 0, VH - 1) * stride, *r3 = hbuf + (size_t)clampi(b + 2, 0, VH - 1) * stride;
            for (x = 0; x < (int)stride; x++) dst[x] = mix4(r0[x], r1[x], r2[x], r3[x], bw[k]);
        }
}

static void filt_scale2x(void)
{
    int x, y, W2 = VW * 2;
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x++) {
            u32 B = pxc(x, y - 1), D = pxc(x - 1, y), E = fb[y][x], F = pxc(x + 1, y), H = pxc(x, y + 1);
            u32 e0 = E, e1 = E, e2 = E, e3 = E;
            if (B != H && D != F) { e0 = (D == B) ? D : E; e1 = (B == F) ? F : E; e2 = (D == H) ? D : E; e3 = (H == F) ? F : E; }
            inter[(size_t)(2 * y) * W2 + 2 * x] = e0;     inter[(size_t)(2 * y) * W2 + 2 * x + 1] = e1;
            inter[(size_t)(2 * y + 1) * W2 + 2 * x] = e2; inter[(size_t)(2 * y + 1) * W2 + 2 * x + 1] = e3;
        }
}

static void filt_scale3x(void)
{
    int x, y, i, W3 = VW * 3;
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x++) {
            u32 A = pxc(x - 1, y - 1), B = pxc(x, y - 1), C = pxc(x + 1, y - 1);
            u32 D = pxc(x - 1, y),     E = fb[y][x],      F = pxc(x + 1, y);
            u32 G = pxc(x - 1, y + 1), H = pxc(x, y + 1), I = pxc(x + 1, y + 1);
            u32 e[9];
            for (i = 0; i < 9; i++) e[i] = E;
            if (B != H && D != F) {
                e[0] = (D == B && B != F && D != H) ? D : E;
                e[1] = ((D == B && B != F && D != H && E != C) || (B == F && B != D && F != H && E != A)) ? B : E;
                e[2] = (B == F && B != D && F != H) ? F : E;
                e[3] = ((D == B && B != F && D != H && E != G) || (D == H && D != B && H != F && E != A)) ? D : E;
                e[5] = ((B == F && B != D && F != H && E != I) || (H == F && D != H && B != F && E != C)) ? F : E;
                e[6] = (D == H && D != B && H != F) ? D : E;
                e[7] = ((D == H && D != B && H != F && E != I) || (H == F && D != H && B != F && E != G)) ? H : E;
                e[8] = (H == F && D != H && B != F) ? F : E;
            }
            for (i = 0; i < 9; i++) inter[(size_t)(3 * y + i / 3) * W3 + 3 * x + i % 3] = e[i];
        }
}

static void filt_eagle(void)
{
    int x, y, W2 = VW * 2;
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x++) {
            u32 A = pxc(x - 1, y - 1), B = pxc(x, y - 1), C = pxc(x + 1, y - 1);
            u32 D = pxc(x - 1, y),     E = fb[y][x],      F = pxc(x + 1, y);
            u32 G = pxc(x - 1, y + 1), H = pxc(x, y + 1), I = pxc(x + 1, y + 1);
            inter[(size_t)(2 * y) * W2 + 2 * x] = (D == A && A == B) ? A : E;
            inter[(size_t)(2 * y) * W2 + 2 * x + 1] = (B == C && C == F) ? C : E;
            inter[(size_t)(2 * y + 1) * W2 + 2 * x] = (D == G && G == H) ? G : E;
            inter[(size_t)(2 * y + 1) * W2 + 2 * x + 1] = (F == I && I == H) ? I : E;
        }
}

static u32 smooth_corner(u32 E, u32 s1, u32 s2, u32 d, int guard)
{
    if (!guard || s1 != s2 || s1 == E) return E;
    return mixc(E, s1, d == s1 ? 192 : 128);
}

static void filt_smooth2x(void)
{
    int x, y, W2 = VW * 2;
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x++) {
            u32 A = pxc(x - 1, y - 1), B = pxc(x, y - 1), C = pxc(x + 1, y - 1);
            u32 D = pxc(x - 1, y),     E = fb[y][x],      F = pxc(x + 1, y);
            u32 G = pxc(x - 1, y + 1), H = pxc(x, y + 1), I = pxc(x + 1, y + 1);
            int guard = (B != H && D != F);
            inter[(size_t)(2 * y) * W2 + 2 * x] = smooth_corner(E, D, B, A, guard);
            inter[(size_t)(2 * y) * W2 + 2 * x + 1] = smooth_corner(E, F, B, C, guard);
            inter[(size_t)(2 * y + 1) * W2 + 2 * x] = smooth_corner(E, D, H, G, guard);
            inter[(size_t)(2 * y + 1) * W2 + 2 * x + 1] = smooth_corner(E, F, H, I, guard);
        }
}

static void inter_to_scaled(int f)
{
    int W2 = VW * f, H2 = VH * f, X, Y, y2, x, k, kk = sx / f;
    size_t stride = (size_t)(VW * sx);
    static int xi[VW * MAX_STEP + 8], xw[VW * MAX_STEP + 8];
    if (sx % f == 0) {
        for (y2 = 0; y2 < H2; y2++) {
            u32 *row = scaled + (size_t)y2 * kk * stride;
            for (x = 0; x < W2; x++) { u32 p = inter[(size_t)y2 * W2 + x]; for (k = 0; k < kk; k++) row[x * kk + k] = p; }
            for (k = 1; k < kk; k++) memcpy(row + (size_t)k * stride, row, stride * 4);
        }
        return;
    }
    for (X = 0; X < (int)stride; X++) {
        double u = ((double)X + 0.5) * W2 / (double)stride - 0.5;
        int x0 = (int)floor(u);
        xw[X] = (int)(256.0 * (u - x0));
        xi[X] = x0;
    }
    for (y2 = 0; y2 < H2; y2++) {
        u32 *dst = hbuf + (size_t)y2 * stride;
        const u32 *src = inter + (size_t)y2 * W2;
        for (X = 0; X < (int)stride; X++) {
            u32 a = src[clampi(xi[X], 0, W2 - 1)], b = src[clampi(xi[X] + 1, 0, W2 - 1)];
            dst[X] = xw[X] ? mixc(a, b, (u32)xw[X]) : a;
        }
    }
    for (Y = 0; Y < VH * sy; Y++) {
        double v = ((double)Y + 0.5) * H2 / (double)(VH * sy) - 0.5;
        int y0 = (int)floor(v), wv = (int)(256.0 * (v - y0));
        const u32 *r0 = hbuf + (size_t)clampi(y0, 0, H2 - 1) * stride, *r1 = hbuf + (size_t)clampi(y0 + 1, 0, H2 - 1) * stride;
        u32 *dst = scaled + (size_t)Y * stride;
        if (!wv) memcpy(dst, r0, stride * 4);
        else for (X = 0; X < (int)stride; X++) dst[X] = mixc(r0[X], r1[X], (u32)wv);
    }
}

static u32 flick_seed = 1;

static u32 glowc(u32 c, u32 l, u32 r, int g)
{
    int sh;
    u32 res = 0;
    for (sh = 16; sh >= 0; sh -= 8) {
        int cc = (int)((c >> sh) & 255), avg = (int)((((l >> sh) & 255) + ((r >> sh) & 255)) >> 1), d = avg - cc;
        if (d > 0) cc += d * g >> 8;
        res |= (u32)cc << sh;
    }
    return res;
}

static void crt_post(void)
{
    int Y, X, k, wk[MAX_STEP + 1], bl, fm, rm = 256, r, hglow, g;
    size_t stride = (size_t)(VW * sx);
    double s = cfg.scan_strength / 100.0, a = cfg.crt_flicker / 100.0;
    static u32 rowbuf[VW * MAX_STEP + 8];

    bl = (int)(256.0 * cfg.crt_glow / 100.0 * 0.8);
    g = (int)(0.60 * cfg.crt_glow / 100.0 * 256.0);
    r = sx / 2 > 0 ? sx / 2 : 1;
    for (k = 0; k < sy; k++) {
        if (sy == 1) wk[k] = 256;
        else if (sy == 2) wk[k] = (k == 0) ? 256 : (int)(256.0 * (1.0 - s * 0.85));
        else {
            double t = (k + 0.5) / sy, d = (t - 0.5) / 0.32;
            wk[k] = (int)(256.0 * (1.0 - s * (1.0 - exp(-d * d))));
        }
    }
    hglow = g > 0 && ((size_t)stride * VH * sy <= 4000000u);
    flick_seed = flick_seed * 1664525u + 1013904223u;
    fm = 256 - (int)(256.0 * a * 0.04 * (double)((flick_seed >> 16) & 255) / 255.0);

    for (Y = 0; Y < VH * sy; Y++) {
        int y = Y / sy, w;
        u32 *row = scaled + (size_t)Y * stride;
        k = Y % sy;
        if (k == 0) {
            double hum = 0.5 + 0.5 * sin(6.2831853 * y / (double)VH + frame_counter * 0.09);
            rm = (int)(fm * (1.0 - 0.03 * a * hum));
        }
        w = wk[k];
        if (sy == 1 && (y & 1)) w = (int)(256.0 * (1.0 - s * 0.6));
        {
            u32 lastp = 0xFFFFFFFFu, lastout = 0;
            for (X = 0; X < (int)stride; X++) {
                u32 p = row[X];
                if (p != lastp) {
                    int lum = (int)((((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255)) / 3);
                    int wp = w + ((((256 - w) * bl) >> 8) * lum >> 8);
                    lastp = p; lastout = mulc(p, (u32)(wp * rm >> 8));
                }
                row[X] = lastout;
            }
        }
        if (hglow) {
            memcpy(rowbuf, row, stride * 4);
            for (X = 0; X < (int)stride; X++) {
                u32 c = rowbuf[X], l = rowbuf[X - r < 0 ? 0 : X - r], rr = rowbuf[X + r >= (int)stride ? (int)stride - 1 : X + r];
                if (l != c || rr != c) row[X] = glowc(c, l, rr, g);
            }
        }
    }
}

void build_scaled(void)
{
    int st = sx;
    if (!scaled) return;
    switch (cfg.filter) {
    case 1: filt_bilinear(); break;
    case 2: filt_bicubic(); break;
    case 3: if (st >= 2) { filt_scale2x(); inter_to_scaled(2); } else filt_nearest(); break;
    case 4: if (st >= 3) { filt_scale3x(); inter_to_scaled(3); } else filt_nearest(); break;
    case 5: if (st >= 2) { filt_eagle(); inter_to_scaled(2); } else filt_nearest(); break;
    case 6: if (st >= 2) { filt_smooth2x(); inter_to_scaled(2); } else filt_nearest(); break;
    default: filt_nearest(); break;
    }
    if (cfg.scanlines) crt_post();
}

typedef HRESULT (WINAPI *PFN_CDASC)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT,
                                    const DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **, ID3D11Device **, D3D_FEATURE_LEVEL *,
                                    ID3D11DeviceContext **);
typedef HRESULT (WINAPI *PFN_D3DCOMPILE_)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR,
                                          UINT, UINT, ID3DBlob **, ID3DBlob **);
static const GUID g_IID_Tex2D = { 0x6f15aaf2, 0xd208, 0x4e89, { 0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c } };
static const GUID g_IID_Factory = { 0x7b7166ec, 0x21c7, 0x44ae, { 0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a, 0xe3, 0x69 } };

static const char hlsl_vs[] =
    "struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };\n"
    "VSOut vs(uint id : SV_VertexID)\n"
    "{\n"
    "    VSOut o;\n"
    "    float2 t = float2((id << 1) & 2, id & 2);\n"
    "    o.uv = t;\n"
    "    o.pos = float4(t * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
    "    return o;\n"
    "}\n";

static const char hlsl_ps[] =
    "// Oric : filtres de mise a l'echelle + effet CRT (pixel shader, SM 4.0)\n"
    "Texture2D tex : register(t0);\n"
    "Texture2D info_tex : register(t1);\n"
    "SamplerState lin : register(s0);\n"
    "cbuffer C : register(b0)\n"
    "{\n"
    "    float4 c0;   // x: filtre, y: echelle entiere, z: CRT actif, w: facteur de scintillement de l'image\n"
    "    float4 c1;   // x: force des scanlines, y: luminescence, z: scintillement, w: compteur d'images\n"
    "    float4 c2;   // x: panneau infos navigateur actif, y: limite Y OSD\n"
    "};\n"
    "static const float2 TSZ = float2(240.0, 224.0);\n"
    "\n"
    "float3 T(int2 i)\n"
    "{\n"
    "    i = clamp(i, int2(0, 0), int2(239, 223));\n"
    "    return tex.Load(int3(i, 0)).rgb;\n"
    "}\n"
    "bool eq(float3 a, float3 b) { return all(a == b); }\n"
    "\n"
    "float3 sc2x(int2 ip, int2 sub)\n"
    "{\n"
    "    float3 B = T(ip + int2(0, -1)), D = T(ip + int2(-1, 0)), E = T(ip), F = T(ip + int2(1, 0)), H = T(ip + int2(0, 1));\n"
    "    if (eq(B, H) || eq(D, F)) return E;\n"
    "    if (sub.y == 0) { if (sub.x == 0) return eq(D, B) ? D : E; return eq(B, F) ? F : E; }\n"
    "    if (sub.x == 0) return eq(D, H) ? D : E;\n"
    "    return eq(H, F) ? F : E;\n"
    "}\n"
    "float3 sc3x(int2 ip, int2 sub)\n"
    "{\n"
    "    float3 A = T(ip + int2(-1, -1)), B = T(ip + int2(0, -1)), C = T(ip + int2(1, -1));\n"
    "    float3 D = T(ip + int2(-1, 0)),  E = T(ip),               F = T(ip + int2(1, 0));\n"
    "    float3 G = T(ip + int2(-1, 1)),  H = T(ip + int2(0, 1)),  I = T(ip + int2(1, 1));\n"
    "    if (eq(B, H) || eq(D, F)) return E;\n"
    "    bool DB = eq(D, B), BF = eq(B, F), DH = eq(D, H), HF = eq(H, F);\n"
    "    int i = sub.y * 3 + sub.x;\n"
    "    if (i == 0) return (DB && !BF && !DH) ? D : E;\n"
    "    if (i == 1) return ((DB && !BF && !DH && !eq(E, C)) || (BF && !DB && !HF && !eq(E, A))) ? B : E;\n"
    "    if (i == 2) return (BF && !DB && !HF) ? F : E;\n"
    "    if (i == 3) return ((DB && !BF && !DH && !eq(E, G)) || (DH && !DB && !HF && !eq(E, A))) ? D : E;\n"
    "    if (i == 5) return ((BF && !DB && !HF && !eq(E, I)) || (HF && !DH && !BF && !eq(E, C))) ? F : E;\n"
    "    if (i == 6) return (DH && !DB && !HF) ? D : E;\n"
    "    if (i == 7) return ((DH && !DB && !HF && !eq(E, I)) || (HF && !DH && !BF && !eq(E, G))) ? H : E;\n"
    "    if (i == 8) return (HF && !DH && !BF) ? F : E;\n"
    "    return E;\n"
    "}\n"
    "float3 eagle(int2 ip, int2 sub)\n"
    "{\n"
    "    float3 A = T(ip + int2(-1, -1)), B = T(ip + int2(0, -1)), C = T(ip + int2(1, -1));\n"
    "    float3 D = T(ip + int2(-1, 0)),  E = T(ip),               F = T(ip + int2(1, 0));\n"
    "    float3 G = T(ip + int2(-1, 1)),  H = T(ip + int2(0, 1)),  I = T(ip + int2(1, 1));\n"
    "    if (sub.y == 0) { if (sub.x == 0) return (eq(D, A) && eq(A, B)) ? A : E; return (eq(B, C) && eq(C, F)) ? C : E; }\n"
    "    if (sub.x == 0) return (eq(D, G) && eq(G, H)) ? G : E;\n"
    "    return (eq(F, I) && eq(I, H)) ? I : E;\n"
    "}\n"
    "float3 smo(int2 ip, int2 sub)\n"
    "{\n"
    "    float3 A = T(ip + int2(-1, -1)), B = T(ip + int2(0, -1)), C = T(ip + int2(1, -1));\n"
    "    float3 D = T(ip + int2(-1, 0)),  E = T(ip),               F = T(ip + int2(1, 0));\n"
    "    float3 G = T(ip + int2(-1, 1)),  H = T(ip + int2(0, 1)),  I = T(ip + int2(1, 1));\n"
    "    float3 s1 = (sub.x == 0) ? D : F;\n"
    "    float3 s2 = (sub.y == 0) ? B : H;\n"
    "    float3 d = (sub.y == 0) ? ((sub.x == 0) ? A : C) : ((sub.x == 0) ? G : I);\n"
    "    if (eq(B, H) || eq(D, F) || !eq(s1, s2) || eq(s1, E)) return E;\n"
    "    return lerp(E, s1, eq(d, s1) ? 0.75 : 0.5);\n"
    "}\n"
    "float3 IC(int2 iq, int ft)\n"
    "{\n"
    "    int f = (ft == 4) ? 3 : 2;\n"
    "    int2 ip = int2(floor(float2(iq) / (float)f));\n"
    "    int2 sub = iq - ip * f;\n"
    "    if (ft == 3) return sc2x(ip, sub);\n"
    "    if (ft == 4) return sc3x(ip, sub);\n"
    "    if (ft == 5) return eagle(ip, sub);\n"
    "    return smo(ip, sub);\n"
    "}\n"
    "float4 cr(float t)\n"
    "{\n"
    "    float t2 = t * t, t3 = t2 * t;\n"
    "    return float4(-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1.0, -1.5 * t3 + 2.0 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2);\n"
    "}\n"
    "\n"
    "float4 main(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target\n"
    "{\n"
    "    float2 p = uv * TSZ;\n"
    "    int ft = (int)(c0.x + 0.5);\n"
    "    float st = c0.y;\n"
    "    float3 col;\n"
    "    if (ft == 1) {\n"
    "        col = tex.SampleLevel(lin, uv, 0).rgb;\n"
    "    } else if (ft == 2) {\n"
    "        float2 q = p - 0.5;\n"
    "        float2 fq = floor(q);\n"
    "        float2 t = q - fq;\n"
    "        int2 i0 = int2(fq);\n"
    "        float4 wx = cr(t.x), wy = cr(t.y);\n"
    "        col = float3(0, 0, 0);\n"
    "        [unroll] for (int j = 0; j < 4; j++) {\n"
    "            float3 rowc = float3(0, 0, 0);\n"
    "            [unroll] for (int i = 0; i < 4; i++) rowc += T(i0 + int2(i - 1, j - 1)) * wx[i];\n"
    "            col += saturate(rowc) * wy[j];\n"
    "        }\n"
    "        col = saturate(col);\n"
    "    } else if (ft >= 3 && ft <= 6) {\n"
    "        float f = (ft == 4) ? 3.0 : 2.0;\n"
    "        if (st < f) {\n"
    "            col = T(int2(floor(p)));\n"
    "        } else if (fmod(st, f) < 0.5) {\n"
    "            col = IC(int2(floor(p * f)), ft);\n"
    "        } else {\n"
    "            float2 q = p * f - 0.5;\n"
    "            float2 fq = floor(q);\n"
    "            float2 t = q - fq;\n"
    "            int2 ib = int2(fq);\n"
    "            float3 c00 = IC(ib, ft), c10 = IC(ib + int2(1, 0), ft);\n"
    "            float3 c01 = IC(ib + int2(0, 1), ft), c11 = IC(ib + int2(1, 1), ft);\n"
    "            col = lerp(lerp(c00, c10, t.x), lerp(c01, c11, t.x), t.y);\n"
    "        }\n"
    "    } else {\n"
    "        col = T(int2(floor(p)));\n"
    "    }\n"
    "    bool is_info = (c2.x > 0.5 && p.y >= 152.0 && p.y < 224.0 && p.y < c2.y);\n"
    "    if (is_info) {\n"
    "        int2 ip = clamp(int2(floor(float2(p.x * 2.0, (p.y - 152.0) * 2.0))), int2(0, 0), int2(479, 143));\n"
    "        col = info_tex.Load(int3(ip, 0)).rgb;\n"
    "    }\n"
    "\n"
    "    if (c0.z > 0.5 && !is_info) {\n"
    "        float s = c1.x, glow = c1.y, a = c1.z, frame = c1.w;\n"
    "        int sy = (int)(st + 0.5);\n"
    "        float yy = floor(p.y), fy = p.y - yy, w;\n"
    "        if (sy == 1) w = (fmod(yy, 2.0) >= 1.0) ? 1.0 - s * 0.6 : 1.0;\n"
    "        else if (sy == 2) w = (fy < 0.5) ? 1.0 : 1.0 - s * 0.85;\n"
    "        else { float d = (fy - 0.5) / 0.32; w = 1.0 - s * (1.0 - exp(-d * d)); }\n"
    "        float lum = (col.r + col.g + col.b) / 3.0;\n"
    "        float wp = w + (1.0 - w) * (glow * 0.8) * lum;\n"
    "        float hum = 0.5 + 0.5 * sin(6.2831853 * yy / 224.0 + frame * 0.09);\n"
    "        float rm = c0.w * (1.0 - 0.03 * a * hum);\n"
    "        col = col * (wp * rm);\n"
    "        if (glow > 0.0) {\n"
    "            float r = max(1.0, floor(st * 0.5)) / st;\n"
    "            float3 Lc = T(int2(floor(p - float2(r, 0.0)))) * (w * rm);\n"
    "            float3 Rc = T(int2(floor(p + float2(r, 0.0)))) * (w * rm);\n"
    "            col += max((Lc + Rc) * 0.5 - col, float3(0, 0, 0)) * (0.6 * glow);\n"
    "        }\n"
    "    }\n"
    "    return float4(saturate(col), 1.0);\n"
    "}\n";

typedef struct { float c0[4], c1[4], c2[4]; } GpuCB;

static int osd_active_box;
static int osd_bx, osd_by, osd_bw, osd_bh;

static ID3D11Device *d3d_dev;
static ID3D11DeviceContext *d3d_ctx;
static IDXGISwapChain *d3d_sc;
static ID3D11RenderTargetView *d3d_rtv;
static ID3D11VertexShader *d3d_vs;
static ID3D11PixelShader *d3d_ps;
static ID3D11Texture2D *d3d_tex;
static ID3D11ShaderResourceView *d3d_srv;
static ID3D11Texture2D *d3d_info_tex;
static ID3D11ShaderResourceView *d3d_info_srv;
static ID3D11SamplerState *d3d_smp;
static ID3D11Buffer *d3d_cb;

void gpu_shutdown(void)
{
    if (d3d_ctx) { ID3D11DeviceContext_ClearState(d3d_ctx); ID3D11DeviceContext_Flush(d3d_ctx); }
    if (d3d_cb)  { ID3D11Buffer_Release(d3d_cb); d3d_cb = NULL; }
    if (d3d_smp) { ID3D11SamplerState_Release(d3d_smp); d3d_smp = NULL; }
    if (d3d_info_srv) { ID3D11ShaderResourceView_Release(d3d_info_srv); d3d_info_srv = NULL; }
    if (d3d_info_tex) { ID3D11Texture2D_Release(d3d_info_tex); d3d_info_tex = NULL; }
    if (d3d_srv) { ID3D11ShaderResourceView_Release(d3d_srv); d3d_srv = NULL; }
    if (d3d_tex) { ID3D11Texture2D_Release(d3d_tex); d3d_tex = NULL; }
    if (d3d_ps)  { ID3D11PixelShader_Release(d3d_ps); d3d_ps = NULL; }
    if (d3d_vs)  { ID3D11VertexShader_Release(d3d_vs); d3d_vs = NULL; }
    if (d3d_rtv) { ID3D11RenderTargetView_Release(d3d_rtv); d3d_rtv = NULL; }
    if (d3d_sc)  { IDXGISwapChain_Release(d3d_sc); d3d_sc = NULL; }
    if (d3d_ctx) { ID3D11DeviceContext_Release(d3d_ctx); d3d_ctx = NULL; }
    if (d3d_dev) { ID3D11Device_Release(d3d_dev); d3d_dev = NULL; }
}

static void gpu_make_rtv(void)
{
    ID3D11Texture2D *bb = NULL;
    if (SUCCEEDED(IDXGISwapChain_GetBuffer(d3d_sc, 0, &g_IID_Tex2D, (void **)&bb)) && bb) {
        ID3D11Device_CreateRenderTargetView(d3d_dev, (ID3D11Resource *)bb, NULL, &d3d_rtv);
        ID3D11Texture2D_Release(bb);
    }
}

void gpu_resize(void)
{
    RECT rc;
    if (!d3d_sc) return;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    ID3D11DeviceContext_OMSetRenderTargets(d3d_ctx, 0, NULL, NULL);
    if (d3d_rtv) { ID3D11RenderTargetView_Release(d3d_rtv); d3d_rtv = NULL; }
    IDXGISwapChain_ResizeBuffers(d3d_sc, 0, 0, 0, DXGI_FORMAT_UNKNOWN, 0);
    gpu_make_rtv();
}

static int gpu_compile(PFN_D3DCOMPILE_ compile, const char *src, const char *entry, const char *target, ID3DBlob **out)
{
    ID3DBlob *err = NULL;
    HRESULT hr = compile(src, strlen(src), "oric.hlsl", NULL, NULL, entry, target, 1 << 15, 0, out, &err);
    if (FAILED(hr)) {
        char msg[2048];
        snprintf(msg, sizeof msg, tr("Shader compilation failed (%s):\n%s"), target,
                 err ? (const char *)ID3D10Blob_GetBufferPointer(err) : "(pas de message)");
        ui_error(msg);
        if (err) ID3D10Blob_Release(err);
        return 0;
    }
    if (err) ID3D10Blob_Release(err);
    return 1;
}

int gpu_init(void)
{
    HMODULE m11, mc;
    PFN_CDASC create;
    PFN_D3DCOMPILE_ compile;
    DXGI_SWAP_CHAIN_DESC sd;
    D3D_FEATURE_LEVEL fl;
    D3D11_TEXTURE2D_DESC td;
    D3D11_SAMPLER_DESC smd;
    D3D11_BUFFER_DESC bd;
    ID3DBlob *vsb = NULL, *psb = NULL;
    IDXGIFactory *fac = NULL;
    HRESULT hr;

    m11 = LoadLibraryA("d3d11.dll");
    if (!m11) return 0;
    create = (PFN_CDASC)GetProcAddress(m11, "D3D11CreateDeviceAndSwapChain");
    mc = LoadLibraryA("d3dcompiler_47.dll");
    if (!mc) mc = LoadLibraryA("d3dcompiler_46.dll");
    if (!mc) mc = LoadLibraryA("d3dcompiler_43.dll");
    if (!create || !mc) return 0;
    compile = (PFN_D3DCOMPILE_)GetProcAddress(mc, "D3DCompile");
    if (!compile) return 0;

    memset(&sd, 0, sizeof sd);
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    hr = create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &d3d_sc, &d3d_dev, &fl, &d3d_ctx);
    if (FAILED(hr) || !d3d_sc || !d3d_dev || !d3d_ctx) { gpu_shutdown(); return 0; }

    if (SUCCEEDED(IDXGISwapChain_GetParent(d3d_sc, &g_IID_Factory, (void **)&fac)) && fac) {
        IDXGIFactory_MakeWindowAssociation(fac, hwnd, 3);
        IDXGIFactory_Release(fac);
    }
    gpu_make_rtv();

    if (!gpu_compile(compile, hlsl_vs, "vs", "vs_4_0", &vsb) || !gpu_compile(compile, hlsl_ps, "main", "ps_4_0", &psb)) {
        if (vsb) ID3D10Blob_Release(vsb);
        gpu_shutdown();
        return 0;
    }
    hr = ID3D11Device_CreateVertexShader(d3d_dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &d3d_vs);
    if (SUCCEEDED(hr))
        hr = ID3D11Device_CreatePixelShader(d3d_dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &d3d_ps);
    ID3D10Blob_Release(vsb); ID3D10Blob_Release(psb);
    if (FAILED(hr)) { gpu_shutdown(); return 0; }

    memset(&td, 0, sizeof td);
    td.Width = VW; td.Height = VH; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DYNAMIC;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = ID3D11Device_CreateTexture2D(d3d_dev, &td, NULL, &d3d_tex);
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(d3d_dev, (ID3D11Resource *)d3d_tex, NULL, &d3d_srv);
    if (FAILED(hr)) { gpu_shutdown(); return 0; }

    td.Width = INFO_FB_W; td.Height = INFO_FB_H;
    hr = ID3D11Device_CreateTexture2D(d3d_dev, &td, NULL, &d3d_info_tex);
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(d3d_dev, (ID3D11Resource *)d3d_info_tex, NULL, &d3d_info_srv);
    if (FAILED(hr)) { gpu_shutdown(); return 0; }

    memset(&smd, 0, sizeof smd);
    smd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    smd.AddressU = smd.AddressV = smd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    smd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    smd.MaxLOD = D3D11_FLOAT32_MAX;
    hr = ID3D11Device_CreateSamplerState(d3d_dev, &smd, &d3d_smp);
    if (FAILED(hr)) { gpu_shutdown(); return 0; }

    memset(&bd, 0, sizeof bd);
    bd.ByteWidth = sizeof(GpuCB);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    hr = ID3D11Device_CreateBuffer(d3d_dev, &bd, NULL, &d3d_cb);
    if (FAILED(hr)) { gpu_shutdown(); return 0; }
    return 1;
}

int gpu_present(void)
{
    D3D11_MAPPED_SUBRESOURCE ms;
    D3D11_VIEWPORT vp;
    GpuCB cb;
    float black[4] = { 0.f, 0.f, 0.f, 1.f };
    ID3D11ShaderResourceView *srvs[2] = { d3d_srv, d3d_info_srv };
    ID3D11SamplerState *smp = d3d_smp;
    ID3D11Buffer *cbuf = d3d_cb;
    HRESULT hr;
    int y;
    float a = cfg.crt_flicker / 100.0f;
    if (!d3d_sc) return 0;
    if (!d3d_rtv) return 1;

    hr = ID3D11DeviceContext_Map(d3d_ctx, (ID3D11Resource *)d3d_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
    if (FAILED(hr)) return 0;
    for (y = 0; y < VH; y++) memcpy((char *)ms.pData + (size_t)y * ms.RowPitch, fb[y], VW * 4);
    ID3D11DeviceContext_Unmap(d3d_ctx, (ID3D11Resource *)d3d_tex, 0);

    if (mode == MODE_BROWSER) {
        hr = ID3D11DeviceContext_Map(d3d_ctx, (ID3D11Resource *)d3d_info_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
        if (SUCCEEDED(hr)) {
            for (y = 0; y < INFO_FB_H; y++) memcpy((char *)ms.pData + (size_t)y * ms.RowPitch, info_fb[y], INFO_FB_W * 4);
            ID3D11DeviceContext_Unmap(d3d_ctx, (ID3D11Resource *)d3d_info_tex, 0);
        }
    }

    flick_seed = flick_seed * 1664525u + 1013904223u;
    cb.c0[0] = (float)cfg.filter;
    cb.c0[1] = (float)sx;
    cb.c0[2] = cfg.scanlines ? 1.0f : 0.0f;
    cb.c0[3] = 1.0f - a * 0.04f * (float)((flick_seed >> 16) & 255) / 255.0f;
    cb.c1[0] = cfg.scan_strength / 100.0f;
    cb.c1[1] = cfg.crt_glow / 100.0f;
    cb.c1[2] = a;
    cb.c1[3] = (float)(frame_counter % 100000);
    cb.c2[0] = (mode == MODE_BROWSER) ? 1.0f : 0.0f;
    cb.c2[1] = osd_active_box ? (float)osd_by : 999.0f;
    cb.c2[2] = 0.0f;
    cb.c2[3] = 0.0f;
    hr = ID3D11DeviceContext_Map(d3d_ctx, (ID3D11Resource *)d3d_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms);
    if (FAILED(hr)) return 0;
    memcpy(ms.pData, &cb, sizeof cb);
    ID3D11DeviceContext_Unmap(d3d_ctx, (ID3D11Resource *)d3d_cb, 0);

    ID3D11DeviceContext_ClearRenderTargetView(d3d_ctx, d3d_rtv, black);
    vp.TopLeftX = (float)dest_x; vp.TopLeftY = (float)dest_y;
    vp.Width = (float)disp_w; vp.Height = (float)disp_h;
    vp.MinDepth = 0.0f; vp.MaxDepth = 1.0f;
    ID3D11DeviceContext_RSSetViewports(d3d_ctx, 1, &vp);
    ID3D11DeviceContext_OMSetRenderTargets(d3d_ctx, 1, &d3d_rtv, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(d3d_ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(d3d_ctx, d3d_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(d3d_ctx, d3d_ps, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(d3d_ctx, 0, 2, srvs);
    ID3D11DeviceContext_PSSetSamplers(d3d_ctx, 0, 1, &smp);
    ID3D11DeviceContext_PSSetConstantBuffers(d3d_ctx, 0, 1, &cbuf);
    ID3D11DeviceContext_Draw(d3d_ctx, 3, 0);
    hr = IDXGISwapChain_Present(d3d_sc, 0, 0);
    return !(hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET);
}

void renderer_apply(void)
{
    int want = (cfg.renderer != 2) && mode != MODE_NOROM;
    if (want && !use_gpu) { if (gpu_init()) use_gpu = 1; }
    else if (!want && use_gpu) { gpu_shutdown(); use_gpu = 0; }
    layout_update();
    update_title();
}

void present_dc(HDC dc)
{
    if (mode == MODE_NOROM || !scaled) return;
    StretchDIBits(dc, dest_x, dest_y, disp_w, disp_h, 0, 0, VW * sx, VH * sy, scaled, &bmi, DIB_RGB_COLORS, SRCCOPY);
}

static const u8 font5x7[95][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x00, 0x00, 0x5F, 0x00, 0x00}, /* '!' */
    {0x00, 0x07, 0x00, 0x07, 0x00}, /* '"' */
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* '#' */
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* '$' */
    {0x23, 0x13, 0x08, 0x64, 0x62}, /* '%' */
    {0x36, 0x49, 0x55, 0x22, 0x50}, /* '&' */
    {0x00, 0x05, 0x03, 0x00, 0x00}, /* '\'' */
    {0x00, 0x1C, 0x22, 0x41, 0x00}, /* '(' */
    {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ')' */
    {0x08, 0x2A, 0x1C, 0x2A, 0x08}, /* '*' */
    {0x08, 0x08, 0x3E, 0x08, 0x08}, /* '+' */
    {0x00, 0x50, 0x30, 0x00, 0x00}, /* ',' */
    {0x08, 0x08, 0x08, 0x08, 0x08}, /* '-' */
    {0x00, 0x60, 0x60, 0x00, 0x00}, /* '.' */
    {0x20, 0x10, 0x08, 0x04, 0x02}, /* '/' */
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* '0' */
    {0x00, 0x42, 0x7F, 0x40, 0x00}, /* '1' */
    {0x42, 0x61, 0x51, 0x49, 0x46}, /* '2' */
    {0x21, 0x41, 0x45, 0x4B, 0x31}, /* '3' */
    {0x18, 0x14, 0x12, 0x7F, 0x10}, /* '4' */
    {0x27, 0x45, 0x45, 0x45, 0x39}, /* '5' */
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* '6' */
    {0x01, 0x71, 0x09, 0x05, 0x03}, /* '7' */
    {0x36, 0x49, 0x49, 0x49, 0x36}, /* '8' */
    {0x06, 0x49, 0x49, 0x29, 0x1E}, /* '9' */
    {0x00, 0x36, 0x36, 0x00, 0x00}, /* ':' */
    {0x00, 0x56, 0x36, 0x00, 0x00}, /* ';' */
    {0x00, 0x08, 0x14, 0x22, 0x41}, /* '<' */
    {0x14, 0x14, 0x14, 0x14, 0x14}, /* '=' */
    {0x41, 0x22, 0x14, 0x08, 0x00}, /* '>' */
    {0x02, 0x01, 0x51, 0x09, 0x06}, /* '?' */
    {0x32, 0x49, 0x79, 0x41, 0x3E}, /* '@' */
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 'A' */
    {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 'B' */
    {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 'C' */
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 'D' */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 'E' */
    {0x7F, 0x09, 0x09, 0x01, 0x01}, /* 'F' */
    {0x3E, 0x41, 0x41, 0x51, 0x32}, /* 'G' */
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 'H' */
    {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 'I' */
    {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 'J' */
    {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 'K' */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 'L' */
    {0x7F, 0x02, 0x04, 0x02, 0x7F}, /* 'M' */
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 'N' */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 'O' */
    {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 'P' */
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 'Q' */
    {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 'R' */
    {0x46, 0x49, 0x49, 0x49, 0x31}, /* 'S' */
    {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 'T' */
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 'U' */
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 'V' */
    {0x7F, 0x20, 0x18, 0x20, 0x7F}, /* 'W' */
    {0x63, 0x14, 0x08, 0x14, 0x63}, /* 'X' */
    {0x03, 0x04, 0x78, 0x04, 0x03}, /* 'Y' */
    {0x61, 0x51, 0x49, 0x45, 0x43}, /* 'Z' */
    {0x00, 0x7F, 0x41, 0x41, 0x00}, /* '[' */
    {0x02, 0x04, 0x08, 0x10, 0x20}, /* '\\' */
    {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ']' */
    {0x04, 0x02, 0x01, 0x02, 0x04}, /* '^' */
    {0x40, 0x40, 0x40, 0x40, 0x40}, /* '_' */
    {0x00, 0x01, 0x02, 0x04, 0x00}, /* '`' */
    {0x20, 0x54, 0x54, 0x54, 0x78}, /* 'a' */
    {0x7F, 0x48, 0x44, 0x44, 0x38}, /* 'b' */
    {0x38, 0x44, 0x44, 0x44, 0x20}, /* 'c' */
    {0x38, 0x44, 0x44, 0x48, 0x7F}, /* 'd' */
    {0x38, 0x54, 0x54, 0x54, 0x18}, /* 'e' */
    {0x08, 0x7E, 0x09, 0x01, 0x02}, /* 'f' */
    {0x08, 0x14, 0x54, 0x54, 0x3C}, /* 'g' */
    {0x7F, 0x08, 0x04, 0x04, 0x78}, /* 'h' */
    {0x00, 0x44, 0x7D, 0x40, 0x00}, /* 'i' */
    {0x20, 0x40, 0x44, 0x3D, 0x00}, /* 'j' */
    {0x00, 0x7F, 0x10, 0x28, 0x44}, /* 'k' */
    {0x00, 0x41, 0x7F, 0x40, 0x00}, /* 'l' */
    {0x7C, 0x04, 0x18, 0x04, 0x78}, /* 'm' */
    {0x7C, 0x08, 0x04, 0x04, 0x78}, /* 'n' */
    {0x38, 0x44, 0x44, 0x44, 0x38}, /* 'o' */
    {0x7C, 0x14, 0x14, 0x14, 0x08}, /* 'p' */
    {0x08, 0x14, 0x14, 0x18, 0x7C}, /* 'q' */
    {0x7C, 0x08, 0x04, 0x04, 0x08}, /* 'r' */
    {0x48, 0x54, 0x54, 0x54, 0x20}, /* 's' */
    {0x04, 0x3F, 0x44, 0x40, 0x20}, /* 't' */
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, /* 'u' */
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, /* 'v' */
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, /* 'w' */
    {0x44, 0x28, 0x10, 0x28, 0x44}, /* 'x' */
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, /* 'y' */
    {0x44, 0x64, 0x54, 0x4C, 0x44}, /* 'z' */
    {0x00, 0x08, 0x36, 0x41, 0x00}, /* '{' */
    {0x00, 0x00, 0x7F, 0x00, 0x00}, /* '|' */
    {0x00, 0x41, 0x36, 0x08, 0x00}, /* '}' */
    {0x08, 0x08, 0x2A, 0x1C, 0x08}  /* '~' */
};

static char osd_text[96];
static DWORD osd_expire;
static u32 osd_bg[20][VW];

void osd_show(const char *msg, int duration_ms)
{
    if (!msg || !msg[0]) {
        osd_text[0] = 0;
        osd_expire = 0;
        return;
    }
    snprintf(osd_text, sizeof osd_text, "%s", msg);
    osd_expire = GetTickCount() + (DWORD)(duration_ms > 0 ? duration_ms : 2500);
}

void osd_draw_prepare(void)
{
    int len, tw, pad_x = 4, pad_y = 3, bw, bh, bx, by, y, x, i, cur_x, cur_y;
    osd_active_box = 0;
    if (!osd_text[0] || GetTickCount() > osd_expire) return;

    len = (int)strlen(osd_text);
    if (len <= 0) return;
    tw = len * 6 - 1;
    if (tw > VW - 12) tw = VW - 12;

    bw = tw + pad_x * 2;
    bh = 7 + pad_y * 2;
    if (bh > 20) bh = 20;
    if (bw > VW) bw = VW;

    bx = (VW - bw) / 2;
    by = VH - bh - 8;
    if (bx < 0) bx = 0;
    if (by < 0) by = 0;

    osd_bx = bx; osd_by = by; osd_bw = bw; osd_bh = bh;
    osd_active_box = 1;

    for (y = 0; y < bh; y++) {
        memcpy(osd_bg[y], &fb[by + y][bx], (size_t)bw * 4);
    }

    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            int is_border = (x == 0 || x == bw - 1 || y == 0 || y == bh - 1);
            u32 bg_pixel = osd_bg[y][x];
            if (is_border) {
                fb[by + y][bx + x] = mixc(bg_pixel, 0x60A0C0, 180);
            } else {
                fb[by + y][bx + x] = mulc(bg_pixel, 64);
            }
        }
    }

    cur_x = bx + pad_x;
    cur_y = by + pad_y;
    for (i = 0; i < len && cur_x + 5 <= bx + bw - pad_x; i++) {
        char c = osd_text[i];
        int idx, col, row;
        if ((unsigned char)c < 32 || (unsigned char)c > 126) c = '?';
        idx = (unsigned char)c - 32;
        for (col = 0; col < 5; col++) {
            u8 bits = font5x7[idx][col];
            for (row = 0; row < 7; row++) {
                if (bits & (1 << row)) {
                    if (cur_y + row + 1 < VH && cur_x + col + 1 < VW) {
                        fb[cur_y + row + 1][cur_x + col + 1] = 0x000000;
                    }
                    fb[cur_y + row][cur_x + col] = 0xF0F8FF;
                }
            }
        }
        cur_x += 6;
    }
}

void osd_restore(void)
{
    int y;
    if (!osd_active_box) return;
    for (y = 0; y < osd_bh; y++) {
        memcpy(&fb[osd_by + y][osd_bx], osd_bg[y], (size_t)osd_bw * 4);
    }
    osd_active_box = 0;
}

static void draw_info_to_scaled(void)
{
    int sw = VW * sx;
    int y0 = 152 * sy, y1 = 224 * sy;
    int h = 72 * sy;
    int y, x;
    if (!scaled || h <= 0 || sw <= 0) return;
    for (y = y0; y < y1; y++) {
        int iy = ((y - y0) * INFO_FB_H) / h;
        int in_osd_y = osd_active_box && (y >= osd_by * sy && y < (osd_by + osd_bh) * sy);
        u32 *dst = scaled + (size_t)y * sw;
        for (x = 0; x < sw; x++) {
            if (in_osd_y && x >= osd_bx * sx && x < (osd_bx + osd_bw) * sx) continue;
            dst[x] = info_fb[iy][(x * INFO_FB_W) / sw];
        }
    }
}

void present(void)
{
    HDC dc;
    osd_draw_prepare();
    if (use_gpu) {
        if (gpu_present()) {
            osd_restore();
            return;
        }
        gpu_shutdown(); use_gpu = 0;
        layout_update(); update_title();
    }
    build_scaled();
    if (mode == MODE_BROWSER) draw_info_to_scaled();
    osd_restore();
    dc = GetDC(hwnd);
    present_dc(dc);
    ReleaseDC(hwnd, dc);
}

void update_title(void)
{
    char t[MAX_PATH + 160];
    const char *what = "BASIC";
    if (mode == MODE_BROWSER) what = tr("file browser");
    else if (disk_on) what = base_name(drv[0].path);
    else if (tape && tape_len && tq_len) {
        static char wb[MAX_PATH + 32];
        snprintf(wb, sizeof wb, "%s", base_name(tape_name));
        if (tape_parts > 1) snprintf(wb + strlen(wb), sizeof wb - strlen(wb), tr(" (%d parts)"), tape_parts);
        what = wb;
    }
    char tg[200];
    tg[0] = 0;
    if (turbo) snprintf(tg, sizeof tg, "%s", tr(" (TURBO)"));
    if (cfg.cpu_turbo) snprintf(tg + strlen(tg), sizeof tg - strlen(tg), tr(" (CPU x%d)"), cfg.cpu_mult);
    if (paused) snprintf(tg + strlen(tg), sizeof tg - strlen(tg), "%s", tr(" (PAUSED)"));
    if (note[0]) snprintf(tg + strlen(tg), sizeof tg - strlen(tg), " - %s", note);
    if (show_stats)
        snprintf(t, sizeof t, "Oric Atmos - %s%s  %s", what, tg, stats_str);
    else
        snprintf(t, sizeof t, tr("Oric Atmos - %s%s  [%s | F11 NMI | F12 reset | Alt+Enter fullscreen | filter: %s | renderer: %s]"),
                 what, tg, tr("File browser\tF1"), filter_name(cfg.filter), use_gpu ? "D3D11" : "GDI");
    if (hwnd) SetWindowTextA(hwnd, t);
}

void toggle_fullscreen(void)
{
    if (!fullscreen) {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        wp_saved.length = sizeof wp_saved;
        GetWindowPlacement(hwnd, &wp_saved);
        style_saved = GetWindowLongPtrA(hwnd, GWL_STYLE);
        GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongPtrA(hwnd, GWL_STYLE, style_saved & ~(LONG_PTR)WS_OVERLAPPEDWINDOW);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen = 1;
    } else {
        SetWindowLongPtrA(hwnd, GWL_STYLE, style_saved);
        SetWindowPlacement(hwnd, &wp_saved);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen = 0;
    }
    cfg.fullscreen = fullscreen;
    settings_save();
    layout_update();
}

void set_window_step(int st)
{
    int fw, fh, w, h;
    char t[64];
    if (fullscreen) toggle_fullscreen();
    frame_extra(&fw, &fh);
    step_dims(st, &w, &h);
    SetWindowPos(hwnd, NULL, 0, 0, w + fw, h + fh, SWP_NOMOVE | SWP_NOZORDER);
    snprintf(t, sizeof t, tr("Zoom x%d (%dx%d)"), st, w, h);
    show_note(t);
}

void set_aspect_ratio(int enable_43)
{
    cfg.aspect_43 = enable_43 ? 1 : 0;
    settings_save();
    if (!fullscreen) {
        set_window_step(sx > 0 ? sx : 1);
    } else {
        layout_update();
    }
    show_note(tr(cfg.aspect_43 ? "Aspect ratio 4:3 (CRT)" : "Aspect ratio 1:1 (Pixel-Perfect)"));
}

void show_note(const char *msg)
{
    snprintf(note, sizeof note, "%s", msg);
    note_until = GetTickCount() + 2500;
    osd_show(msg, 2500);
    update_title();
}

void ui_error(const char *msg)
{
    MessageBoxA(hwnd, msg, tr("Oric"), MB_OK | MB_ICONERROR);
}

#else

void update_title(void) {}
void show_note(const char *msg) { (void)msg; }
void osd_show(const char *msg, int duration_ms) { (void)msg; (void)duration_ms; }
void step_dims(int st, int *ox, int *oy)
{
    *oy = VH * st;
    *ox = cfg.aspect_43 ? (int)((VH * st * 4 + 1) / 3) : (VW * st);
}
int step_fit(int W, int H)
{
    int st, best = 1, w, h;
    for (st = 1; st <= MAX_STEP; st++) {
        step_dims(st, &w, &h);
        if (w <= W && h <= H) best = st;
    }
    return best;
}
void set_aspect_ratio(int enable_43) { cfg.aspect_43 = enable_43; }
void ui_error(const char *msg) { fprintf(stderr, tr("ERRO: %s\n"), msg); }

#endif
