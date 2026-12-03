# SLAM changelog

## 1.2.0
For players:
- **SweetFX + ReShade/ENB pairs.** New `[Graphics] Wrappers=Auto` (default): `dxgi.dll` is only kept out when both
  files are ReShade/ENB (two ReShades crash the game). SweetFX, FXAA or anything else as `dxgi.dll` loads again, as
  without SLAM - no need to set `OneWrapper=0` any more. `Wrappers=Both` / `Wrappers=One` for the other choices; an
  old `OneWrapper=0` still means Both and is respected.
- **"Why does my setting go back?"** SLAM never rewrites a value (it only adds missing settings). `SLAM.log` now
  starts with which `SLAM.ini` was read and what was in it, and SLAM warns when: another `SLAM.ini` lies around (game
  folder, `scripts\`...), Windows keeps a hidden VirtualStore copy (game in Program Files - the usual cause), a
  section or setting is written twice, or the file is saved as Unicode.
- **Problems in plain words at start.** The mod list now also shows one line per problem SLAM can see: a mod missing
  what it needs, two mods that don't work together, the same mod twice, a mod file in two folders, leftovers from old
  installs, mods outside SLAM writing over SLAM mods' changes. Details in `SLAM.log` (`NOTICE`). The list stays 10 s
  when there is a problem and also shows with `Show=0` (`[Overlay] ShowProblems=0` = never). Checked once at start:
  no cost while playing.
- **`SLAM\compat.txt`**: a list of known problems anyone can extend (format in the file and in `README.md`).
- **Start-up time in plain numbers.** `SLAM.log` says how long each mod's own start took ("its start took 1850 ms",
  from 250 ms) and splits the total into the mods' start code vs SLAM + Windows loading the files, naming the slowest
  mod. SLAM's own wrapper check reads a `d3d9.dll`/`dxgi.dll` once in one pass (1.1.4: up to 12 passes over a
  5-60 MB ReShade/ENB file at every start).
- **Only real problems on screen.** Another program hooking the same function as a mod (Nahimic audio, Steam/Discord
  overlays, recorders...) and game data that changes after a mod wrote it are normal - they are noted in `SLAM.log`
  only, never shown as a problem.
- **Crash window: no guessing presented as fact.** "X was involved", "a spot X changed", "a game file is missing",
  "the graphics wrapper crashed" are only said with certainty when the crash really is in that code; otherwise the text
  says "may be involved (not proven)" and what to test. The wrapper headline only when the crash is inside the
  wrapper's own code; failed file opens alone no longer count as the cause.
- **Mods outside SLAM are no longer undone.** 1.1.4 put back an import slot another (non-SLAM) mod had changed, which
  silently switched that mod's hook off; it also could take its own hook out from under a hook another tool (Steam /
  Discord overlay, recorders) had put on top. 1.2.0 leaves them in place, names the module in `SLAM.log`, and never
  re-hooks over someone else's hook.

For mod makers (SDK 2, `SLAM_API_VERSION 2`; every API 1 mod and every plain .asi works as before):
- **Graphics service** `api->gfx_on`: device made / draw every frame (back buffer, after ReShade/ENB/SweetFX, all
  render states saved and restored) / before and after Reset. SLAM hooks Windows' d3d9 code, not the vtable, so mods
  that hook the device themselves still chain. Only installed while a mod uses it.
- **File service** `api->file_on`: see and redirect the files the game opens (chained, newest first).
- **Helpers**: `game_mode`, `team(0/1)` (validated home/away team record), `key_down` (only when the game window is in
  front), `notice` (your own line in the start-up list), `gfx_device`.
- **`api->d3d_on`**: told when the game makes Direct3D and its device (inside its own call, before it uses the device).
  Mods no longer need to start Direct3D / make a test device at start-up just to find addresses - that loaded the
  graphics driver early and cost 1-3 s of boot per mod.
- `SLAM_MOD_EX(name, version, author, needs, conflicts)`: SLAM tells players what is missing or clashes.
- New example `HudTemplate` (presentation / HUD mod) and a porting guide for raw .asi mods in `SDK.md`.

## 1.1.4
- **SweetFX, FXAA and any graphics wrapper as `dxgi.dll`.** SweetFX packs (the 2012 SMAA/FXAA injector) ship a
  `dxgi.dll` next to their `d3d9.dll`, and players copy both. NBA 2K14 is Direct3D 9 and never uses `dxgi.dll` -
  but Windows 10/11's `d3d9.dll` loads `dxgi.dll` while Direct3D starts, so that Direct3D 10/11 injector (or a
  second ReShade) ended up inside the game: crash or no game window. SLAM now keeps ANY known graphics wrapper
  named `dxgi.dll` out (ReShade, ENB, SweetFX/SMAA/FXAA injector) - also when the `d3d9.dll` is not a wrapper -
  by loading Windows' own `dxgi.dll` first. The game folder's `d3d9.dll` (ReShade / ENB / SweetFX / FXAA) works
  as without SLAM. Nothing is moved or deleted; DXVK and unknown files are left alone. `[Graphics] OneWrapper=0`
  = off.
- `SLAM.log` names what is in the game folder ("graphics: d3d9.dll in the game folder: SweetFX ...").
- **The mod list shows with SweetFX too.** With SweetFX's `d3d9.dll` the mod list at start did not appear. SLAM now
  draws it through every Present the game's devices use and through the swap chain's Present (once per frame; all
  SLAM Direct3D hooks are still removed after the list). `SLAM.log` says how far the list got ("overlay: Direct3D 9
  created", "overlay: device made ...", "overlay: mod list shown ...").
- Includes 1.1.2 (report with `[memory]`). Mods need no update.

## 1.1.2
- **The copied report has everything.** Crash reports now end with a `[memory]` block - what the `.dmp`
  holds, as text: the code bytes around the crash, the crashing thread's stack (up to 4 KB, zero runs
  folded), the memory at every register and at the first 24 data pointers on the stack - and one step
  further (what the pointers inside those point to), where every other thread is with its last calls,
  and every loaded module (base, size, date stamp, path). Players only press **Copy report** and paste;
  Discord turns a long paste into a `message.txt` by itself.
- The `.dmp` is still written. **Copy crash file (.zip)** (second button) copies one zip with the report,
  the dump and `SLAM.log` (paste it like a file), for when a mod author asks for the full dump. Old zips are
  cleaned up with the old reports (`[Crash] Keep`).
- Includes 1.1.1 (one graphics wrapper). Mods need no update.

## 1.1.1
- **Two graphics wrappers no longer crash the game.** A ReShade/ENB `d3d9.dll` plus a ReShade/ENB `dxgi.dll` in
  the game folder load as two ReShades on the same Direct3D device - the game crashed. When both are graphics
  wrappers, SLAM now loads Windows' own `dxgi.dll` at the game's start (before Direct3D starts), so the game
  folder's `dxgi.dll` is never loaded; `d3d9.dll` stays. Nothing is moved or deleted. `SLAM.log` names both files.
  A `d3d9.dll` that is an ASI loader or DXVK, or only one wrapper: unchanged.
  New setting `[Graphics] OneWrapper=1` (0 = load both, as before); added to an older `SLAM.ini` by itself.
- Mods need no update.

## 1.1.0
- **Better crash causes, shorter text.** The crash window now knows the NBA 2K14 crashes seen in real reports and
  says what to do in a line or two:
  - MyCareer post-game player table full (interview / recap), the game's file loader on a broken edited file,
    the cloth simulation (BodyHook bench cloth), broken `global.iff`, files saved with cut rows, a team without a
    point guard, a broken created-shoe file, a broken MyCareer save.
  - A game file that could not be opened (missing / renamed / locked) and then used empty - named in the headline.
  - Shot meter installed twice / with old loader files (root `CurvedShotMeter.asi`, `dinput8_next.dll`, the 3.5 MB
    `dinput8.dll`), graphics wrappers in the game folder (two ReShades = d3d9.dll + dxgi.dll), a plain .asi that needs
    a newer Visual C++ runtime.
  - Our mods that are older than the version that fixed a crash are named ("Also: update ...").
- Reports have two new `[facts]`: `files_failed` (game files that could not be opened) and `extra_dlls` (every
  non-Windows DLL/.asi with its size and folder). The crash window no longer counts SigExt's statistics lines,
  "crash guard" lines or BodyHook's "row list is NOT sorted" as problems.
- Mods need no update.

## 1.0.3
- **ReShade, ENB and other `d3d9.dll` wrappers:** SLAM no longer touches them. When a `d3d9.dll` that is not
  Windows' own is in the game folder, SLAM's mod list (overlay) hooks the Windows `d3d9.dll` underneath it, so the
  wrapper keeps working exactly as without SLAM. DXVK is hooked directly. `SLAM.log` says which one was used
  ("overlay: d3d9: ReShade in the game folder ..."). SLAM still installs as `dinput8.dll`. Mods need no update.

## 1.0.2
- **Plain `.asi` mods that need `InitializeASI`** (the Ultimate ASI Loader convention) now start under SLAM:
  SLAM calls it once, in load order, for each plain `.asi` it loaded itself - right after the game's first
  `DirectInput8Create` (game window and Direct3D exist then; that is when the shot meter's own `dinput8.dll` did
  it - calling it at start-up crashed the shot meter inside `d3d9.dll`). Example: `CurvedShotMeter.asi`
  came with its own `dinput8.dll` only to make that call - that `dinput8.dll` replaced SLAM, SLAM then started
  late and GotoShotExt's go-to shots never showed up. Now: keep SLAM's `dinput8.dll`, put `CurvedShotMeter.asi`
  (and its `CurvedShotMeter\` folder) in the game folder. `SLAM.log`: "started CurvedShotMeter.asi (plain .asi:
  InitializeASI called)". Mods need no update.

## 1.0.1
- **NBA 2K14 in Program Files:** the game isn't allowed to write into its own folder there, so Windows put
  `SLAM.log`, the mods' logs, ini and roster files into `%LOCALAPPDATA%\VirtualStore\` (and copies there hid
  the real files). At start, before any mod loads, SLAM now offers to fix it once: `SLAMCrash.exe /grant` runs
  with administrator rights, gives the Users group "Modify" on the NBA 2K14 folder and moves the VirtualStore
  files back (the newer copy wins; `SLAM\SLAM folder permission.log`). No / Cancel (= `[Folder] Ask=0`).
  Mods need no update.

## 1.0.0 — first release
- Loads mods (`.asi`) from `SLAM\<Mod>\`, `scripts\`, `plugins\`, `asi\` and the game folder,
  right before the game's own code starts. `[Mods] LoadFirst` / `Disabled` in `SLAM\SLAM.ini`.
- SLAM mods: version check (SLAM API 1), started in load order, `on_game_ready` once
  `nba2k14.exe` has unpacked itself.
- Shared hooks (several mods on one function, chained) and patches (same bytes shared, clashing
  bytes refused and reported with both mod names). Hook engine: MinHook.
- Mods' own DLLs are found in the mod's folder first; same-name DLL clashes reported.
- Plain `.asi` mods load too. A mod that came as `dinput8.dll` works as `dinput8_next.dll`.
- "SLAM not installed / too old" window from the mods themselves (SDK), game still starts.
- Crash reports for every crash: `SLAM\crash\*.log` + `.dmp`, crash window (`SLAMCrash.exe`)
  with the likely cause in plain words and who to send it to. Test key (default Ctrl+F11, any combination;
  `TestCloses=1` really closes the game).
- Mod list at the top left for 3 s when the game starts (text only; `[Overlay]` in `SLAM.ini`). After
  that SLAM removes its Direct3D hooks again. Everything else goes to `SLAM\SLAM.log`.
- Shared hooks on the game's imported functions (`api->hook_import`), e.g. `CreateFileA`, so mods that
  follow the same file calls (BodyHook, SigExt) chain instead of overwriting each other.
- Recognises the NBA 2K12 builds BodyHook supports (log, crash reports, game-ready detection).
- **File trail:** SLAM remembers every game file the game opens (`.iff .ros .fra .cmg .rda .bik .dat`):
  first/last time, which thread, how often. Crash reports list them newest first (the crashing
  thread's files marked) and in a `[files]` block. `[Crash] FileTrail=1` in `SLAM.ini` (0 = off).
  SLAM's link on `CreateFileA` is the innermost one, so mods that redirect file names still chain in
  front of it and the trail shows the file that was really opened.
- **The crash window checks the files:** edited with RED MC, or changed after the game was installed
  (newer than the date most of the game's `.iff` files have). Listed most recently changed first. A
  crash in the game's own code now names the most recently changed file as the first suspect.
- **The crash window reads every mod's log** (`SLAM\*.log`, `SLAM\<Mod>\*.log` written this session):
  problem lines (error, failed, warning, ...) of the last 3 minutes before the crash are shown with
  the cause; if nothing else points anywhere, the mod that logged the problem is named. The last
  lines of each log written in the last 10 minutes are added to the report.
- Probe / research builds of mods still installed are pointed out.
- The findings are added to the end of the report once (`[findings]` block), so mod authors get them.
