# Barony on Windows

Before implementing any gameplay change, read the sibling
`../Barony-Content/CAPABILITIES.md`. Check both the engine consumer and the
deployment rules against the current source. Whenever a loader, gameplay
system, schema, build or tool changes what content can do, update the
affected entries in that reference as part of the same work. Record source
locations and distinguish tested behavior from source inspection.

Start with [SETUP.md](SETUP.md) for onboarding, then [status](PROJECT_STATUS.md),
[architecture](ARCHITECTURE.md), [decisions](DECISIONS.md), [roadmap](ROADMAP.md),
[changes](CHANGELOG.md) and [known issues](KNOWN_ISSUES.md). Read
INSTALL.md, CONTRIBUTING.md and CMakeLists.txt before changing build logic.
The tested engine base is `962a5ce3` on master, forked from TurningWheel/Barony.
The verified Steam data is v5.0.2, app 371970.

## Repository boundaries

- This checkout owns the C++ engine and **all** Windows automation in `scripts`.
  The sibling `Barony-Content` owns authored JSON. Read its AGENTS.md before editing.
- `BaronyDev` is a local sibling. Never commit dependency caches, SDKs, purchased
  files, DLLs, logs, settings, credentials, receipts or saves. Keep Steam read-only.
  Inspect Git status, untracked files and staged diffs in both checkouts.
  Never force-add ignored files. Obtain explicit approval before committing or pushing.
- Preserve the working FMOD build and separate silent fallback. Test setup changes in
  a disposable sibling layout. No new gameplay, protocol, Lua or loader changes
  without direction.

## Commands from the Barony checkout

Use 64-bit Windows PowerShell as the desktop user. Close the game before deployment.
Run setup once on a new checkout. Review the options and manual prerequisites first.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Setup.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Test-Setup.ps1 -Prepared
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Build.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Validate-Content.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Test-Content.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\Launch-Content.ps1
```

`Launch-Content.ps1 -Build` compiles first. `-Vanilla` removes the managed
modifier for a comparison. `-Fallback` launches the already prepared silent
profile. Run `Sync.ps1 -MissingOnly` to fill missing assets. A plain Sync
refreshes selected purchased files and can overwrite local asset edits.
Build, Launch and Sync in BaronyDev are shortcuts from `scripts/windows/entrypoints`.
Edit the repository sources. Setup preserves differing local shortcuts.

## Toolchain and runtime

- `scripts/windows/Common.ps1` resolves sibling paths, discovers VS 2026 via vswhere,
  validates MSVC x64, CMake and a Windows SDK, and finds Steam libraries and FMOD.
  Setup saves explicitly supplied paths in `BaronyDev/setup.local.json`. Keep
  usernames, installation paths and drive letters out of automation.
- `scripts/windows/dependencies.json` lists the checksummed public inputs.
  `Install-Dependencies.ps1` verifies downloads and builds local import libraries
  from the purchased DLL exports. Review URLs, versions, hashes and exports when updating.
- `scripts/windows/windows.cmake` applies C++17, /bigobj, forced inclusion of
  compat.hpp and MSVC link fixes. The header undefines GetObject for RapidJSON.
  CMake generates ignored `src/Config.hpp` from its template. Never edit it or
  build both profiles concurrently. See `BaronyDev/build-fmod.log` for build output.
- The normal build verifies FMOD Studio API Windows 2.02.14 and stages the x64
  Core DLL. Launch copies it and the Release executable into `runtime-fmod`.
  Startup checks the main loop and FMOD output device in `log.txt`. Listen separately.
  Steamworks, EOS, PlayFab, Opus, CURL, Theora, OpenAL and the editor are disabled.
  `build` and `runtime` are the separate silent profile. Historical local backups
  are archival only.

## Content and source map

The default launcher validates and applies the enabled manifest on every launch.
Only `game/data/gameplaymodifiers.json` is supported. Read XP and optional scroll radius settings
from the source file. Its unit is percent. Use **Play Game** and a new character.
There is no mod selection or automatic live reload. Build once for scroll support.
Verify with `Test-Content.ps1 -Log ..\BaronyDev\runtime-fmod\log.txt` after starting
a fresh run. Actual XP awards need a separate gameplay check.

`Deploy-Content.ps1 -Remove` removes the managed file. Set `enabled` to false in
the manifest to keep it disabled. Normal and vanilla launches share FMOD saves.
The modifier marks a customized run and disables achievements even at 100.
Preserve local edits and inspect the receipt and backups in `content-staging`
if deployment refuses to replace a file.

`src` contains simulation, entities, monsters and networking. `src/engine` contains
services including audio, `src/magic` spells, and `src/ui` and `src/interface`
the menus and in-game interfaces. `cmake/Modules` handles dependency discovery.
