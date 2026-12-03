/* graphics.inc - 1.1.1: one graphics wrapper only.
 *
 * NBA 2K14 is a Direct3D 9 game. ReShade (and similar) as d3d9.dll in the game folder works. Players often
 * also have a ReShade dxgi.dll there (from another game's install, or a newer ReShade that installs as
 * dxgi.dll). Windows' d3d9.dll loads dxgi.dll while it starts Direct3D, so the second ReShade loads too and
 * both hook the same device: the game crashes (seen in crash reports: d3d9.dll ReShade 4.9 + dxgi.dll 6.8).
 *
 * When BOTH are graphics wrappers (d3d9.dll = ReShade / ENB / SweetFX / FXAA injector, dxgi.dll = ReShade /
 * ENB), SLAM loads Windows' own dxgi.dll first, by its full path, at the game's entry point - before
 * Direct3D starts. Windows then gives that one to everybody who asks for "dxgi.dll", so the game folder's
 * dxgi.dll is never loaded. Nothing is deleted or renamed; d3d9.dll (the wrapper made for this game) is kept.
 * Anything else (an ASI loader named d3d9.dll, DXVK, only one wrapper) is left exactly as it is.
 *   SLAM.ini  [Graphics] Wrappers=Auto|One|Both (1.2.0; old OneWrapper=0 = Both)
 */

/* 1.2.0: [Graphics] Wrappers = Auto | One | Both
 *   Auto (default) - only a ReShade/ENB d3d9.dll + ReShade/ENB dxgi.dll pair (two ReShades = the crash seen in
 *                    reports) is kept apart; SweetFX / FXAA / anything else as dxgi.dll is used as the player wants
 *   One            - the 1.1.4 rule: any graphics tool as dxgi.dll is kept out
 *   Both           - nothing is kept out
 * An old OneWrapper=0 still means Both (players were told to set it); OneWrapper=1 means Auto. */
enum { GX_AUTO, GX_ONE, GX_BOTH };
static int g_cfgWrappers = GX_AUTO;
static char g_cfgWrappersWhy[80];
static void graphics_config(const char *ini)
{
    char w[16]; int one = GetPrivateProfileIntA("Graphics", "OneWrapper", -1, ini);
    GetPrivateProfileStringA("Graphics", "Wrappers", "", w, sizeof(w), ini);
    if (one == 0) { g_cfgWrappers = GX_BOTH; s_cpy(g_cfgWrappersWhy, "OneWrapper=0", sizeof(g_cfgWrappersWhy)); }
    else if (s_ieq(w, "Both") || s_ieq(w, "0")) { g_cfgWrappers = GX_BOTH; s_cpy(g_cfgWrappersWhy, "Wrappers=Both", sizeof(g_cfgWrappersWhy)); }
    else if (s_ieq(w, "One") || s_ieq(w, "1")) { g_cfgWrappers = GX_ONE; s_cpy(g_cfgWrappersWhy, "Wrappers=One", sizeof(g_cfgWrappersWhy)); }
    else { g_cfgWrappers = GX_AUTO; s_cpy(g_cfgWrappersWhy, w[0] && !s_ieq(w, "Auto") ? "Wrappers=? (unknown value, Auto used)" : "Wrappers=Auto", sizeof(g_cfgWrappersWhy)); }
}
static const char *gx_mode_name(void) { return g_cfgWrappers == GX_BOTH ? "Both" : g_cfgWrappers == GX_ONE ? "One" : "Auto"; }
static int gx_is_reshade_enb(const char *k) { return k && (s_ieq(k, "ReShade") || s_ieq(k, "ENB")); }

/* what a game-folder d3d9.dll / dxgi.dll is, for the log ("" = not a known graphics tool, 0 = no file).
 * 1.2.0: the file is read once and searched in ONE pass for all names (1.1.4 searched it once per name: up to 12 passes
 * over a 5-60 MB ReShade/ENB dll at every game start). */
