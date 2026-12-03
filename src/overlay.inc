/* overlay.inc - the mod list shown at the top left when the game starts (text only, then gone)
 *
 *   SLAM 1.0.1
 *   BodyHook 1.19.9      SLAM
 *   CrowdTune            plain .asi
 *   OldMod.asi           FAILED to load
 *   1 conflict - see SLAM\SLAM.log
 *
 * How: at game-ready SLAM hooks d3d9.dll's Direct3DCreate9 -> IDirect3D9::CreateDevice ->
 * IDirect3DDevice9::Present (on the functions themselves, with MinHook, owner "SLAM", so mods
 * that hook the device's vtable keep working). The text is drawn once with GDI into a texture
 * and put on screen in Present for [Overlay] Seconds (SLAM.ini, default 3). Then SLAM removes all
 * three hooks: after that SLAM has nothing in Direct3D at all.
 * Nothing is drawn if [Overlay] Show=0 (1.2.0: unless SLAM found a problem and [Overlay] ShowProblems=1).
 *
 * 1.2.0 - graphics service for mods (api->gfx_on): the same hooks then STAY while a mod uses them, and SLAM calls the
 * mods' callbacks: device made, every frame (inside Present, on the back buffer, after ReShade/ENB/SweetFX effects, all
 * render states saved before and put back after), and around Reset. The hooks sit on Windows' own d3d9 code (MinHook),
 * not on the device's vtable, so mods that rewrite the vtable (raw .asi mods) still chain. No mod uses it = SLAM leaves
 * Direct3D exactly as 1.1.4 did (out after the list).
 */
#define COBJMACROS
#include <d3d9.h>
#include "d3d9pick.h"

/* the vtable slots used below, checked against the d3d9.h layout at compile time */
#include <stddef.h>
typedef char ov_check_present[(sizeof(void *) * 17 == offsetof(IDirect3DDevice9Vtbl, Present)) ? 1 : -1];
typedef char ov_check_createdev[(sizeof(void *) * 16 == offsetof(IDirect3D9Vtbl, CreateDevice)) ? 1 : -1];

static int g_ovShow = 1, g_ovMs = 3000, g_ovProblems = 1;
static volatile LONG g_ovDone;                  /* list shown (or given up): hooks removed */
static void *g_ovD3DCreate, *g_ovCreateDev;   /* hooked functions */
typedef IDirect3D9 *(WINAPI *D3DCreate9_t)(UINT);
typedef HRESULT (WINAPI *CreateDevice_t)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
typedef HRESULT (WINAPI *Present_t)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static D3DCreate9_t o_D3DCreate9;
static CreateDevice_t o_CreateDevice;
/* 1.1.4: every distinct Present function (devices made with other flags / by a wrapper like SweetFX can use another
 * one - with SweetFX's injector the mod list never showed) plus the swap chain's Present; g_ovIn: drawn once per frame */
