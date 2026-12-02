---
name: unreal-fast-iteration
description: Use whenever an agent iterates on an Unreal Engine 5 C++ or Python game from a Windows shell — incremental UnrealBuildTool builds, editor -game launches without packaging, headless Python asset edits, automated screenshots and csvprofile perf captures, and Shipping packages only for player-facing handoff.
---

# Unreal fast iteration

Drive UE5 from the command line. The inner loop never packages. A Shipping package is the outer loop, used only when a person needs a standalone build to play.

## Project paths

Set these once per machine (environment variables or a local `paths.ps1` copied from `paths.example.ps1`). Do not hard-code them in the recipe below.

| Variable | Meaning |
|---|---|
| `UE_ROOT` | Engine root, e.g. `C:\Program Files\Epic Games\UE_5.8` |
| `UE_PROJECT` | Folder that contains the `.uproject` |
| `UE_UPROJECT` | Full path to `YourGame.uproject` |
| `UE_TARGET` | Editor target name, usually `YourGameEditor` |
| `UE_GAME_TARGET` | Game target name, usually `YourGame` |
| `UE_MAP` | Play map, e.g. `/Game/YourMap` |
| `UE_WORK` | Log/screenshot/results folder (outside `Binaries`/`Saved` is fine) |
| `UE_READY_TOKEN` | Log line that means the game is playable (optional) |

Example for the Xenia laptop slice (do not reuse on other projects):

```
UE_ROOT=C:\Program Files\Epic Games\UE_5.8
UE_PROJECT=C:\Users\Golf\engine-test\unreal\Xenia
UE_UPROJECT=C:\Users\Golf\engine-test\unreal\Xenia\Xenia.uproject
UE_TARGET=XeniaEditor
UE_GAME_TARGET=Xenia
UE_MAP=/Game/XeniaSlice
UE_WORK=C:\Users\Golf\engine-test\unreal
UE_READY_TOKEN=XeniaSliceReady
```

Xenia also has `-XeniaDemo` (scripted combat + mining) and `-XeniaLagTest` (100-sample input lag). Other games should pass their own `-ExecCmds` and ready token.

## Decide the loop

| Change | What to run | Do not |
|---|---|---|
| C++ function bodies, or any C++ with the editor closed | Incremental `Build.bat` for the **Editor** target, then `-game` | Package |
| New `UCLASS` / `UFUNCTION` / `UPROPERTY` / `USTRUCT` | Close the editor, kill leftover `LiveCodingConsole`, incremental UBT, then `-game` | Live Coding |
| Python / assets / level only | Headless `UnrealEditor-Cmd` script (optionally `-nullrhi`), then `-game` | UBT, package |
| Many tiny C++ body tweaks in one session | Optional: keep the editor open and trigger `LiveCoding.Compile` | UBT while the editor holds module locks |
| Player-facing handoff | `BuildCookRun` **Shipping** with incremental cook | Shipping every iteration |

Default for a shell agent: **editor closed**, incremental UBT, launch with `-game`. That avoids GPU editor sessions, file locks, and leftover Live Coding processes.

## Guards (every script)

Before any build, cook, editor, or game launch:

1. Abort if the user is gaming or streaming (process names `Fortnite` or `obs`).
2. Abort if `UnrealEditor`, `UnrealEditor-Cmd`, `AutomationTool`, `UnrealBuildTool`, `LiveCodingConsole`, or the game exe is already running — another worker may own the machine.
3. Do not kill those processes unless this skill started them.
4. After unzipping source, touch copied files so UBT does not skip them (`zip` preserves old mtimes).

Helper scripts next to this skill implement the guards: `Guard.ps1`, `Invoke-UbtIncremental.ps1`, `Invoke-EditorPython.ps1`, `Invoke-PlayGame.ps1`, `Invoke-Package.ps1`, `Import-Assets.py`.

## Inner loop

### 1. Incremental C++ (editor target)

```
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" $env:UE_TARGET Win64 Development "-Project=$env:UE_UPROJECT" -WaitMutex
```

UBT is incremental by default. Do not pass `-Clean` or delete `Intermediate`/`Binaries` unless the build is corrupt. Do not raise `-MaxParallelActions` on a 16 GB laptop: UE 5.8 already caps parallelism from available RAM (measured: 14 cores, limited to 10 actions at 1.5 GB each).

Build the **Editor** target (`YourGameEditor`), not the game target. `-game` uses editor binaries.

Success line: `Result: Succeeded`. Full UBT log: `%LOCALAPPDATA%\UnrealBuildTool\Log.txt`.

### 2. Headless Python (assets, materials, level)

Preferred flag (already used on Xenia):