static const char *gx_kind(const char *path)
{
    static const struct { const char *text; int kind; } k[] = {
        { "dxvk", 0 }, { "reshade", 1 }, { "enbseries", 2 },
        { "injector.ini", 3 }, { "sweetfx", 3 }, { "injectfx", 3 }, { "shaderinjector", 3 }, { "injectsmaa", 3 },
        { "fxaa", 4 }, { "d3d9sweet", 4 } };
    static const char *const names[] = { "DXVK", "ReShade", "ENB", "SweetFX (SMAA/FXAA injector)", "FXAA injector" };
    HANDLE f; DWORD size, got = 0, p; u8 *b; int found = 0, best = 99, i, n = (int)(sizeof(k) / sizeof(k[0])), len[16];
    u8 first[256];
    if (!file_exists(path)) return 0;
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return "";
    size = GetFileSize(f, NULL);
    if (size == INVALID_FILE_SIZE || size < 64 || size > 64u * 1024 * 1024) { CloseHandle(f); return ""; }
    b = (u8 *)VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!b) { CloseHandle(f); return ""; }
    memset(first, 0, sizeof first);
    for (i = 0; i < n; i++) { len[i] = s_len(k[i].text); first[(u8)k[i].text[0]] = 1; }
    if (ReadFile(f, b, size, &got, NULL) && got == size)
        for (p = 0; p < size && best > 0; p++) {
            u8 c = (u8)s_lc((char)b[p]);
            if (!first[c]) continue;
            for (i = 0; i < n; i++)
                if (k[i].kind < best && (u8)k[i].text[0] == c && p + (DWORD)len[i] <= size && !memcmp_i((const char *)b + p, k[i].text, len[i])) {
                    best = k[i].kind; found = 1;
                }
        }
    VirtualFree(b, 0, MEM_RELEASE);
    CloseHandle(f);
    return found ? names[best] : "";
}

/* 1.2.0: which dxgi.dll is kept out depends on [Graphics] Wrappers (above); history: 1.1.1 kept the second of two
 * wrappers out, 1.1.4 ANY graphics wrapper as dxgi.dll (too much: SweetFX setups need theirs).
 * NBA 2K14 is Direct3D 9 and never uses dxgi.dll itself - but Windows' d3d9.dll (Windows 10/11) loads dxgi.dll while
 * Direct3D starts, so a dxgi.dll in the game folder ends up inside Direct3D 9: a second ReShade, or SweetFX's 2012
 * SMAA injector dxgi.dll (it rewrites CreateDXGIFactory for Direct3D 10/11 games - SweetFX packs ship it next to
 * their d3d9.dll and players copy both) - and the game crashes or never shows its window. So SLAM loads Windows' own
 * dxgi.dll first, by its full path, at the game's entry point: the game folder's dxgi.dll is never loaded, nothing
 * is moved or deleted. d3d9.dll (ReShade / ENB / SweetFX / FXAA injector made for D3D9 games) works as without SLAM.
 * DXVK and unknown dxgi.dll files are left alone. [Graphics] OneWrapper=0 = off. */
