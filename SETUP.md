# Set up Barony on Windows

Use this guide for the Windows x64 development game and its sibling content checkout. The tested baseline is Barony v5.0.2 (engine base `962a5ce3`, Steam app 371970, build 22630456). Get both repositories from the project owner at matching revisions. The steps below run from their **parent directory** in 64-bit Windows PowerShell 5.1.

## 1. Prepare your machine

- Use Windows 10 or 11 x64 with Git for Windows, `curl.exe`, `tar.exe` and `robocopy.exe`. If Git is missing, run `winget.exe install --id Git.Git --exact --source winget` and reopen PowerShell. Confirm access to both project repositories through your own Git account.
- Install [Barony from Steam](https://store.steampowered.com/app/371970/Barony/) using your own purchase. Let Steam finish downloading. Check game version 5.0.2 for the verified setup. A different build needs a compatibility check. Close the game before setup. The scripts only read the purchased installation.
- For audio, sign in to [FMOD downloads](https://www.fmod.com/download) and install **FMOD Studio API for Windows 2.02.14**. Select the programmer API package. The Studio authoring application alone lacks the required Core SDK. Keep the SDK outside both clones. If unavailable, see the silent profile below.
- Use Visual Studio **2026** with [Desktop development with C++](https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-community?view=vs-2026), MSVC x64/x86 tools, C++ CMake tools for Windows and a Windows 10 or 11 SDK. Install manually or add `-InstallTools` to setup to request Community via WinGet if VS 2026 is absent. Review installer prompts. If VS is already installed, use Visual Studio Installer → Modify for missing components. Restart Windows if requested, then rerun setup.
- The reference machine uses Community 2026, MSVC 14.52, MSBuild 18, SDK 10.0.26100.0 and bundled CMake 4.3.1. The scripts locate these through `vswhere` and require the [Visual Studio 18 2026 generator](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2018%202026.html). No global CMake installation or developer command prompt is needed.

## 2. Clone both repositories together

Choose a short writable local path outside the Steam library. Keep these folder names. Paths with spaces work. Skip the clone commands for existing checkouts.

```powershell
$workspace = Join-Path $HOME 'Dev'
New-Item -ItemType Directory -Force -Path $workspace | Out-Null
Set-Location -LiteralPath $workspace
git clone https://github.com/izimar/Barony.git Barony
git clone https://github.com/izimar/Barony-Content.git Barony-Content
```

```text
<workspace>\
  Barony\           Engine, setup, build, launch and content tools
  Barony-Content\   Authored JSON and project documentation
  BaronyDev\        Created locally by setup. Keep this outside Git.
```

## 3. Build and start

With the prerequisites installed, run this once. Append `-InstallTools` to request the optional VS installation. Omit `-Launch` to prepare the runtime without opening a window.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Setup.ps1 -Launch
```

These commands use a process-only execution policy. Review the scripts before running them. Setup checks the content package, toolchain, game and SDK, downloads and verifies dependencies, configures and builds x64 Release, fills missing runtime files, installs launch shortcuts and prepares the selected profile. Existing differing shortcuts are preserved with a warning. Compare those files against `Barony\scripts\windows\entrypoints` before using them. Keep your own work separate from generated folders.

**If paths differ**, setup searches the registry, Steam's `libraryfolders.vdf` and `appmanifest_371970.acf`. FMOD discovery checks Program Files (x86) and Program Files. To override either, pass just that parameter or use both as below. Replace the sample paths with your own.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Setup.ps1 -SteamPath 'D:\My Games\steamapps\common\Barony' -FmodRoot 'E:\Tools\FMOD Studio API Windows'
```

`-SteamPath` is the directory containing `barony.exe`. `-FmodRoot` contains `api\core\inc\fmod.hpp`, `api\core\lib\x64\fmod_vc.lib` and `api\core\lib\x64\fmod.dll`. Setup verifies the headers, SDK version and x64 binaries. Successful explicit overrides are saved in `BaronyDev\setup.local.json`. Precedence is command argument, environment variable (`BARONY_STEAM_PATH` or `FMOD_DIR`), local settings, then discovery. Update stale overrides after moving installations. A direct Build or Sync override is temporary.

**If FMOD is unavailable**, run the following instead. This builds `BaronyDev\build` and prepares the separate `BaronyDev\runtime` without FMOD or the XP deployment. To add the audio profile later, install the SDK and rerun normal setup. Avoid rebuilding an existing fallback you want to preserve. Never build both profiles simultaneously because CMake regenerates `Barony\src\Config.hpp`.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Setup.ps1 -Fallback -Launch
```

## 4. Check the installation

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Test-Setup.ps1 -Prepared
```

Add `-Fallback` for the silent profile. Without `-Prepared` this is a prerequisite check plus a disposable deployment test, useful before setup. With it, the test also checks shortcuts, the executable, DLLs, sample assets and the active FMOD content file against its source. Run it after a normal setup or normal launch. A `-Vanilla` run deliberately removes that file.

Wait for the menu. The launcher checks for `running main loop.` and, for audio, FMOD output devices and a selected device in `BaronyDev\runtime-fmod\log.txt`. Listen for music and sound effects. Choose **Play Game**, create a disposable character and start a new solo run. With the manifest enabled, verify the actual data read from the parent directory.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Test-Content.ps1 -Log .\BaronyDev\runtime-fmod\log.txt
```

Look for a successful read of `.//data/gameplaymodifiers.json` and a matching source hash. Reaching the menu alone does not verify content. Review [project status](PROJECT_STATUS.md) for tested behavior and remaining manual checks.

## Everyday workflow

Close the development game before rebuilding, deploying or syncing. Run one command at a time from the parent directory.

```powershell
# Launch with current content, using the most recent FMOD build
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\BaronyDev\Launch.ps1
# Rebuild the engine, deploy and launch
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\BaronyDev\Launch.ps1 -Build
# Compile only
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\BaronyDev\Build.ps1
# Check authored data and exercise reversible deployment in a temporary folder
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Validate-Content.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Test-Content.ps1
# Deploy without starting the game
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Deploy-Content.ps1
# Compare base XP in the same FMOD runtime
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\BaronyDev\Launch.ps1 -Vanilla
# Launch an already prepared silent fallback
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\BaronyDev\Launch.ps1 -Fallback
```

### Magic Mapping scrolls

The rebuilt engine reads optional `scroll_magic_mapping_base_radius` and `scroll_magic_mapping_radius_per_beatitude` integers (0 through 46340). Defaults are 16 and 8 tiles. A zero base reveals the entire floor for uncursed and blessed scrolls. Curses and the spell are unchanged.

Build the FMOD engine once with `Launch-Content.ps1 -Build` from the engine scripts directory. Later JSON edits need only a relaunch. Remove both optional keys to restore the vanilla scroll radius while retaining XP settings. Use a fresh character to compare with `-Vanilla`.

### Edit and undo XP changes

1. Edit the integer `global_xp_award_percent` in `Barony-Content\game\data\gameplaymodifiers.json`. Preserve `"version": 1` and use UTF-8 without BOM. The development baseline uses **100** for normal XP (1×). For a temporary double-XP test, use `200`, then restore `100` and relaunch. Check the file or validator output for the active percentage.
2. Run the validator, then launch normally. The launcher reads `Barony-Content\content.json` and deploys only the approved file into `BaronyDev\runtime-fmod\data`. Choose **Play Game**. No Mods menu, C++ compilation or live reload is involved. A direct executable launch uses the last deployment.
3. For one comparison use `-Vanilla`. To disable across launches set `"enabled": false` in the manifest. To remove now, run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\Deploy-Content.ps1 -Remove`. The next normal launch follows the manifest.
4. The file marks runs customized and disables achievements even at 100. Both FMOD modes share saves. Removing it cannot reverse awarded XP. For gameplay verification compare equivalent encounters on fresh characters and account for level-ups, rounding and XP sharing.

## What setup downloads and generates

[dependencies.json](scripts/windows/dependencies.json) pins six archives and nine individual headers with SHA-256 hashes. Setup downloads SDL2 2.32.10, SDL2_image 2.8.8, SDL2_net 2.2.0, SDL2_ttf 2.24.0, GLEW 2.2.0, RapidJSON, dirent, Khronos headers, PhysFS 3.0.2, libpng 1.6.44 and zlib 1.3.1 headers. MSVC `dumpbin` and `lib` generate x64 import libraries from your own PhysFS, libpng and zlib DLL exports. The Steam executable is never copied into the development game.

- `BaronyDev\downloads` holds the verified cache. Preload it with `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Barony\scripts\windows\Install-Dependencies.ps1 -DownloadOnly`. Then `Setup.ps1 -Offline` uses local packages. Offline mode still requires installed tools, game data and the selected SDK. A cache mismatch stops installation. Move the reported file aside and retry online after checking the source.
- `BaronyDev\deps` holds assembled headers, libraries and SDL binaries. `build-fmod\Release` receives the executable and matching FMOD DLL. `build-fmod.log` records compilation output. `runtime-fmod` contains selected purchased assets, DLLs and separate development saves, settings and logs. `content-staging` holds receipts and rollback copies.
- Setup syncs missing assets. After a compatible Steam update, back up any local asset edits, then use `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\BaronyDev\Sync.ps1` to refresh selected files. This can replace local asset edits and leaves stale files in place. It excludes saves, mods and the managed XP file. Rerun setup if DLL exports changed. Check compatibility first if Steam updated to another game version.
- The profile disables Steamworks, Epic Online Services, PlayFab, Opus, Theora, CURL, OpenAL and the editor. See [known issues](KNOWN_ISSUES.md) for remaining differences.

### Optional Steamworks multiplayer build

Close Barony first. This profile uses the FMOD prerequisites above, Steamworks SDK 1.65
and Native File Dialog release_116. Build NFD from nfd_common.c and nfd_win.cpp
as an x64 Release static library with /MT. Place nfd.lib in BaronyDev/deps/lib
and nfd.h in BaronyDev/deps/include. Keep the SDK outside both repositories.
From the engine checkout, adjust the SDK folder as needed.

```powershell
.\scripts\Build.ps1 -SteamworksSdk ..\BaronyDev\steam165\sdk
.\scripts\Sync.ps1 -Steamworks
Push-Location ..\BaronyDev\runtime-steam
try { Start-Process .\barony.exe -WorkingDirectory $PWD.Path } finally { Pop-Location }
```

Sync refreshes the executable, DLLs, Steam app ID and selected purchased assets.
Keep Steam running. This profile does not deploy gameplay modifiers. Steam account
statistics and achievements can still be shared with the purchased game.

## Troubleshooting and boundaries

- For an incomplete VS workload, use the installer to add C++, CMake and SDK components. Run builds under the desktop user if a restricted environment blocks MSBuild FileTracker. If a checkout moved or CMake cached a different toolchain, preserve the old build folder under a different name and rerun setup.
- If startup fails, inspect `log.txt` and `log.previous.txt` in the selected runtime. Check that an audio output device is available. Always use the development launcher and its own working directory.
- If deployment detects an unmanaged file or local edits, preserve that file and inspect `BaronyDev\content-staging\runtime-fmod-gameplaymodifiers.sha256` and the latest `game-*` backup. Never overwrite unknown data to bypass the check.
- Keep the purchased installation, SDKs, generated data, credentials, local settings, logs and builds outside Git. Never force-add ignored paths. Inspect both working trees before sharing. Only reviewed sources and authored inputs belong in the repositories.
