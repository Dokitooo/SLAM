/* compat.inc - 1.2.0: "something will not work" notices, in plain words
 *
 * Every problem SLAM can see is one short line in the start-up list (top left, next to the mods) and a full
 * explanation in SLAM\SLAM.log ("NOTICE ..."). Nothing here runs per frame: the checks run once when the game
 * creates its Direct3D device (right before the list is drawn) and with the 10 s check SLAM already did.
 *
 * Sources:
 *   - SLAM.ini problems (copies Windows hides in VirtualStore, a section or setting written twice, other SLAM.ini files)
 *   - graphics wrappers (graphics.inc)
 *   - the same mod twice, a mod file in two folders
 *   - what mods declare themselves (SlamModInfo needs / conflicts, SDK 2)
 *   - SLAM\compat.txt: rules anyone can write (format at the end of this file and in the shipped compat.txt)
 *   - hooks / patches / import slots changed later by something outside SLAM (hooks.inc, named by its module)
 */
#define CP_MAX 24
static struct { int level; char text[92]; } g_cp[CP_MAX];
static volatile LONG g_cpN, g_cpLock, g_cpLate;
static int g_cpShown;                                  /* the list is on screen / gone: later notices only go to the log */

static void compat_add(int level, const char *shortText, const char *detail)
{
    int i, spin;
    if (!shortText || !shortText[0]) return;
    for (spin = 0; InterlockedCompareExchange(&g_cpLock, 1, 0); spin++) { if (spin > 4000) return; Sleep(0); }
    for (i = 0; i < g_cpN; i++) if (s_ieq(g_cp[i].text, shortText)) break;
    if (i == g_cpN) {
        slog("NOTICE %s: %s%s%s", level == CP_BAD ? "PROBLEM" : level == CP_WARN ? "WARNING" : "info", shortText,
             detail && detail[0] ? " - " : "", detail ? detail : "");
        if (g_cpShown) InterlockedIncrement(&g_cpLate);
        else if (g_cpN < CP_MAX) { g_cp[g_cpN].level = level; s_cpy(g_cp[g_cpN].text, shortText, sizeof(g_cp[0].text)); g_cpN++; }
    } else if (level > g_cp[i].level) g_cp[i].level = level;
    InterlockedExchange(&g_cpLock, 0);
}
static int compat_count(int minLevel)
{
    int i, n = 0;
    for (i = 0; i < g_cpN; i++) if (g_cp[i].level >= minLevel) n++;
    return n;
}

