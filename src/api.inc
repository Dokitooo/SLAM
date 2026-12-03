/* api.inc - the SLAM_API table every SLAM mod receives in SlamModStart
 *
 * Rule that keeps old mods working with every SLAM 1.x: fields are only ever ADDED at the end
 * of SLAM_API (slam.h), never removed, reordered or changed. A mod built for API 1 runs on any
 * later SLAM; a mod that needs a newer API is refused with a SLAM.log line (loader.inc).
 */

/* a SlamMod* coming from a mod: only ours are accepted */
static int mod_ok(SlamMod *m)
{
    return m == &g_core || (m >= &g_mods[0] && m < &g_mods[g_modN]);
}

static const char *SLAM_CALL api_game_dir(void) { return g_gameDir; }
static const char *SLAM_CALL api_mod_dir(SlamMod *m) { return mod_ok(m) ? m->dir : g_gameDir; }
static const char *SLAM_CALL api_mod_ini(SlamMod *m) { return mod_ok(m) ? m->ini : ""; }

static void SLAM_CALL api_log(SlamMod *m, const char *fmt, ...)
{
    char text[1100]; va_list ap;
    if (!fmt) return;
    va_start(ap, fmt); s_vfmt(text, sizeof(text), fmt, ap); va_end(ap);
    mod_log_line(mod_ok(m) && m != &g_core ? m : 0, text);
}

static int SLAM_CALL api_hook(SlamMod *m, void *target, void *detour, void **original)
{
    int r;
    if (!mod_ok(m)) return SLAM_ERR_ARGS;
    r = hook_add(m, target, detour, original);
    if (r == SLAM_OK) InterlockedIncrement(&m->nHooks);
    else slog("hooks: %s: hook at %08X failed (%d)", m->name, (u32)target, r);
    return r;
}
static int SLAM_CALL api_unhook(SlamMod *m, void *target, void *detour)
{
    int r;
    if (!mod_ok(m)) return SLAM_ERR_ARGS;
    r = hook_remove(m, target, detour);
    if (r == SLAM_OK) InterlockedDecrement(&m->nHooks);
    return r;
}
static int SLAM_CALL api_patch(SlamMod *m, void *addr, const void *bytes, unsigned len)
{
    int r;
    if (!mod_ok(m)) return SLAM_ERR_ARGS;
    r = patch_add(m, addr, bytes, len);
    if (r == SLAM_OK) InterlockedIncrement(&m->nPatches);
    else if (r != SLAM_ERR_CONFLICT) slog("patches: %s: %u bytes at %08X failed (%d)", m->name, len, (u32)addr, r);
    return r;
}
static int SLAM_CALL api_unpatch(SlamMod *m, void *addr)
{
    int r;
    if (!mod_ok(m)) return SLAM_ERR_ARGS;
    r = patch_remove(m, addr);
    if (r == SLAM_OK) InterlockedDecrement(&m->nPatches);
    return r;
}
static int SLAM_CALL api_read(const void *addr, void *out, unsigned len)
{
    if (!addr || !out || !mem_readable(addr, len)) return 0;
    memcpy(out, addr, len);
    return 1;
}

static int SLAM_CALL api_on_game_ready(SlamMod *m, SlamReadyCb cb, void *user)
{
    int now = 0;
    if (!mod_ok(m) || !cb) return SLAM_ERR_ARGS;
    EnterCriticalSection(&g_hookLock);
    if (g_ready) now = 1;
    else if (g_readyN < 128) { g_readyCb[g_readyN] = cb; g_readyUser[g_readyN] = user; g_readyMod[g_readyN] = m; g_readyN++; }
    else { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_MEMORY; }
    LeaveCriticalSection(&g_hookLock);
    if (now) cb(user);
    return SLAM_OK;
}

static int SLAM_CALL api_find_mod(const char *name, char *versionOut, unsigned cap)
{
    int i;
    if (versionOut && cap) versionOut[0] = 0;
    if (!name) return 0;
    for (i = 0; i < g_modN; i++) {
        SlamMod *m = &g_mods[i];
        if (m->isSlam && m->started && !m->failed && s_ieq(m->name, name)) {
            if (versionOut && cap) s_cpy(versionOut, m->version, (int)cap);
            return 1;
        }
    }
    return 0;
}
static void *SLAM_CALL api_game_base(void) { return (void *)g_exeBase; }
static unsigned SLAM_CALL api_exe_timestamp(void) { return g_exeTs; }
static int SLAM_CALL api_game_is_ready(void) { return g_ready != 0; }
static void SLAM_CALL api_crash_note(SlamMod *m, const char *text)
{
    if (!mod_ok(m)) return;
    if (!text) { m->crashNote[0] = 0; return; }
    s_cpy(m->crashNote, text, sizeof(m->crashNote));
}

static int SLAM_CALL api_hook_import(SlamMod *m, const char *dll, const char *fn, void *detour, void **original)
{
    int r;
    if (!mod_ok(m)) return SLAM_ERR_ARGS;
    r = hook_import(m, dll, fn, detour, original);
    if (r == SLAM_OK) InterlockedIncrement(&m->nHooks);
    else if (r != SLAM_ERR_CONFLICT) slog("hooks: %s: import hook %s!%s failed (%d)", m->name, dll ? dll : "?", fn ? fn : "?", r);
    return r;
}
static int SLAM_CALL api_unhook_import(SlamMod *m, const char *dll, const char *fn, void *detour)
{
    u32 *slot; int r;
    if (!mod_ok(m) || !dll || !fn) return SLAM_ERR_ARGS;
    if (!(slot = exe_import_slot(dll, fn))) return SLAM_ERR_NOT_FOUND;
    r = hook_remove(m, slot, detour);
    if (r == SLAM_OK) InterlockedDecrement(&m->nHooks);
    return r;
}