```
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $env:UE_UPROJECT "-ExecutePythonScript=$Script" -unattended -nullrhi -nosplash -stdout -FullStdOutLogOutput
```

Equivalent commandlet form:

```
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $env:UE_UPROJECT -run=pythonscript "-script=$Script" -unattended -nullrhi -nosplash -stdout -FullStdOutLogOutput
```

Use `-nullrhi` for import/place/save work (no GPU). Drop `-nullrhi` if the script needs to render (screenshots, materials that require a shader compile preview).

Editor-cmd treats some asset warnings as a non-zero exit. Judge success by your script's own log token (Xenia uses `XSLICE DONE`) and `LogPython: Error`, not only `$LASTEXITCODE`.

### 3. Play without packaging (`-game`)

```
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" $env:UE_UPROJECT $env:UE_MAP -game -windowed -ResX=1600 -ResY=900 -WinX=0 -WinY=0 -log -nosplash -ExecCmds="r.VSync 0,t.MaxFPS 0,csvprofile start,stat unit"
```

Add game-specific flags after that (Xenia: `-XeniaDemo` or `-XeniaLagTest`). Logs go to `$UE_PROJECT\Saved\Logs`. CSV profiles go to `$UE_PROJECT\Saved\Profiling\CSV`.

This loads uncooked content through the derived data cache. No cook, no pak, no `BuildCookRun`.

`Invoke-PlayGame.ps1` waits for `UE_READY_TOKEN` (or a timeout), takes timed window screenshots, optionally runs until a duration, then closes the process it started and summarizes FPS / load / lag.

### 4. Screenshots and perf

- **Screenshots:** after the ready token, capture the window (GDI `CopyFromScreen` is proven). `HighResShot` works but often fires too early if put only in `-ExecCmds` at boot. Default shots to `$UE_WORK\shots`.
- **Perf:** `csvprofile start` via `-ExecCmds`, then parse the `FrameTime` column (skip the first ~120 frames). Report average FPS and 1% low.
- **Input lag:** use the game's own sampler when it exists (`-XeniaLagTest` writes `input_lag.json`). Do not require PresentMon (it needs admin).
- **`stat unit`:** useful on-screen during a manual play; for agents, prefer the CSV.

### Optional: Live Coding

Only when the editor is **already** open and the edit is a function body.

- Console command: `LiveCoding.Compile` (same as Ctrl+Alt+F11).
- From Python in-process: `unreal.SystemLibrary.execute_console_command(None, "LiveCoding.Compile")`.
- From a shell, a free HTTP bridge is optional (`kasaiarashi/ue-agent-tools` LiveCodingRemote, MIT, UE 5.4–5.8). Do not buy a Fab Live-Compile plugin.
- After the editor closes, **kill `LiveCodingConsole.exe`** if it is still running, or the next `Build.bat` fails with "Unable to build while Live Coding is active".

### Optional: Unreal / Blender MCP

Prefer bridges that use **built-in** Python Remote Execution (no C++ plugin to compile): enable *Python Editor Script Plugin*, then Project Settings → Python → *Enable Remote Execution*. Free options: `runreal/unreal-mcp` and `ATDev-Inc/uemcp`. `chongdashu/unreal-mcp` is also free (MIT) but needs its editor plugin built.

MCP is for a long-lived editor session (place actors, tweak Blueprints, viewport shots). It is not a substitute for UBT or `-game`, and it should not be left running on a shared gaming machine.

Blender MCP (e.g. `ahujasid/blender-mcp`) is useful to block out meshes, then export glTF/FBX and import with `Import-Assets.py` or a project script.

## Outer loop (Shipping handoff only)

Package when a person will play a standalone build, or when you must verify pak/iostore. Not for every code tweak.

```
& "$env:UE_ROOT\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project=$env:UE_UPROJECT -platform=Win64 -clientconfig=Shipping -noP4 -build -cook -stage -pak -iostore -archive "-archivedirectory=$Out" -map=$env:UE_MAP -unattended -utf8output -nocompileeditor -forcerecook=false
```

- **Development** packages are only for debugging a packaged bug. Inner-loop play uses `-game`.
- `-nocompileeditor` — the editor target was already built.
- `-forcerecook=false` — UE 5.8 incremental cook is **off** by default (`CookIncrementalDefaultIncremental=false`). Without this flag the cooker deletes `Saved\Cooked` and recooks everything. You can also set `[/Script/UnrealEd.CookerSettings] CookIncrementalDefaultIncremental=true` in `DefaultEditor.ini`.
- `-skipbuild` if the Shipping exe is already newer than source.
- `-iterate` is the older "legacy iterative cook" switch; on 5.8 prefer `-forcerecook=false` / incremental cook.
- Cook-on-the-fly (`-run=cook -cookonthefly`) is for deployed/console clients talking to a cook server. It is not faster than `-game` on a local Windows machine. Skip it.