static void graphics_guard(void)
{
    char d3d9[MAX_PATH], dxgi[MAX_PATH], sys[MAX_PATH], have[MAX_PATH], t[160];
    const char *k9, *kx;
    HMODULE m;
    s_cpy(d3d9, g_gameDir, MAX_PATH); s_cat(d3d9, "d3d9.dll", MAX_PATH);
    s_cpy(dxgi, g_gameDir, MAX_PATH); s_cat(dxgi, "dxgi.dll", MAX_PATH);
    k9 = gx_kind(d3d9);
    if (k9) slog("graphics: d3d9.dll in the game folder: %s", k9[0] ? k9 : "not a known graphics tool (ASI loader?)");
    kx = gx_kind(dxgi);
    if (!kx) return;
    if (!kx[0]) { slog("graphics: dxgi.dll in the game folder is not a known graphics tool - left alone"); return; }
    if (s_ieq(kx, "DXVK")) { slog("graphics: dxgi.dll in the game folder is DXVK - left alone"); return; }
    slog("graphics: dxgi.dll in the game folder: %s. [Graphics] mode: %s (%s)", kx, gx_mode_name(), g_cfgWrappersWhy);
    if (g_cfgWrappers == GX_BOTH) {
        slog("graphics: both are used (mode Both)%s", gx_is_reshade_enb(k9) && gx_is_reshade_enb(kx) ?
             " - WARNING two ReShade/ENB copies in one game often crash it. If the game crashes, set [Graphics] Wrappers=Auto" : "");
        if (gx_is_reshade_enb(k9) && gx_is_reshade_enb(kx)) {
            s_fmt(t, sizeof(t), "d3d9.dll (%s) + dxgi.dll (%s) both on: may crash", k9, kx);
            compat_add(CP_WARN, t, "Two ReShade/ENB copies run at once (SLAM.ini [Graphics] Wrappers=Both or OneWrapper=0). If the game crashes, set Wrappers=Auto.");
        }
        return;
    }
    if (g_cfgWrappers == GX_AUTO && !(gx_is_reshade_enb(k9) && gx_is_reshade_enb(kx))) {
        slog("graphics: dxgi.dll (%s) is used as it is - mode Auto only keeps a second ReShade/ENB out%s", kx,
             k9 && k9[0] ? "" : " (no graphics d3d9.dll next to it)");
        return;
    }
    m = GetModuleHandleA("dxgi.dll");
    if (m) {
        have[0] = 0; GetModuleFileNameA(m, have, MAX_PATH);
        if (s_ieq(have, dxgi)) slog("graphics: dxgi.dll (%s) was already loaded before SLAM could keep it out. Move dxgi.dll out of the game folder", kx);
        else slog("graphics: dxgi.dll in the game folder (%s) will not load - Windows' dxgi.dll is already in use (%s)", kx, have);
        return;
    }
    GetSystemDirectoryA(sys, MAX_PATH); s_cat(sys, "\\dxgi.dll", MAX_PATH);
    m = LoadLibraryA(sys);
    if (m) {
        slog("graphics: dxgi.dll in the game folder (%s) is NOT used: Windows' own dxgi.dll was loaded in its place%s. "
             "Nothing was moved or deleted; d3d9.dll%s%s%s works as usual. To use both: SLAM.ini [Graphics] Wrappers=Both", kx,
             g_cfgWrappers == GX_AUTO ? " (two ReShade/ENB copies crash the game)" : " (mode One)",
             k9 && k9[0] ? " (" : "", k9 && k9[0] ? k9 : "", k9 && k9[0] ? ")" : "");
        s_fmt(t, sizeof(t), "dxgi.dll (%s) kept off - d3d9.dll is used", kx);
        compat_add(CP_INFO, t, "SLAM loaded Windows' dxgi.dll instead of the game folder's, so only one graphics wrapper runs. "
                               "Want both anyway? SLAM.ini [Graphics] Wrappers=Both");
    } else slog("graphics: dxgi.dll in the game folder is %s - Windows' dxgi.dll could not be loaded (%s), it stays. Move dxgi.dll out of the game folder", kx, sys);
}

/* at game ready: which dxgi.dll is really in use (for the log) */
static void graphics_check(void)
{
    char have[MAX_PATH], dxgi[MAX_PATH]; HMODULE m = GetModuleHandleA("dxgi.dll");
    if (!m) return;
    have[0] = 0; GetModuleFileNameA(m, have, MAX_PATH);
    s_cpy(dxgi, g_gameDir, MAX_PATH); s_cat(dxgi, "dxgi.dll", MAX_PATH);
    if (s_ieq(have, dxgi)) slog("graphics: dxgi.dll in use is the game folder's (%s)", have);
}
