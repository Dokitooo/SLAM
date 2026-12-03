/* MyHud - starting point for a presentation / interface mod (scorebug, lower thirds, menus...).
 *
 * Uses SLAM 1.2.0's graphics service: no Direct3D hooking of your own. SLAM calls draw() once per frame,
 * already inside BeginScene, with the back buffer as target, AFTER ReShade / ENB / SweetFX - and puts every render
 * state back afterwards. It works next to other HUD mods (each one is called in turn).
 *
 * This example draws a box in the top right corner while a game is on (both teams known); F9 hides / shows it.
 * Rename "MyHud" everywhere (file names too). Needs SLAM 1.2.0 (API 2): older SLAMs show the "SLAM is too old" window.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define COBJMACROS
#include <d3d9.h>
#define SLAM_SDK_IMPLEMENTATION
#include "slam.h"

/* name, version, author, what it needs, what it clashes with (both optional: 0) */
SLAM_MOD_EX("MyHud", "0.1.0", "your name", 0, 0)

/* built without the C runtime (build_linux.sh passes -DSLAM_NO_CRT): the linker wants this symbol as soon as a mod
   uses float. With Visual Studio's normal build (build_msvc.bat) the C runtime brings it. */
#ifdef SLAM_NO_CRT
#ifdef __cplusplus
extern "C"
#endif
int _fltused = 0x9875;
#endif

static const SLAM_API *api;
static SlamMod *me;
static volatile LONG g_hidden;
static int g_wasDown, g_x = 24, g_y = 24, g_w = 260, g_h = 60;

typedef struct { float x, y, z, rhw; DWORD color; } Vtx;

static void box(IDirect3DDevice9 *dev, float x, float y, float w, float h, DWORD argb)
{
    Vtx v[4] = { { x - 0.5f, y - 0.5f, 0, 1, argb }, { x + w - 0.5f, y - 0.5f, 0, 1, argb },
                 { x - 0.5f, y + h - 0.5f, 0, 1, argb }, { x + w - 0.5f, y + h - 0.5f, 0, 1, argb } };
    IDirect3DDevice9_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, v, sizeof(Vtx));
}

static void SLAM_CALL gfx(void *device, int event, void *user)
{
    IDirect3DDevice9 *dev = (IDirect3DDevice9 *)device;
    D3DVIEWPORT9 vp;
    (void)user;
    if (event == SLAM_GFX_DEVICE) { api->log(me, "device ready"); return; }      /* make textures / fonts here */
    if (event == SLAM_GFX_RESET_BEFORE || event == SLAM_GFX_RESET_AFTER) return;  /* D3DPOOL_DEFAULT things: free / remake */
    if (event != SLAM_GFX_DRAW) return;

    /* toggle: only when the game window is in front */
    {
        int down = api->key_down(VK_F9);
        if (down && !g_wasDown) InterlockedExchange(&g_hidden, !g_hidden);
        g_wasDown = down;
    }
    if (g_hidden || !api->team(0) || !api->team(1)) return;                     /* no game on: draw nothing */

    /* the states this drawing needs - SLAM restores all of them after every mod has drawn */
    IDirect3DDevice9_SetVertexShader(dev, NULL);
    IDirect3DDevice9_SetPixelShader(dev, NULL);
    IDirect3DDevice9_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    IDirect3DDevice9_SetTexture(dev, 0, NULL);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_LIGHTING, FALSE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHATESTENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice9_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    IDirect3DDevice9_SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);

    IDirect3DDevice9_GetViewport(dev, &vp);
    box(dev, (float)(vp.Width - g_x - g_w), (float)g_y, (float)g_w, (float)g_h, 0xB0101418);          /* panel */
    box(dev, (float)(vp.Width - g_x - g_w), (float)(g_y + g_h - 4), (float)g_w, 4.0f, 0xFFE0A030);    /* accent line */
}

static void SLAM_CALL on_ready(void *user)
{
    (void)user;
    api->log(me, "game mode number now: %u", api->game_mode());
}

SLAM_EXPORT int SLAM_CALL SlamModStart(const SLAM_API *a, SlamMod *self)
{
    const char *ini;
    api = a; me = self;
    if (!SLAM_HAS(api, notice)) return 1;               /* (cannot happen: the SDK stub already refuses old SLAMs) */
    ini = api->mod_ini(me);
    g_x = GetPrivateProfileIntA("MyHud", "Right", 24, ini);
    g_y = GetPrivateProfileIntA("MyHud", "Top", 24, ini);
    if (api->gfx_on(me, gfx, 0) != SLAM_OK) api->notice(me, SLAM_NOTE_WARN, "could not draw - HUD off (see SLAM.log)");
    api->on_game_ready(me, on_ready, 0);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD why, LPVOID reserved)
{
    (void)reserved;
    if (why == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(inst); SlamSdk_OnAttach(inst); }
    return TRUE;
}