#define OV_MAXP 4
typedef HRESULT (WINAPI *SCPresent_t)(IDirect3DSwapChain9 *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
static void *g_ovPFn[OV_MAXP], *g_ovSCFn;
static Present_t o_P[OV_MAXP];
static SCPresent_t o_SCP;
static int g_ovNP;
static volatile LONG g_ovIn, g_ovBuilt;
static int g_ovTexShown;          /* the list was really drawn at least once */

static void overlay_config(const char *ini)
{
    g_ovShow = GetPrivateProfileIntA("Overlay", "Show", 1, ini);
    g_ovMs = GetPrivateProfileIntA("Overlay", "Seconds", 3, ini) * 1000;
    g_ovProblems = GetPrivateProfileIntA("Overlay", "ShowProblems", 1, ini);
    if (g_ovMs < 500) g_ovMs = 500;
    if (g_ovMs > 30000) g_ovMs = 30000;
}

/* ---- the text ------------------------------------------------------------------------------ */
#define OV_LINES 48
static char g_ovText[OV_LINES][96], g_ovTag[OV_LINES][48];
static COLORREF g_ovColor[OV_LINES], g_ovTagColor[OV_LINES];
static int g_ovN;

#define OV_WHITE RGB(255, 255, 255)
#define OV_GREEN RGB(140, 235, 140)
#define OV_GREY  RGB(175, 175, 175)
#define OV_RED   RGB(255, 120, 110)
#define OV_AMBER RGB(255, 200, 90)
static void ov_line(const char *text, COLORREF c, const char *tag, COLORREF tc)
{
    if (g_ovN >= OV_LINES) return;
    s_cpy(g_ovText[g_ovN], text, 96); s_cpy(g_ovTag[g_ovN], tag ? tag : "", 48);
    g_ovColor[g_ovN] = c; g_ovTagColor[g_ovN] = tc; g_ovN++;
}

static void ov_build_list(void)
{
    char t[96]; int i;
    g_ovN = 0;
    s_fmt(t, sizeof(t), "SLAM %s", SLAM_VERSION);
    ov_line(t, OV_WHITE, 0, 0);
    for (i = 0; i < g_modN && g_ovN < OV_LINES - 3; i++) {
        SlamMod *m = &g_mods[i];
        if (m->isSlam) {
            s_fmt(t, sizeof(t), "%s %s", m->name, m->version);
            if (m->started && !m->failed) ov_line(t, OV_WHITE, "SLAM", OV_GREEN);
            else ov_line(t, OV_WHITE, m->status[0] ? m->status : "not running", OV_RED);
        } else ov_line(m->name, OV_WHITE, "plain .asi", OV_GREY);
    }
    for (i = 0; i < g_failedN && g_ovN < OV_LINES - 2; i++) ov_line(s_base(g_failed[i]), OV_WHITE, "FAILED to load", OV_RED);
    if (!g_modN && !g_failedN) ov_line("no mods", OV_GREY, 0, 0);
    if (g_conflictN) {
        s_fmt(t, sizeof(t), "%d conflict%s - see SLAM\\SLAM.log", g_conflictN, g_conflictN == 1 ? "" : "s");
        ov_line(t, OV_AMBER, 0, 0);
    }
    /* 1.2.0: compatibility notices, one line each (the full text is in SLAM.log) */
    for (i = 0; i < g_cpN && g_ovN < OV_LINES - 1; i++) {
        s_fmt(t, sizeof(t), "%s %s", g_cp[i].level == CP_INFO ? "i" : "!", g_cp[i].text);
        ov_line(t, g_cp[i].level == CP_BAD ? OV_RED : g_cp[i].level == CP_WARN ? OV_AMBER : OV_GREY, 0, 0);
    }
    if (g_cpN && g_ovN < OV_LINES) ov_line("details: SLAM\\SLAM.log (NOTICE lines)", OV_GREY, 0, 0);
}
/* something the player should see? (failed mods, refused mods, conflicts, warnings) */
static int ov_problems(void)
{
    int i;
    if (g_failedN || g_conflictN || compat_count(CP_WARN)) return 1;
    for (i = 0; i < g_modN; i++) if (g_mods[i].isSlam && (!g_mods[i].started || g_mods[i].failed)) return 1;
    return 0;
}

/* ---- text -> texture (GDI, once) --------------------------------------------------------------- */
static IDirect3DTexture9 *g_ovTex;
static int g_ovW, g_ovH;
static DWORD g_ovT0;

static int ov_make_texture(IDirect3DDevice9 *dev, int screenH)
{
    int fontPx = screenH / 72, lineH, i, x, y, w = 0, tagX, pad = 3;
    HDC dc; HFONT font, oldFont; BITMAPINFO bi; void *bitsA = 0, *bitsB = 0; HBITMAP bmA, bmB, oldBm;
    D3DLOCKED_RECT lr; SIZE sz; int nameW = 0, tagW = 0;
    if (fontPx < 12) fontPx = 12;
    if (fontPx > 28) fontPx = 28;
    lineH = fontPx * 5 / 4;
    dc = CreateCompatibleDC(NULL);
    if (!dc) return 0;
    font = CreateFontA(-fontPx, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    oldFont = (HFONT)SelectObject(dc, font);
    for (i = 0; i < g_ovN; i++) {
        if (GetTextExtentPoint32A(dc, g_ovText[i], s_len(g_ovText[i]), &sz) && sz.cx > nameW && g_ovTag[i][0]) nameW = sz.cx;
        if (!g_ovTag[i][0] && GetTextExtentPoint32A(dc, g_ovText[i], s_len(g_ovText[i]), &sz) && sz.cx > w) w = sz.cx;
        if (g_ovTag[i][0] && GetTextExtentPoint32A(dc, g_ovTag[i], s_len(g_ovTag[i]), &sz) && sz.cx > tagW) tagW = sz.cx;
    }
    tagX = pad + nameW + fontPx;                        /* tags line up in a second column */
    if (tagX + tagW + pad > w + 2 * pad) w = tagX + tagW;
    g_ovW = w + 2 * pad; g_ovH = g_ovN * lineH + 2 * pad;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = g_ovW; bi.bmiHeader.biHeight = -g_ovH;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    bmA = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bitsA, NULL, 0);       /* the letters */
    bmB = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bitsB, NULL, 0);       /* the black outline */
    if (!bmA || !bmB || !bitsA || !bitsB) goto fail;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    for (x = 0; x < 2; x++) {
        int ox, oy;
        oldBm = (HBITMAP)SelectObject(dc, x ? bmB : bmA);
        memset(x ? bitsB : bitsA, 0, (size_t)g_ovW * g_ovH * 4);
        for (oy = -2; oy <= 2; oy++) for (ox = -2; ox <= 2; ox++) {
            if (x == 0 && (ox || oy)) continue;                             /* letters: once, no offset */
            if (x == 1 && ox * ox + oy * oy > 5) continue;                  /* outline: a round 2 px ring */
            for (i = 0, y = pad; i < g_ovN; i++, y += lineH) {
                TextOutA(dc, pad + ox, y + oy, g_ovText[i], s_len(g_ovText[i]));
                if (g_ovTag[i][0]) TextOutA(dc, tagX + ox, y + oy, g_ovTag[i], s_len(g_ovTag[i]));
            }
        }
        GdiFlush();
        SelectObject(dc, oldBm);
    }
    if (FAILED(IDirect3DDevice9_CreateTexture(dev, g_ovW, g_ovH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_ovTex, NULL))) goto fail;
    if (FAILED(IDirect3DTexture9_LockRect(g_ovTex, 0, &lr, NULL, 0))) { IDirect3DTexture9_Release(g_ovTex); g_ovTex = 0; goto fail; }
    for (y = 0; y < g_ovH; y++) {
        const u32 *a = (const u32 *)bitsA + y * g_ovW, *b = (const u32 *)bitsB + y * g_ovW;
        u32 *d = (u32 *)((u8 *)lr.pBits + y * lr.Pitch);
        int line = (y - pad) / lineH;
        if (line < 0) line = 0;
        if (line >= g_ovN) line = g_ovN - 1;
        for (x = 0; x < g_ovW; x++) {
            u32 ca = a[x] & 0xFF, cb = b[x] & 0xFF, al = ca > cb ? ca : cb, r = 0, g = 0, bl = 0;
            COLORREF c = g_ovTag[line][0] && x >= tagX - 3 ? g_ovTagColor[line] : g_ovColor[line];
            if (al) { r = GetRValue(c) * ca / al; g = GetGValue(c) * ca / al; bl = GetBValue(c) * ca / al; }
            d[x] = (al << 24) | (r << 16) | (g << 8) | bl;
        }
    }
    IDirect3DTexture9_UnlockRect(g_ovTex, 0);
fail:
    SelectObject(dc, oldFont);
    if (bmA) DeleteObject(bmA);
    if (bmB) DeleteObject(bmB);
    DeleteObject(font); DeleteDC(dc);
    return g_ovTex != 0;
}

