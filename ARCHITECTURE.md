# Barony engine and external content

## Ownership and execution

See [TEAM.md](TEAM.md) for worktrees and [SETUP.md](SETUP.md) for prerequisites. The generated sibling runtime contains private SDK dependencies, licensed asset copies, builds and saves. Keep the Steam installation read-only.

1. [Launch-Content.ps1](scripts/Launch-Content.ps1) validates the selected package, removes only receipt-managed legacy files and passes the root and digest to the child process. The disabled and vanilla modes omit those variables.
2. [ContentManager.cpp](src/content/ContentManager.cpp) mounts the source under /content and reads schema 17, engine API 16, the native customization marker, all version 1 definitions and all Lua source. It rejects malformed packages before publishing a complete snapshot and mounts game/ at the virtual root. Added classes get their numbers from ids.lock.json through [Registry.hpp](src/content/Registry.hpp). Definitions with a `kit` become [floor kits](FLOOR_KITS.md). No directory-order IDs or arbitrary script loading.
3. [GameplayCustomManager](src/mod_tools.hpp) uses the snapshot for the mounted package. The class preview, starting items, skills and abilities use that configuration. Third-party overrides still use the native loose-file reader. Mod cleanup preserves the two base package paths. A restart is required after changes.
4. [files.cpp](src/files.cpp) selects the original assets year-round. The FMOD development profile uses Play Game. A separate silent profile is available. Only the launcher supplies team content by default.

## Loading and override behavior

