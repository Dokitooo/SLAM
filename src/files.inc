/* files.inc - 1.2.0 file service (api->file_on): see / redirect the files the GAME opens
 *
 * One SLAM link on nba2k14.exe's CreateFileA (and CreateFileW, if the exe imports it), put in only when the first mod
 * asks. Mods that registered are asked in turn, newest first; the first one that gives a new path wins. The file trail
 * of the crash report sits further in, so it records the file that is really opened.
 * Cost when no mod uses it: none (no hook). With mods: one short loop per file the game opens.
 */
#define FS_MAX 32
typedef struct { SlamMod *m; SlamFileCb cb; void *user; volatile LONG live; } FsReg;
static FsReg g_fs[FS_MAX];
static volatile LONG g_fsN, g_fsLive;
static int g_fsHookedA, g_fsHookedW;
typedef HANDLE (WINAPI *CFW_t)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static CFA_t o_fsA; static CFW_t o_fsW;
static DWORD g_fsTls = 0xFFFFFFFF;              /* per thread: inside a callback (a callback that opens a file is not asked again) */

/* ask the mods; 1 = out holds another path */
static int fs_ask(const char *path, char *out, int cap)
{
    int i, n = (int)g_fsN;
    if (!g_fsLive || !path) return 0;
    for (i = n - 1; i >= 0; i--) {
        FsReg *r = &g_fs[i];
        if (!r->live) continue;
        out[0] = 0;
        if (r->cb(path, out, (unsigned)cap, r->user) && out[0]) { out[cap - 1] = 0; return 1; }
    }
    return 0;
}
static HANDLE WINAPI fs_CreateFileA(LPCSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    char alt[MAX_PATH];
    if (name && g_fsLive && !g_crashOnce && mem_readable(name, 1)) {
        int hit; DWORD e = GetLastError();
        if (!TlsGetValue(g_fsTls)) { TlsSetValue(g_fsTls, (LPVOID)1); hit = fs_ask(name, alt, MAX_PATH); TlsSetValue(g_fsTls, 0); }
        else hit = 0;
        SetLastError(e);
        if (hit) return o_fsA(alt, acc, share, sa, disp, flags, tmpl);
    }
    return o_fsA(name, acc, share, sa, disp, flags, tmpl);
}
static HANDLE WINAPI fs_CreateFileW(LPCWSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    char a[MAX_PATH], alt[MAX_PATH]; WCHAR w[MAX_PATH];
    if (name && g_fsLive && !g_crashOnce && mem_readable(name, 2)) {
        int hit = 0; DWORD e = GetLastError();
        if (!TlsGetValue(g_fsTls) && WideCharToMultiByte(CP_ACP, 0, name, -1, a, MAX_PATH, NULL, NULL) > 0) {
            TlsSetValue(g_fsTls, (LPVOID)1);
            hit = fs_ask(a, alt, MAX_PATH) && MultiByteToWideChar(CP_ACP, 0, alt, -1, w, MAX_PATH) > 0;
            TlsSetValue(g_fsTls, 0);
        }
        SetLastError(e);
        if (hit) return o_fsW(w, acc, share, sa, disp, flags, tmpl);
    }
    return o_fsW(name, acc, share, sa, disp, flags, tmpl);
}

/* g_hookLock held */
static void fs_install(void)
{
    if (g_fsTls == 0xFFFFFFFF && (g_fsTls = TlsAlloc()) == 0xFFFFFFFF) { slog("files: no thread slot - file callbacks off"); return; }
    if (!g_fsHookedA && hook_import(&g_core, "KERNEL32.dll", "CreateFileA", (void *)fs_CreateFileA, (void **)&o_fsA) == SLAM_OK) g_fsHookedA = 1;
    if (!g_fsHookedW && hook_import(&g_core, "KERNEL32.dll", "CreateFileW", (void *)fs_CreateFileW, (void **)&o_fsW) == SLAM_OK) g_fsHookedW = 1;
    if (!g_fsHookedA && !g_fsHookedW) slog("files: the game's CreateFile could not be hooked - file callbacks will not be called");
}
static int fs_register(SlamMod *m, SlamFileCb cb, void *user)
{
    int i;
    EnterCriticalSection(&g_hookLock);
    for (i = 0; i < g_fsN; i++) if (g_fs[i].live && g_fs[i].cb == cb && g_fs[i].user == user) { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_ARGS; }
    if (g_fsN >= FS_MAX) { LeaveCriticalSection(&g_hookLock); return SLAM_ERR_MEMORY; }
    i = (int)g_fsN;                                     /* new ones at the end = asked first (newest first) */
    g_fs[i].m = m; g_fs[i].cb = cb; g_fs[i].user = user;
    InterlockedExchange(&g_fs[i].live, 1);
    InterlockedIncrement(&g_fsN); InterlockedIncrement(&g_fsLive);
    fs_install();
    LeaveCriticalSection(&g_hookLock);
    slog("files: %s watches the files the game opens", owner_name(m));
    return (g_fsHookedA || g_fsHookedW) ? SLAM_OK : SLAM_ERR_HOOK;
}
static int fs_unregister(SlamMod *m, SlamFileCb cb, void *user)
{
    int i, r = SLAM_ERR_NOT_FOUND;
    EnterCriticalSection(&g_hookLock);
    for (i = 0; i < g_fsN; i++)
        if (g_fs[i].live && g_fs[i].m == m && g_fs[i].cb == cb && g_fs[i].user == user) {
            InterlockedExchange(&g_fs[i].live, 0); InterlockedDecrement(&g_fsLive); r = SLAM_OK; break;
        }
    LeaveCriticalSection(&g_hookLock);
    return r;                                           /* the link stays (passes straight through): removing import links is not worth the risk */
}