/* ---- drawing, inside Present ------------------------------------------------------------------ */
typedef struct { float x, y, z, rhw, u, v; } OvVert;

static void ov_draw(IDirect3DDevice9 *dev)
{
    IDirect3DStateBlock9 *sb = 0; IDirect3DSurface9 *bb = 0, *rt = 0; OvVert q[4]; float x0 = 12, y0 = 10, x1, y1;
    if (FAILED(IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
    if (!g_ovTex) {
        D3DSURFACE_DESC sd;
        if (FAILED(IDirect3DSurface9_GetDesc(bb, &sd)) || !ov_make_texture(dev, (int)sd.Height)) {
            IDirect3DSurface9_Release(bb);
            slog("overlay: could not draw the mod list - skipped");
            InterlockedExchange(&g_ovDone, 1);
            return;
        }
        g_ovT0 = GetTickCount(); g_ovTexShown = 1;
    }
    if (FAILED(IDirect3DDevice9_CreateStateBlock(dev, D3DSBT_ALL, &sb))) { IDirect3DSurface9_Release(bb); return; }
    IDirect3DDevice9_GetRenderTarget(dev, 0, &rt);
    IDirect3DDevice9_SetRenderTarget(dev, 0, bb);
    if (SUCCEEDED(IDirect3DDevice9_BeginScene(dev))) {
        x1 = x0 + (float)g_ovW; y1 = y0 + (float)g_ovH;
        q[0].x = x0 - 0.5f; q[0].y = y0 - 0.5f; q[0].u = 0; q[0].v = 0;
        q[1].x = x1 - 0.5f; q[1].y = y0 - 0.5f; q[1].u = 1; q[1].v = 0;
        q[2].x = x0 - 0.5f; q[2].y = y1 - 0.5f; q[2].u = 0; q[2].v = 1;
        q[3].x = x1 - 0.5f; q[3].y = y1 - 0.5f; q[3].u = 1; q[3].v = 1;
        { int i; for (i = 0; i < 4; i++) { q[i].z = 0; q[i].rhw = 1; } }
        IDirect3DDevice9_SetVertexShader(dev, NULL);
        IDirect3DDevice9_SetPixelShader(dev, NULL);
        IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1);
        IDirect3DDevice9_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)g_ovTex);
        IDirect3DDevice9_SetTexture(dev, 1, NULL);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_ZWRITEENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_STENCILENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_SCISSORTESTENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_FOGENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_SRGBWRITEENABLE, FALSE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_COLORWRITEENABLE, 0xF);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_BLENDOP, D3DBLENDOP_ADD);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        IDirect3DDevice9_SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_TEXCOORDINDEX, 0);
        IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        IDirect3DDevice9_SetTextureStageState(dev, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        IDirect3DDevice9_SetTextureStageState(dev, 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        IDirect3DDevice9_SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, FALSE);
        IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof(OvVert));
        IDirect3DDevice9_EndScene(dev);
    }
    if (rt) { IDirect3DDevice9_SetRenderTarget(dev, 0, rt); IDirect3DSurface9_Release(rt); }
    IDirect3DStateBlock9_Apply(sb);                     /* every state back as the game had it */
    IDirect3DStateBlock9_Release(sb);
    IDirect3DSurface9_Release(bb);
}

