# Architecture decisions

## 2026-12-23

- Use sibling repos for native code and authored data. Keep private build dependencies and runtime output in BaronyDev. No submodule or dependency on a Git remote.
- Use the ordinary Play Game path. A single native file under runtime-fmod/data supersedes menu-based activation. The main launcher syncs the enabled manifest before startup. No source changes or runtime hooks are required.
- Keep automation, MSVC compatibility files, pinned dependency metadata and shortcut templates in the engine repository. Generate local output from [SETUP.md](SETUP.md) and leave licensed inputs on each developer’s computer.
- Keep the XP percentage experiment reversible with the manifest and -Vanilla. Do not change the engine's eligibility checks. The silent fallback uses its own runtime.
- Check ownership, reject local edits, and archive previously managed files outside runtime-fmod. Verify the source hash, game log and actual XP separately.
- Preserve numeric identity and existing save/network behavior. Defer Lua, new IDs and protocol changes. See [architecture](ARCHITECTURE.md).