[init.cpp](src/init.cpp#L64) mounts the team package, the data path and the output directory. The Windows working directory determines local state. [MainMenu.cpp](src/ui/MainMenu.cpp#L28638) enumerates local folders and mounts selected mods. [Mods::mountAllExistingPaths](src/mod_tools.cpp#L11514) prepends paths in list order, so the last distinct successful mount wins shared paths. See the [PhysFS API](https://icculus.org/physfs/docs/html/physfs_8h.html). Using Play Modded Game separately could mask the native content.

The separate [Start Modded Game](src/ui/MainMenu.cpp#L28465) invokes [Mods::loadMods](src/mod_tools.cpp#L11813), which reloads resources and calls [initGameDatafiles(true)](src/init_game.cpp#L57). That function coordinates items, spells, UI, scripts, shops, hotbars, monster metadata, lighting, localization, appraisal and compendium data. Some paths resolve via PHYSFS_getRealDir and then use ordinary file I/O. Prefer loose directories and preserve relative paths. Never assume archive support, automatic activation or live reload.

Many loaders use RapidJSON directly. [json.cpp](src/json.cpp) implements structured FileHelper serialization with version-aware properties. Some loaders, such as [item localization](src/mod_tools.cpp#L1490), read base data first. Others replace a complete file. There is no general JSON merge. For full databases, plan a local tool to apply authored deltas to the user's own compatible base file, preserving order and IDs. Keep generated databases outside Git. The item loader reads under 600,000 bytes. The custom monster, curve and gameplay modifier readers have 65,536-byte buffers. Reject oversized inputs before parsing and review each loader individually.

## Gameplay modifiers

The team package reads the optional Magic Mapping scroll radii from definitions/items/scrolls/scroll_magicmapping.json. It supplies no XP override. [GameplayCustomManager](src/mod_tools.hpp) tracks the native loose-file XP path separately so [XP awards](src/entity.cpp) still use normal challenge rules for team content. Existing third-party modifiers retain the upstream XP behavior.

The package mount makes files addressable. Only registered consumers give a file gameplay meaning. The launcher, package exporter and lobby digest use the same sorted inventory of content.json, definitions, lua, patches and approved native game paths. The engine retains each package-relative path in `Package::files`. The native probe opens every file and checks the list against the launcher. Tests exercise each runtime subdirectory in an isolated copy. The native reader indexes each definition by category/id. Optional subfolders are organizational. Lua receives referenced data by value. A new definition type needs a reader and a connection to an engine system. Unregistered folders are not a supported way to change game behavior.

## Gameplay migration map

| Area | Existing entry points | Next feasible extension, pending approval |
|---|---|---|
| Classes | [initClassStats and initClass](src/charclass.cpp), descriptions and hotbars in data/. [PlayerCharacterClassManager](src/charclass.hpp) is dormant. Its proficiency read path needs review. | Captain and Cook use validated definitions. Adding another ID still requires native registration. |
| Races | Descriptions are external. Traits, restrictions and transformations span [actplayer.cpp](src/actplayer.cpp), charclass.cpp and entity.cpp. | Extract modifiers and abilities while retaining entitlement checks. |
| Equipment | [items/items.json loader](src/mod_tools.cpp#L886) reads weight, value, levels, categories, slots, images and attributes. Item order must match item_id. [Weapon attack](src/items.cpp#L4601) and [armor AC](src/items.cpp#L5517) still branch on types. | Verify combat outcomes separately from tooltips. Extract base values for existing items first. |
| Spells | [setupSpells](src/magic/setupSpells.cpp#L3436) applies expanded JSON parameters only to registered spells. Execution remains native. | Compose validated reusable effects after parity tests. |
| Enemies | [MonsterStatCustomManager and MonsterCurveCustomManager](src/mod_tools.hpp#L1087) support variants, stats, inventory, followers, weighted spawns and depth filters. monster_data.json mainly maps icons and models. | Reuse variants first. Keep core AI in actmonster.cpp and monster-specific source files until profiles are needed. |
| Loot | shop_consumables.json, inventories and item properties participate. [itemLevelCurve](src/items.cpp#L627) and special drops contain native rules. | Add weighted tables for one source at a time, rolled by the host. |
| Progression | XP follows the base game. [classStatGrowth](src/monster.hpp#L566) feeds [level-up selection](src/entity.cpp#L26207). | Move growth weights and curves into validated tables. |
| Dungeons | [Map loading](src/files.cpp#L3742) uses maps/levels.txt, secretlevels.txt and .lmp files. [generateDungeon](src/maps.cpp#L1204) combines seeds, rooms, traps and floor settings. | Keep generation code, expose additional region and room rules. |
| Balance | Gameplay modifiers cover XP, sharing, gold, movement, encumbrance and some floor rules. | Trace each field to its consumer. A parsed field alone does not establish a gameplay effect. |

## Scripting boundary

[ScriptTextParser](src/mod_tools.cpp#L7528) scans data/scripts and one folder below it for JSON entries including signs, dialogue and scripts. [TextSourceScript](src/actgeneral.cpp#L2950) implements event tags such as @triggerif, @setvar and @seteffect. Map text can reference external keys with a dollar prefix. [Console commands](src/interface/consolecommand.cpp#L4008) include /loaditems and /loadscripts. Availability and safe state transitions need testing. Prefer restarting.

[Abilities.cpp](src/content/Abilities.cpp) uses [Lua 5.4.9](LUA-LICENSE.md), pinned in [CMake](cmake/lua/CMakeLists.txt) and the Windows download lock. The native probe builds the same sources. A fresh state loads text chunks without standard libraries. Each invocation uses a 512 KiB allocation cap, a 20,000 instruction hook and a protected call. Treat scripts as trusted team code. Syntax checks cover every script. Binding preflight evaluates sample contexts. An error during play discards that event’s changes and logs the script.


[Scripts.cpp](src/content/Scripts.cpp) keeps one sandboxed Lua 5.4 state per run. Every script under `lua/` runs once to register `on(event, filter, handler)`; registration is then closed. [GameScripts.cpp](src/content/GameScripts.cpp) is the game's side: it discards the state when a run starts or loads, supplies unit access and fires events on the host or in solo play only. Mounting loads the scripts into a throwaway state, so a broken file rejects the package. A handler that fails during play is logged and disabled until the next run.

| Event | Engine call site | Script can change |
|---|---|---|
| `update` | Every 5 ticks for each living player, from the [game loop](src/game.cpp) | Modifiers, HP and MP |
| `run_start` | New run in [menu.cpp](src/menu.cpp) and assist shrine class change in [actgeneral.cpp](src/actgeneral.cpp), after `initClass` | Unit HP and MP; clients receive them with the regular player stat update |
| `before_consume` | [Flavored ration buffs](src/item_usage_funcs.cpp) | `minutes`, `strength` |
| `spell_cast` | [plantRally](src/entity.cpp) | Unit HP and MP |

The loader recognizes settings for `rally`, `commanding_presence` and `double_strength`. Scripts apply them; the engine also reads the Rally and presence values it has to draw or describe. Any other file in `definitions/abilities/` is rejected.

## Modifiers

[Modifiers.hpp](src/content/Modifiers.hpp) holds source-keyed AC and attribute bonuses on each `Stat`, read by `AC` and the `statGet` functions without calling Lua. Only the host sets them. It sends each player's totals to clients in the `MODS` packet (a version byte, the player, then seven 16-bit totals) when they change and once a second while nonzero. Monster modifiers are not sent because clients do not show follower stats. Modifiers are not saved; scripts set them again.

## Class definitions

Each `definitions/classes/<id>.json` adds a class in one of the slots 26 to 39: menu text and icon, HP, MP, attributes, skills, starting items and spells, level-up growth and cooking costs. Nothing in C++ names an added class. `NUMCLASSES` includes the empty slots, so code must check `Overhaul::classExists`. Without a package there are no added classes, and a save of a missing class is refused. Cooking costs are read by the client that cooks. Rally itself stays compiled; a class starts with it by listing `spell_rally`.

## Networking, versions and saves

[The lobby check](src/content/LobbyCompatibility.hpp) adds a team suffix to the join version, followed at byte 69 by protocol 6 and a 64-character SHA-256 value. This changes only lobby compatibility. The display and save versions remain v5.0.2. Stock games cannot join team lobbies in either profile. [net.cpp](src/net.cpp) checks the request before assigning a player slot.

[Validate-Content.ps1](scripts/Validate-Content.ps1) computes SHA-256 twice, before and after validation, over a path-ordered listing of hashes for the entire runtime inventory. LF and CRLF normalize identically for text. Binary assets retain their bytes. Other byte changes can require a matching package even when values are equivalent. No package uses the all-zero digest. The check establishes compatibility only. Other mods, executable and Steam data are outside its scope.

Keep numeric IDs stable. Cook and Captain extend the original 26 classes at 26 and 27. Rally uses spell ID 225. Recheck packet widths, arrays and save fields for new IDs. Test direct-IP and platform lobbies and saved games before distributing. No automatic content distribution or save migration is implemented.


## Enemy definitions

A creature that is a stock species with its own numbers, gear and looks is an enemy definition, `definitions/enemies/**/<id>.json`, read by `src/content/ContentManager.cpp` and applied by `src/content/Enemies.cpp`. The host picks the variant when the monster initializes and repeats it to clients, which use it only for drawing and collision width. Its models are appended after the model list, outside the base model cache, and the package digest covers them.

Stock species' starting stats are `definitions/species/*.json`, compiled into the binary and applied by `src/content/Species.cpp`. A content package can replace a species' record.

The humanoid weapon arm's attack poses are `definitions/animations/humanoid.json`, compiled in and played by `src/content/Animations.cpp`. Content and enemy definitions can replace single poses. Other limb motion is still per-species C++.

