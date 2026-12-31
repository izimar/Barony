# Architecture decisions

## 2026-12-30 · Native rooms drawn by a kit

Schema 15 and engine API 13 let a floor kit replace the map of a secret exit, shop or treasure room with a piece of its own. The generator still decides whether the room appears and fills it, so its odds and later balance changes apply. Side pieces can come from a weighted mix, and neighbors that face the same way can be joined.

## 2026-12-29 · Floors assembled from pieces

Schema 14 and engine API 12 add floor kits. A definition under `dungeons` whose id matches a level set makes the engine assemble that floor from separate piece maps at run time. The kit supplies the walls and scenery. Monsters, loot, trap odds, shops, secret exits and treasure rooms stay with the native generator, so later balance changes and host settings still apply. A kit only filters where a native trap may stand and adds its scenery. Layouts draw from the shared map seed, so all peers build the same floor. Level sets without a kit are untouched.

## 2026-12-26 · Content paths and ownership

Schema 5 and engine API 3 separate the three native ability settings from character loadouts. Preserve numeric IDs and simulation behavior. Use stable category/id references or exact package-relative paths. The engine opens runtime files through PhysFS. Team checks compare the native inventory with the validator and the staged package. Patch JSON may supply data to an explicit consumer. Automatic database merging remains unsupported. Lobby protocol 2 already checks the resulting package digest.

## 2026-12-29 · Modifiers instead of per-peer stat math

Schema 7 and engine API 5 move conditional bonuses into source-keyed modifiers that host scripts set and clients receive as totals. Each peer previously computed the Captain auras itself.

## 2026-12-29 · One Lua state and event subscriptions

Schema 6 and engine API 4 replace bindings and returned effect tables with `on(...)` handlers that run on the host, following the scripting design in the content repository. This supersedes the fresh state per call described below.

## 2026-12-26 · Content discovery and Lua

Schema 4 and engine API 2 replace the fixed file list with discovery under definitions, lua and game. Use stable category and ID keys. Bind Lua explicitly to class initialization, ration buffs and Rally. Restrict scripts to a fresh state, bounded execution, value copies and validated results. Lobby protocol 2 includes the runtime inventory in the compatibility check. Numeric game and save IDs stay unchanged.

## 2026-12-26 · Shared team workflow

Use clean stable clones, feature worktrees and separate local runtime data. The engine owns the launcher, compiled class registrations and native tests. The private package owns configuration and editor schemas. Schema 3 replaces the single-file deployment with a validated PhysFS mount. The engine reads a snapshot at startup. The original assets apply all year. Lobby protocol 1 separates team games from stock and checks the package digest before accepting a player. See [TEAM.md](TEAM.md).

The earlier entries record the design at those dates.

## 2026-12-23

- Use sibling repos for native code and authored data. Keep private build dependencies and runtime output in BaronyDev. No submodule or dependency on a Git remote.
- Use the ordinary Play Game path. A single native file under runtime-fmod/data supersedes menu-based activation. The main launcher syncs the enabled manifest before startup. No source changes or runtime hooks are required.
- Keep automation, MSVC compatibility files, pinned dependency metadata and shortcut templates in the engine repository. Generate local output from [SETUP.md](SETUP.md) and leave licensed inputs on each developer’s computer.
- Keep the XP percentage experiment reversible with the manifest and -Vanilla. Do not change the engine's eligibility checks. The silent fallback uses its own runtime.
- Check ownership, reject local edits, and archive previously managed files outside runtime-fmod. Verify the source hash, game log and actual XP separately.
- Preserve numeric identity and existing save/network behavior. Defer Lua, new IDs and protocol changes. See [architecture](ARCHITECTURE.md).