/* ---- version compare: "1.10.2" > "1.9" ------------------------------------------------------------ */
static int ver_cmp(const char *a, const char *b)
{
    while (*a || *b) {
        u32 x = 0, y = 0;
        while (*a && (*a < '0' || *a > '9')) a++;
        while (*b && (*b < '0' || *b > '9')) b++;
        while (*a >= '0' && *a <= '9') x = x * 10 + (u32)(*a++ - '0');
        while (*b >= '0' && *b <= '9') y = y * 10 + (u32)(*b++ - '0');
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

/* is "name" here? A SLAM mod name ("BodyHook"), a plain mod's file name with or without .asi, or any loaded
   module ("meter_core.dll"). versionOut: the SLAM mod's version ("" for others). */
static int cp_present(const char *name, char *versionOut, int cap)
{
    int i, n = s_len(name);
    char file[MAX_PATH];
    if (versionOut && cap) versionOut[0] = 0;
    if (!n) return 0;
    for (i = 0; i < g_modN; i++) {
        SlamMod *m = &g_mods[i];
        if (s_ieq(m->name, name) || s_ieq(s_base(m->file), name)) { if (versionOut) s_cpy(versionOut, m->version, cap); return 1; }
    }
    s_cpy(file, name, MAX_PATH);
    for (i = 0; file[i] && file[i] != '.'; i++) ;
    if (!file[i]) return 0;                                    /* plain names are mod names only */
    return GetModuleHandleA(file) != 0;
}

/* one entry of a "a, b>=1.2, c" list -> name + optional minimum version */
static const char *cp_next(const char *list, char *name, int cap, char *minVer, int vcap)
{
    int n = 0, v = 0;
    while (*list == ' ' || *list == ',' || *list == ';' || *list == '\t') list++;
    if (!*list) return 0;
    while (*list && *list != ',' && *list != ';' && *list != '>' && n < cap - 1) name[n++] = *list++;
    while (n && (name[n - 1] == ' ' || name[n - 1] == '\t')) n--;
    name[n] = 0; minVer[0] = 0;
    if (*list == '>') {
        list++; if (*list == '=') list++;
        while (*list == ' ') list++;
        while (*list && *list != ',' && *list != ';' && *list != ' ' && v < vcap - 1) minVer[v++] = *list++;
        minVer[v] = 0;
    }
    while (*list && *list != ',' && *list != ';') list++;
    return list;
}

/* SDK 2: SlamModInfo.needs / .conflicts */
static void cp_check_declared(void)
{
    int i; char nm[64], mv[32], have[32], t[160], d[400]; const char *p;
    for (i = 0; i < g_modN; i++) {
        SlamMod *m = &g_mods[i];
        if (!m->isSlam) continue;
        for (p = m->needs; p && (p = cp_next(p, nm, sizeof nm, mv, sizeof mv)) != 0; ) {
            if (!nm[0]) continue;
            if (!cp_present(nm, have, sizeof have)) {
                s_fmt(t, sizeof t, "%s needs %s - not installed", m->name, nm);
                s_fmt(d, sizeof d, "%s says it needs %s%s%s. Install it, or %s may not work.", m->name, nm, mv[0] ? " " : "", mv, m->name);
                compat_add(CP_BAD, t, d);
            } else if (mv[0] && have[0] && ver_cmp(have, mv) < 0) {
                s_fmt(t, sizeof t, "%s needs %s %s or newer (you have %s)", m->name, nm, mv, have);
                compat_add(CP_BAD, t, "Update that mod.");
            }
        }
        for (p = m->conflicts; p && (p = cp_next(p, nm, sizeof nm, mv, sizeof mv)) != 0; ) {
            if (!nm[0] || s_ieq(nm, m->name) || !cp_present(nm, have, sizeof have)) continue;
            if (mv[0] && have[0] && ver_cmp(have, mv) >= 0) continue;     /* "Other>=2.0": only older ones clash */
            s_fmt(t, sizeof t, "%s does not work with %s", m->name, nm);
            s_fmt(d, sizeof d, "%s says it conflicts with %s%s%s. Remove one of them (or SLAM.ini [Mods] Disabled=).", m->name, nm,
                  mv[0] ? " older than " : "", mv);
            compat_add(CP_BAD, t, d);
        }
    }
}

/* the same SLAM mod twice (two different files) */
static void cp_check_twice(void)
{
    int i, j; char t[160], d[700];
    for (i = 0; i < g_modN; i++)
        for (j = i + 1; j < g_modN; j++)
            if (g_mods[i].isSlam && g_mods[j].isSlam && s_ieq(g_mods[i].name, g_mods[j].name)) {
                s_fmt(t, sizeof t, "%s is installed twice", g_mods[i].name);
                s_fmt(d, sizeof d, "%s (%s) and %s (%s). Keep one - two copies hook the same game code twice.",
                      g_mods[i].rel, g_mods[i].version, g_mods[j].rel, g_mods[j].version);
                compat_add(CP_BAD, t, d);
            }
}

/* SLAM\compat.txt
 *   conflict: A, B [| text]       A and B both installed
 *   needs: A, B [| text]          A installed but not B   (B>=1.2 = at least that version)
 *   old: A < 1.2.3 [| text]       A older than 1.2.3
 *   file: some\path.dll [| text]  this file is in the game folder (leftovers of old installs)
 * Names: SLAM mod names, .asi file names, or any .dll name. '#' or ';' starts a comment line. */
static void cp_rule(char *line, int lineNo)
{
    char *msg = 0, *body, nm[64], mv[32], have[32], t[160], d[600]; const char *p; int i, kind;
    for (i = 0; line[i]; i++) if (line[i] == '|') { line[i] = 0; msg = line + i + 1; while (*msg == ' ') msg++; break; }
    while (*line == ' ' || *line == '\t') line++;
    if (!*line || *line == '#' || *line == ';') return;
    if (!memcmp_i(line, "conflict:", 9)) { kind = 1; body = line + 9; }
    else if (!memcmp_i(line, "needs:", 6)) { kind = 2; body = line + 6; }
    else if (!memcmp_i(line, "old:", 4)) { kind = 3; body = line + 4; }
    else if (!memcmp_i(line, "file:", 5)) { kind = 4; body = line + 5; }
    else { slog("compat: line %d not understood (a rule starts with conflict: needs: old: or file:)", lineNo); return; }
    if (kind == 4) {
        char path[MAX_PATH]; int n;
        while (*body == ' ') body++;
        for (n = s_len(body); n && (body[n - 1] == ' ' || body[n - 1] == '\t'); n--) body[n - 1] = 0;
        if (!*body) return;
        s_cpy(path, g_gameDir, MAX_PATH); s_cat(path, body, MAX_PATH);
        if (!file_exists(path)) return;
        s_fmt(t, sizeof t, "Old file in the game folder: %s", s_base(body));
        s_fmt(d, sizeof d, "%s%s", body, msg ? " - " : " - left over from an older install, it may break other mods");
        if (msg) s_cat(d, msg, sizeof d);
        compat_add(CP_WARN, t, d);
        return;
    }
    if (kind == 3) {
        char *lt = body; while (*lt && *lt != '<') lt++;
        if (!*lt) { slog("compat: line %d: old: needs 'Name < version'", lineNo); return; }
        *lt++ = 0;
        cp_next(body, nm, sizeof nm, mv, sizeof mv);
        while (*lt == ' ') lt++;
        s_cpy(mv, lt, sizeof mv);
        for (i = s_len(mv); i && (mv[i - 1] == ' ' || mv[i - 1] == '\t'); i--) mv[i - 1] = 0;
        if (!nm[0] || !mv[0] || !cp_present(nm, have, sizeof have) || !have[0] || ver_cmp(have, mv) >= 0) return;
        s_fmt(t, sizeof t, "%s %s is old - update to %s or newer", nm, have, mv);
        compat_add(CP_WARN, t, msg ? msg : "An older version known to cause problems.");
        return;
    }
    {   /* conflict / needs: first name, then the others */
        char first[64], fv[32];
        p = cp_next(body, first, sizeof first, fv, sizeof fv);
        if (!p || !first[0] || !cp_present(first, have, sizeof have)) return;
        while ((p = cp_next(p, nm, sizeof nm, mv, sizeof mv)) != 0) {
            int here;
            if (!nm[0]) continue;
            here = cp_present(nm, have, sizeof have);
            if (kind == 1 && here) {
                s_fmt(t, sizeof t, "%s does not work with %s", first, nm);
                compat_add(CP_BAD, t, msg ? msg : "Listed in SLAM\\compat.txt. Remove one of them.");
            } else if (kind == 2 && (!here || (mv[0] && have[0] && ver_cmp(have, mv) < 0))) {
                s_fmt(t, sizeof t, here ? "%s needs a newer %s (%s or newer)" : "%s needs %s - not installed", first, nm, mv);
                compat_add(CP_BAD, t, msg ? msg : "Listed in SLAM\\compat.txt.");
            }
        }
    }
}
static void cp_rules_file(const char *name)
{
    char path[MAX_PATH], line[400]; u32 size = 0, i, n = 0; int no = 1; u8 *b;
    s_cpy(path, g_slamDir, MAX_PATH); s_cat(path, name, MAX_PATH);
    if (!(b = file_read(path, &size, 256u << 10))) return;
    for (i = 0; i <= size; i++) {
        char c = i < size ? (char)b[i] : '\n';
        if (c == '\r') continue;
        if (c == '\n') { line[n] = 0; if (no == 1 && (u8)line[0] == 0xEF && (u8)line[1] == 0xBB && (u8)line[2] == 0xBF) cp_rule(line + 3, no++); else cp_rule(line, no++); n = 0; }
        else if (n < sizeof(line) - 1) line[n++] = c;
    }
    VirtualFree(b, 0, MEM_RELEASE);
}
/* compat.txt comes with SLAM (updates replace it); compat_user.txt is yours (never shipped, never replaced) */
static void cp_check_rules(void) { cp_rules_file("compat.txt"); cp_rules_file("compat_user.txt"); }

/* right before the start-up list is drawn (device created; every mod is loaded and started) */
static void patches_verify(void);
static void compat_scan(void)
{
    static volatile LONG once;
    if (InterlockedExchange(&once, 1)) return;
    patches_verify();
    cp_check_twice();
    cp_check_declared();
    cp_check_rules();
}
