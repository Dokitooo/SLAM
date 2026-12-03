/* settings.inc - 1.2.0: SLAM.ini diagnostics for the log and the start-up list (compat.inc notices) */

/* ---- SLAM.ini diagnostics (after the log is open) ------------------------------------------------ */
static void cp_ini_dups(void)
{
    char sec[64] = "", keys[48][40], line[300], t[160], d[300]; int nk = 0, n = 0, no = 1, k;
    char secs[16][64]; int ns = 0;
    u32 size = 0, i; u8 *b = file_read(g_iniPath, &size, 256u << 10);
    if (!b) return;
    if (size >= 2 && ((b[0] == 0xFF && b[1] == 0xFE) || (b[0] == 0xFE && b[1] == 0xFF)))
        compat_add(CP_WARN, "SLAM.ini is saved as Unicode - settings ignored",
                   "Windows reads SLAM.ini as plain text. Open it in Notepad, File > Save As, Encoding: ANSI (or delete it: SLAM writes a fresh one).");
    for (i = 0; i <= size; i++) {
        char c = i < size ? (char)b[i] : '\n';
        if (c == '\r') continue;
        if (c != '\n') { if (n < (int)sizeof(line) - 1) line[n++] = c; continue; }
        line[n] = 0; n = 0; no++;
        {
            char *p = line; int L;
            if (no == 2 && (u8)p[0] == 0xEF && (u8)p[1] == 0xBB && (u8)p[2] == 0xBF) p += 3;    /* UTF-8 mark */
            while (*p == ' ' || *p == '\t') p++;
            if (!*p || *p == ';' || *p == '#') continue;
            if (*p == '[') {
                for (L = 1; p[L] && p[L] != ']'; L++) ;
                p[L] = 0; s_cpy(sec, p + 1, sizeof sec); nk = 0;
                for (k = 0; k < ns; k++) if (s_ieq(secs[k], sec)) break;
                if (k < ns) {
                    s_fmt(t, sizeof t, "SLAM.ini has [%s] twice", sec);
                    s_fmt(d, sizeof d, "Windows only reads the FIRST [%s] part of SLAM\\SLAM.ini - settings in the second one are ignored. "
                                       "Delete the second [%s] block (or delete SLAM.ini: SLAM writes a fresh one).", sec, sec);
                    compat_add(CP_WARN, t, d);
                } else if (ns < 16) s_cpy(secs[ns++], sec, 64);
                continue;
            }
            for (L = 0; p[L] && p[L] != '='; L++) ;
            if (!p[L]) continue;
            while (L && (p[L - 1] == ' ' || p[L - 1] == '\t')) L--;
            p[L] = 0;
            for (k = 0; k < nk; k++) if (s_ieq(keys[k], p)) break;
            if (k < nk) {
                s_fmt(t, sizeof t, "SLAM.ini has %s twice in [%s]", p, sec);
                s_fmt(d, sizeof d, "Only the FIRST %s= line in [%s] counts. Delete the other one.", p, sec);
                compat_add(CP_WARN, t, d);
            } else if (nk < 48) s_cpy(keys[nk++], p, 40);
        }
    }
    VirtualFree(b, 0, MEM_RELEASE);
}
static void config_report(void)
{
    static const char *const others[] = { "SLAM.ini", "scripts\\SLAM.ini", "plugins\\SLAM.ini", "SLAM\\SLAM\\SLAM.ini", "SLAM\\SLAM.ini.txt", 0 };
    char p[MAX_PATH], la[MAX_PATH], d[700]; int i;
    slog("settings: %s", g_iniPath);
    slog("settings: [Graphics] %s (mode %s)  [Overlay] Show=%d Seconds=%d ShowProblems=%d  [Mods] LoadFirst=%s Disabled=%s",
         g_cfgWrappersWhy, gx_mode_name(), g_ovShow, g_ovMs / 1000, g_ovProblems, g_cfgLoadFirst[0] ? g_cfgLoadFirst : "-",
         g_cfgDisabled[0] ? g_cfgDisabled : "-");
    cp_ini_dups();
    for (i = 0; others[i]; i++) {
        s_cpy(p, g_gameDir, MAX_PATH); s_cat(p, others[i], MAX_PATH);
        if (!file_exists(p)) continue;
        s_fmt(d, sizeof d, "%s is NOT read by SLAM. Change settings in SLAM\\SLAM.ini (next to SLAM.log).", p);
        compat_add(CP_WARN, s_ieq(others[i], "SLAM\\SLAM.ini.txt") ? "SLAM.ini.txt is not SLAM.ini (file name)" : "Another SLAM.ini is not used", d);
    }
    /* Windows' VirtualStore: a game in Program Files run without admin rights writes (and then reads) a hidden copy */
    if (GetEnvironmentVariableA("LOCALAPPDATA", la, MAX_PATH) && g_iniPath[1] == ':') {
        s_cpy(p, la, MAX_PATH); s_cat(p, "\\VirtualStore", MAX_PATH); s_cat(p, g_iniPath + 2, MAX_PATH);
        if (file_exists(p)) {
            s_fmt(d, sizeof d, "Windows keeps a hidden copy of SLAM.ini at %s and the game may use THAT one, so changes to SLAM\\SLAM.ini "
                               "seem to undo themselves. Edit that copy too, or move NBA 2K14 out of Program Files.", p);
            compat_add(CP_WARN, "SLAM.ini has a hidden Windows copy (VirtualStore)", d);
        }
    }
}