static HRESULT WINAPI ov_CreateDevice(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
static IDirect3D9 *WINAPI ov_D3DCreate9(UINT);

static HRESULT WINAPI ov_P0(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT WINAPI ov_P1(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT WINAPI ov_P2(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT WINAPI ov_P3(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT WINAPI ov_SCP(IDirect3DSwapChain9 *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
static void *const g_ovPThunk[OV_MAXP] = { (void *)ov_P0, (void *)ov_P1, (void *)ov_P2, (void *)ov_P3 };

/* ---- 1.2.0 graphics service (api->gfx_on) ------------------------------------------------------- */
#define GFX_MAX 32
typedef struct { SlamMod *m; SlamGfxCb cb; void *user; volatile LONG live; LONG gen; } GfxReg;
static GfxReg g_gfx[GFX_MAX];
static volatile LONG g_gfxN, g_gfxLive;          /* slots used / live callbacks */
static IDirect3DDevice9 *volatile g_gfxDev;      /* the game's device (Windows' own, under any wrapper); not AddRef'd */
static volatile LONG g_devGen;                   /* +1 per device made: callbacks get SLAM_GFX_DEVICE once per device */
static IDirect3DStateBlock9 *g_gfxSB; static IDirect3DDevice9 *g_gfxSBDev;
typedef HRESULT (WINAPI *Reset_t)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static Reset_t o_Reset;
static void *g_gfxResetFn; static int g_gfxResetHooked;
static volatile LONG g_d3dOff;                   /* SLAM's Direct3D hooks are out */
static int g_d3dInstalled;
static HRESULT WINAPI gfx_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pp);

/* api->d3d_on: "the game made Direct3D / its device" - called right inside the game's own calls, so a mod can hook
   Direct3D functions without starting Direct3D itself at start-up (that loads the graphics driver: 1-3 s each) */
#define D3D_MAX 16
static struct { SlamMod *m; SlamGfxCb cb; void *user; } g_d3dReg[D3D_MAX];
static volatile LONG g_d3dN;
static IDirect3D9 *volatile g_d3dObj;            /* the game's IDirect3D9 (not AddRef'd) */
static void d3d_fire(void *obj, int ev)
{
    int i, n = (int)g_d3dN;
    for (i = 0; i < n; i++) if (g_d3dReg[i].cb) g_d3dReg[i].cb(obj, ev, g_d3dReg[i].user);
}

static void gfx_drop_sb(void) { if (g_gfxSB) { IDirect3DStateBlock9_Release(g_gfxSB); g_gfxSB = 0; g_gfxSBDev = 0; } }

/* once per frame, before the real Present, on the thread that presents */
static void gfx_frame(IDirect3DDevice9 *dev)
{
    IDirect3DSurface9 *bb = 0, *rt = 0; int i, n = (int)g_gfxN, any = 0;
    if (g_gfxDev && dev != g_gfxDev) return;                 /* some other device (a tool's own): not the game's */
    for (i = 0; i < n; i++) {                                /* a new device first: SLAM_GFX_DEVICE, outside any scene */
        GfxReg *r = &g_gfx[i];
        if (!r->live) continue;
        any = 1;
        if (r->gen != g_devGen) { r->gen = g_devGen; r->cb(dev, SLAM_GFX_DEVICE, r->user); }
    }
    if (!any || FAILED(IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
    if (g_gfxSB && (g_gfxSBDev != dev || FAILED(IDirect3DStateBlock9_Capture(g_gfxSB)))) gfx_drop_sb();   /* reuse when it can */
    if (!g_gfxSB) {
        if (FAILED(IDirect3DDevice9_CreateStateBlock(dev, D3DSBT_ALL, &g_gfxSB))) { g_gfxSB = 0; IDirect3DSurface9_Release(bb); return; }
        g_gfxSBDev = dev;
    }
    IDirect3DDevice9_GetRenderTarget(dev, 0, &rt);
    IDirect3DDevice9_SetRenderTarget(dev, 0, bb);
    if (SUCCEEDED(IDirect3DDevice9_BeginScene(dev))) {
        for (i = 0; i < n; i++) if (g_gfx[i].live) g_gfx[i].cb(dev, SLAM_GFX_DRAW, g_gfx[i].user);
        IDirect3DDevice9_EndScene(dev);
    }
    if (rt) { IDirect3DDevice9_SetRenderTarget(dev, 0, rt); IDirect3DSurface9_Release(rt); }
    IDirect3DStateBlock9_Apply(g_gfxSB);                     /* every state back as the game had it */
    IDirect3DSurface9_Release(bb);
}

static HRESULT WINAPI gfx_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pp)
{
    HRESULT hr; int i, n = (int)g_gfxN, mine = !g_gfxDev || dev == g_gfxDev;
    if (mine) {
        gfx_drop_sb();                                       /* Reset fails while anything of ours is still alive */
        for (i = 0; i < n; i++) if (g_gfx[i].live && g_gfx[i].gen == g_devGen) g_gfx[i].cb(dev, SLAM_GFX_RESET_BEFORE, g_gfx[i].user);
    }
    hr = o_Reset(dev, pp);
    if (mine && SUCCEEDED(hr))
        for (i = 0; i < n; i++) if (g_gfx[i].live && g_gfx[i].gen == g_devGen) g_gfx[i].cb(dev, SLAM_GFX_RESET_AFTER, g_gfx[i].user);
    if (mine && FAILED(hr)) slog("gfx: Reset failed (%08X) - a mod may still hold video memory (D3DPOOL_DEFAULT) - release it in SLAM_GFX_RESET_BEFORE", (u32)hr);
    return hr;
}

/* g_hookLock held */
static void gfx_hook_reset(void)
{
    if (g_gfxResetHooked || !g_gfxResetFn || !g_gfxLive) return;
    if (hook_add(&g_core, g_gfxResetFn, (void *)gfx_Reset, (void **)&o_Reset) == SLAM_OK) g_gfxResetHooked = 1;
    else slog("gfx: Reset could not be hooked - mods are not told about Reset");
}

/* all of SLAM's Direct3D hooks out (list shown and no mod uses the graphics service); g_hookLock held */
static void d3d_hooks_remove(void)
{
    int i;
    for (i = 0; i < g_ovNP; i++) hook_remove(&g_core, g_ovPFn[i], g_ovPThunk[i]);
    if (g_ovSCFn) hook_remove(&g_core, g_ovSCFn, (void *)ov_SCP);
    if (!g_d3dN) {                                   /* d3d_on users: the game may make Direct3D / a device again */
        if (g_ovCreateDev) hook_remove(&g_core, g_ovCreateDev, (void *)ov_CreateDevice);
        if (g_ovD3DCreate) hook_remove(&g_core, g_ovD3DCreate, (void *)ov_D3DCreate9);
    }
    if (g_gfxResetHooked) { hook_remove(&g_core, g_gfxResetFn, (void *)gfx_Reset); g_gfxResetHooked = 0; }
    gfx_drop_sb();
    InterlockedExchange(&g_d3dOff, 1);
}
/* a mod asked for the graphics service after the hooks were taken out: put them back; g_hookLock held */
static void d3d_hooks_restore(void)
{
    int i, ok = 0;
    if (!g_d3dN) {
        if (g_ovD3DCreate && hook_add(&g_core, g_ovD3DCreate, (void *)ov_D3DCreate9, (void **)&o_D3DCreate9) == SLAM_OK) ok++;
        if (g_ovCreateDev && hook_add(&g_core, g_ovCreateDev, (void *)ov_CreateDevice, (void **)&o_CreateDevice) == SLAM_OK) ok++;
    }
    for (i = 0; i < g_ovNP; i++) if (hook_add(&g_core, g_ovPFn[i], g_ovPThunk[i], (void **)&o_P[i]) == SLAM_OK) ok++;
    if (g_ovSCFn && hook_add(&g_core, g_ovSCFn, (void *)ov_SCP, (void **)&o_SCP) == SLAM_OK) ok++;
    InterlockedExchange(&g_d3dOff, 0);
    slog("gfx: SLAM's Direct3D hooks back in (%d)", ok);
}

/* list shown (or nothing to show) and no mod uses the graphics service: take every SLAM hook out of Direct3D again */
static void ov_maybe_unhook(void)
{
    if (!g_ovDone || g_ovIn || g_gfxLive || g_d3dOff) return;
    EnterCriticalSection(&g_hookLock);
    if (!g_gfxLive && !g_d3dOff) {
        d3d_hooks_remove();
        slog("overlay: %s - SLAM's Direct3D hooks removed", g_ovTexShown ? "mod list shown" : "nothing to show");
    }
    LeaveCriticalSection(&g_hookLock);
}

/* ---- the hooks -------------------------------------------------------------------------------- */
static void ov_frame(IDirect3DDevice9 *dev)                /* once per frame, before the real Present */
{
    if (g_ovIn) return;
    if (g_gfxLive) gfx_frame(dev);                          /* mods first, the SLAM list on top of them */
    if (g_ovDone) return;
    ov_draw(dev);
    if (g_ovTex && GetTickCount() - g_ovT0 >= (DWORD)g_ovMs) {
        IDirect3DTexture9_Release(g_ovTex); g_ovTex = 0;
        InterlockedExchange(&g_ovDone, 1);
    }
}
static HRESULT ov_pres(int i, IDirect3DDevice9 *dev, const RECT *a, const RECT *b, HWND w, const RGNDATA *r)
{
    HRESULT hr;
    ov_frame(dev);
    InterlockedIncrement(&g_ovIn);
    hr = o_P[i](dev, a, b, w, r);
    InterlockedDecrement(&g_ovIn);
    if (g_ovDone && !g_ovIn) ov_maybe_unhook();
    return hr;
}
static HRESULT WINAPI ov_P0(IDirect3DDevice9 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { return ov_pres(0, d, a, b, w, r); }
static HRESULT WINAPI ov_P1(IDirect3DDevice9 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { return ov_pres(1, d, a, b, w, r); }
static HRESULT WINAPI ov_P2(IDirect3DDevice9 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { return ov_pres(2, d, a, b, w, r); }
static HRESULT WINAPI ov_P3(IDirect3DDevice9 *d, const RECT *a, const RECT *b, HWND w, const RGNDATA *r) { return ov_pres(3, d, a, b, w, r); }
static HRESULT WINAPI ov_SCP(IDirect3DSwapChain9 *sc, const RECT *a, const RECT *b, HWND w, const RGNDATA *r, DWORD f)
{
    HRESULT hr;
    if (!g_ovIn && (!g_ovDone || g_gfxLive)) {
        IDirect3DDevice9 *dev = 0;
        if (SUCCEEDED(IDirect3DSwapChain9_GetDevice(sc, &dev)) && dev) { ov_frame(dev); IDirect3DDevice9_Release(dev); }
    }
    InterlockedIncrement(&g_ovIn);
    hr = o_SCP(sc, a, b, w, r, f);
    InterlockedDecrement(&g_ovIn);
    if (g_ovDone && !g_ovIn) ov_maybe_unhook();
    return hr;
}

static HRESULT WINAPI ov_CreateDevice(IDirect3D9 *d3d, UINT ad, D3DDEVTYPE t, HWND w, DWORD f, D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out)
{
    HRESULT hr = o_CreateDevice(d3d, ad, t, w, f, pp, out);
    if (SUCCEEDED(hr) && out && *out) {
        void *fn = ((void **)*(void **)*out)[17];           /* IDirect3DDevice9::Present of THIS device */
        IDirect3DSwapChain9 *sc = 0;
        int i, have = 0;
        EnterCriticalSection(&g_hookLock);
        g_gfxDev = *out; InterlockedIncrement(&g_devGen);
        if (!g_gfxResetFn) g_gfxResetFn = ((void **)*(void **)*out)[16];   /* IDirect3DDevice9::Reset */
        if (!g_ovBuilt) {
            compat_scan();                                  /* 1.2.0: every mod is in: look for problems now */
            ov_build_list(); g_ovBuilt = 1; g_cpShown = 1;
            slog("overlay: device made (%ux%u)", pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0);
            if (ov_problems()) {
                if (g_ovMs < 10000) g_ovMs = 10000;         /* problems: 10 s, time to read them */
                if (!g_ovShow && g_ovProblems) slog("overlay: [Overlay] Show=0, but SLAM found problems - showing the list ([Overlay] ShowProblems=0 = never)");
                else if (!g_ovShow) InterlockedExchange(&g_ovDone, 1);
            } else if (!g_ovShow) InterlockedExchange(&g_ovDone, 1);
        }
        {   /* always hooked here (taken out again below if nothing uses it): a mod that asks for graphics later gets it */
            for (i = 0; i < g_ovNP; i++) if (g_ovPFn[i] == fn) have = 1;
            if (!have && g_ovNP < OV_MAXP) {
                if (hook_add(&g_core, fn, g_ovPThunk[g_ovNP], (void **)&o_P[g_ovNP]) == SLAM_OK) {
                    g_ovPFn[g_ovNP++] = fn;
                    if (g_ovNP > 1) slog("overlay: this device has another Present (%d) - hooked too", g_ovNP);
                } else if (!g_ovNP) slog("overlay: Present could not be hooked");
            }
            if (!g_ovSCFn && SUCCEEDED(IDirect3DDevice9_GetSwapChain(*out, 0, &sc)) && sc) {   /* the swap chain's Present too */
                void *sfn = ((void **)*(void **)sc)[3];
                if (hook_add(&g_core, sfn, (void *)ov_SCP, (void **)&o_SCP) == SLAM_OK) g_ovSCFn = sfn;
                IDirect3DSwapChain9_Release(sc);
            }
            gfx_hook_reset();
            if (!g_ovNP && !g_ovSCFn) { slog("overlay: Present could not be hooked - no mod list, no mod drawing"); InterlockedExchange(&g_ovDone, 1); }
        }
        if (g_ovDone && !g_gfxLive && !g_d3dOff) {          /* nothing to show, no mod draws: out of Direct3D right away */
            d3d_hooks_remove();
            slog("overlay: nothing to show - SLAM's Direct3D hooks removed");
        }
        LeaveCriticalSection(&g_hookLock);
        /* d3d_on: the game's device, before the game uses it. Tiny windowed test devices (64x64 or less: other tools'
           probes) are not passed on */
        if (g_d3dN && !(pp && pp->Windowed && pp->BackBufferWidth && pp->BackBufferWidth <= 64 && pp->BackBufferHeight <= 64))
            d3d_fire(*out, SLAM_D3D_DEVICE);
    }
    return hr;
}

static IDirect3D9 *WINAPI ov_D3DCreate9(UINT sdk)
{
    IDirect3D9 *d = o_D3DCreate9(sdk);
    if (d && g_d3dN) { g_d3dObj = d; d3d_fire(d, SLAM_D3D_CREATED); }
    if (d && !g_ovCreateDev && (!g_ovDone || g_gfxLive || g_d3dN)) {
        void *fn = ((void **)*(void **)d)[16];              /* IDirect3D9::CreateDevice */
        slog("overlay: Direct3D 9 created - waiting for the device");
        if (hook_add(&g_core, fn, (void *)ov_CreateDevice, (void **)&o_CreateDevice) == SLAM_OK) g_ovCreateDev = fn;
    }
    return d;
}

/* game-ready (before the game creates Direct3D), or later when the first mod asks for the graphics service */
static void d3d_install(void)
{
    HMODULE d3d; void *fn;
    if (g_d3dInstalled) return;
    g_d3dInstalled = 1;
    {   /* ReShade / ENB / ASI-loader d3d9.dll: hook the Windows d3d9 under it, the wrapper is never touched */
        char why[400];
        d3d = d3d9_pick(why, sizeof why);
        if (why[0]) slog("overlay: %s", why);
    }
    fn = d3d ? (void *)GetProcAddress(d3d, "Direct3DCreate9") : 0;
    if (!fn || hook_add(&g_core, fn, (void *)ov_D3DCreate9, (void **)&o_D3DCreate9) != SLAM_OK) {
        slog("overlay: Direct3DCreate9 could not be hooked - no mod list, no mod drawing");
        return;
    }
    g_ovD3DCreate = fn;
}
static void overlay_install(void)
{
    if (!g_ovShow && !g_ovProblems && !g_gfxLive && !g_d3dN) { slog("overlay: off (SLAM.ini [Overlay] Show=0, ShowProblems=0)"); InterlockedExchange(&g_ovDone, 1); return; }
    if (!g_ovShow) slog("overlay: list off ([Overlay] Show=0) - shown only if SLAM finds a problem");
    EnterCriticalSection(&g_hookLock);
    d3d_install();
    LeaveCriticalSection(&g_hookLock);
}

/* api->gfx_on / gfx_off */
static int gfx_register(SlamMod *m, SlamGfxCb cb, void *user)
{
    int i, r = SLAM_OK;
    EnterCriticalSection(&g_hookLock);
    for (i = 0; i < g_gfxN; i++) if (g_gfx[i].live && g_gfx[i].cb == cb && g_gfx[i].user == user) { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_ARGS; }
    for (i = 0; i < g_gfxN && g_gfx[i].live; i++) ;                  /* reuse a slot of a removed callback */
    if (i >= GFX_MAX) { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_MEMORY; }
    g_gfx[i].m = m; g_gfx[i].cb = cb; g_gfx[i].user = user; g_gfx[i].gen = 0;
    InterlockedExchange(&g_gfx[i].live, 1);
    if (i == g_gfxN) InterlockedIncrement(&g_gfxN);
    InterlockedIncrement(&g_gfxLive);
    if (g_d3dOff) d3d_hooks_restore();
    else if (g_ready && !g_d3dInstalled) {
        d3d_install();
        if (!g_gfxDev) slog("gfx: %s asked for graphics after start-up; if the game already made its device, ask in SlamModStart or on_game_ready", owner_name(m));
    }
    gfx_hook_reset();
    if (g_ready && !g_gfxDev && g_d3dInstalled && !g_ovD3DCreate) r = SLAM_ERR_HOOK;
    LeaveCriticalSection(&g_hookLock);
    slog("gfx: %s draws with SLAM's graphics service", owner_name(m));
    return r;
}
static int gfx_unregister(SlamMod *m, SlamGfxCb cb, void *user)
{
    int i, r = SLAM_ERR_NOT_FOUND;
    EnterCriticalSection(&g_hookLock);
    for (i = 0; i < g_gfxN; i++)
        if (g_gfx[i].live && g_gfx[i].m == m && g_gfx[i].cb == cb && g_gfx[i].user == user) {
            InterlockedExchange(&g_gfx[i].live, 0); InterlockedDecrement(&g_gfxLive); r = SLAM_OK; break;
        }
    LeaveCriticalSection(&g_hookLock);
    return r;    /* the hooks go when the next frame sees nobody uses them (ov_maybe_unhook) */
}

/* api->d3d_on */
static int d3d_register(SlamMod *m, SlamGfxCb cb, void *user)
{
    int i; IDirect3D9 *now;
    EnterCriticalSection(&g_hookLock);
    for (i = 0; i < g_d3dN; i++) if (g_d3dReg[i].cb == cb && g_d3dReg[i].user == user) { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_ARGS; }
    if (g_d3dN >= D3D_MAX) { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_MEMORY; }
    g_d3dReg[g_d3dN].m = m; g_d3dReg[g_d3dN].user = user; g_d3dReg[g_d3dN].cb = cb;
    InterlockedIncrement(&g_d3dN);
    if (g_d3dOff) d3d_hooks_restore();
    else if (g_ready && !g_d3dInstalled) d3d_install();
    now = g_d3dObj;
    LeaveCriticalSection(&g_hookLock);
    slog("d3d: %s is told when the game makes Direct3D and its device", owner_name(m));
    if (now) cb(now, SLAM_D3D_CREATED, user);           /* already made: right away */
    return SLAM_OK;
}