Copy the Shipping output to the player's agreed folder and shortcut only after a successful package + a short automated play (`Invoke-PlayGame.ps1 -Packaged`).

## Asset pipeline

Free-first, no subscriptions:

- **Fab** — Quixel Megascans and other Epic-granted Fab content are free with a UE license. One-time Fab purchases only with the owner's yes.
- **Poly Haven** — CC0 HDRIs, textures, models.
- **Mixamo** — free character/anim FBX (account required).
- Author blockouts in Blender, export glTF or FBX.

Import from headless Python (`Import-Assets.py`): `unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(...)`, then save with `EditorAssetLibrary.save_directory`. Keep source files in a project-relative folder and re-import only what changed.

## Measured loop (Xenia UE 5.8.4, 13th-gen i7-13650HX, 16 GB, 2026-12-02 America/Denver)

From existing logs and `*.time.txt` files — no new builds were run to write this skill.

| Step | Measured | Notes |
|---|---|---|
| First editor compile (2026-11-28) | 75.6 s UBT (67 s UBA, 10 actions) | Cold `XeniaEditor` |
| Incremental `XeniaEditor` UBT | **1.14 s** | `UnrealBuildTool\Log.txt` at 1:24 AM MST |
| Headless `UnrealEditor-Cmd` + `BuildSlice.py` `-nullrhi` | **18.7 s** | 1:24:24–1:24:42 AM MST; engine init ~7 s, Python ~6 s, shutdown ~3 s |
| `BuildCookRun` Development (no incremental cook) | **103.1 s**, later **54.1 s** | Later run: build 1.5 s, full recook 16.5 s, stage/pak **33.7 s** |
| `BuildCookRun` Shipping (right after a Development package) | **50–53 s** | Build 26.5 s, full recook 16.0 s, stage/pak 33.7 s |
| Packaged load / FPS / lag (Development, 1920×1080, VSync off) | load 2.11 s median, 339 fps avg, 4.19 ms lag | `slice_results.json` |
| First-ever package (2026-11-28 lean test) | 146 s, then 90 s, lean 37.5 s | Older, smaller map |

Current habit of "UBT + Python + package + play" is about **1.5–3 minutes** before anyone can play, and **stage/pak (~34 s) plus a full recook (~16 s)** is most of a repeat package. Incremental UBT is already cheap.

## Proposed loop and expected speedup

**Inner (agent iterate):** touch sources → `Invoke-UbtIncremental.ps1` (~1–30 s; 1 s if no real C++ change) → optional `Invoke-EditorPython.ps1` (~20 s if assets/level changed) → `Invoke-PlayGame.ps1` (`-game`, shots + csvprofile, ~30 s for a short demo).

Expected: a typical C++-only tweak is playable in **~30–45 s** instead of **~1.5–3 min** (about **3–5×**), because the 50–103 s package disappears. Content-only: ~20 s Python + play, no UBT.

**Outer (player handoff):** `Invoke-Package.ps1 -Config Shipping` with `-forcerecook=false` (~50 s today; cook should drop once incremental cook sticks), then a packaged demo pass, then copy to the agreed play folder.

## Pitfalls

- **Never package to iterate.** `-game` is the playable inner-loop build.
- **Never UBT while the editor, a game, or Live Coding holds DLLs.** Close them; kill leftover `LiveCodingConsole`.
- **Live Coding cannot change reflection** (`UCLASS`, `UPROPERTY`, `UFUNCTION`, `USTRUCT`, header layout). Full UBT, editor closed.
- **Zip mtimes** — always touch copied files after extract.
- **One Unreal job at a time.** `-WaitMutex` helps UBT, but still abort if another editor/cook/game is running.
- **16 GB RAM** — leave UBT's parallel cap alone; do not cook or package during GPU-heavy user work.
- **`-nullrhi`** is not for play or on-screen shots.
- **UE 5.8 cooks are full recooks** until you pass `-forcerecook=false` or flip `CookIncrementalDefaultIncremental`.
- **`UnrealEditor-Cmd` exit codes** can be non-zero on harmless warnings. Key off script log tokens.
- **Default maps** can differ from the play map (Xenia editor startup map is not `XeniaSlice`). Always pass `UE_MAP` to `-game` and to `BuildCookRun -map=`.
- **Do not change** the user's gaming profiles, GPU settings, Fortnite, or OBS.
- Stay off any display or port the project marked as reserved.