/* ---- API 2 (SLAM 1.2.0) ------------------------------------------------------------------------ */
static int SLAM_CALL api_gfx_on(SlamMod *m, SlamGfxCb cb, void *user)
{ if (!mod_ok(m) || !cb) return SLAM_ERR_ARGS; return gfx_register(m, cb, user); }
static int SLAM_CALL api_gfx_off(SlamMod *m, SlamGfxCb cb, void *user)
{ if (!mod_ok(m) || !cb) return SLAM_ERR_ARGS; return gfx_unregister(m, cb, user); }
static void *SLAM_CALL api_gfx_device(void) { return (void *)g_gfxDev; }
static int SLAM_CALL api_d3d_on(SlamMod *m, SlamGfxCb cb, void *user)
{ if (!mod_ok(m) || !cb) return SLAM_ERR_ARGS; return d3d_register(m, cb, user); }
static int SLAM_CALL api_file_on(SlamMod *m, SlamFileCb cb, void *user)
{ if (!mod_ok(m) || !cb) return SLAM_ERR_ARGS; return fs_register(m, cb, user); }
static int SLAM_CALL api_file_off(SlamMod *m, SlamFileCb cb, void *user)
{ if (!mod_ok(m) || !cb) return SLAM_ERR_ARGS; return fs_unregister(m, cb, user); }

#define G_GAME_MODE  0x01E85CD4u          /* build 52202C7F */
#define G_TEAM_HOME  0x015A6764u          /* team record pointers of the current game (home, away) */
static unsigned SLAM_CALL api_game_mode(void)
{
    u32 v;
    if (g_exeTs != SLAM_KNOWN_EXE_TS || !g_ready || !mem_readable((void *)G_GAME_MODE, 4)) return 0xFFFFFFFFu;
    v = *(volatile u32 *)G_GAME_MODE;
    return v;
}
static void *SLAM_CALL api_team(int away)
{
    u32 rec, p0;
    if (g_exeTs != SLAM_KNOWN_EXE_TS || !g_ready || (away != 0 && away != 1)) return 0;
    if (!mem_readable((void *)(G_TEAM_HOME + 4u * (u32)away), 4)) return 0;
    rec = *(volatile u32 *)(G_TEAM_HOME + 4u * (u32)away);
    /* looks like a team record? readable, and its first player pointer (+0x00) and name pointer (+0x50) readable */
    if (rec < 0x10000 || !mem_readable((void *)rec, 0x90)) return 0;
    p0 = *(volatile u32 *)rec;
    if (p0 < 0x10000 || !mem_readable((void *)p0, 0x40)) return 0;
    if (!mem_readable((void *)*(volatile u32 *)(rec + 0x50), 2)) return 0;
    return (void *)rec;
}
static int SLAM_CALL api_key_down(int vk)
{
    DWORD pid = 0; HWND w;
    if (vk <= 0 || vk > 255 || !(GetAsyncKeyState(vk) & 0x8000)) return 0;
    w = GetForegroundWindow();
    if (!w) return 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}
static void SLAM_CALL api_notice(SlamMod *m, int level, const char *text)
{
    char t[160];
    if (!mod_ok(m) || !text || !mem_readable(text, 1)) return;
    if (m == &g_core) s_cpy(t, text, sizeof t);
    else { s_cpy(t, m->name, sizeof t); s_cat(t, ": ", sizeof t); s_cat(t, text, sizeof t); }
    compat_add(level <= SLAM_NOTE_INFO ? CP_INFO : level == SLAM_NOTE_WARN ? CP_WARN : CP_BAD, t, "(from the mod itself)");
}

static const SLAM_API g_api = {
    sizeof(SLAM_API), SLAM_API_VERSION, SLAM_VERSION,
    api_game_dir, api_mod_dir, api_mod_ini,
    api_log,
    api_hook, api_unhook, api_patch, api_unpatch, api_read,
    api_on_game_ready,
    api_find_mod, api_game_base, api_exe_timestamp, api_game_is_ready,
    api_crash_note,
    api_hook_import, api_unhook_import,
    /* API 2 */
    api_gfx_on, api_gfx_off, api_gfx_device,
    api_file_on, api_file_off,
    api_game_mode, api_team, api_key_down,
    api_notice,
    api_d3d_on,
};
/* the order above must match slam.h: checked at compile time */
#include <stddef.h>
typedef char api_check_v1[(offsetof(SLAM_API, unhook_import) == 76 && offsetof(SLAM_API, gfx_on) == 80) ? 1 : -1];   /* API 1 = 80 bytes */
typedef char api_check_v2[(offsetof(SLAM_API, notice) == 112 && offsetof(SLAM_API, d3d_on) == 116 && sizeof(SLAM_API) == 120) ? 1 : -1];
typedef char mi_check[(sizeof(SLAM_ModInfo) == 28 && offsetof(SLAM_ModInfo, needs) == 20) ? 1 : -1];
