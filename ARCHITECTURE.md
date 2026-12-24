# Barony engine and external content

Scope is the Windows v5.0.2 checkout at 962a5ce3. This document distinguishes source inspection from tested behavior. See [verification](PROJECT_STATUS.md).

## Ownership and execution

- **Barony** owns native simulation, rendering, networking, serialization, parsing and the tools in scripts/.
- **Barony-Content** owns authored inputs. The active payload lives under game/. content.json is tooling metadata. Barony itself does not consume that manifest.
- **BaronyDev** holds dependency and build trees, generated data, purchased runtime assets, logs and saves. The installed FMOD SDK stays external. [Setup](SETUP.md) creates the local workspace from the Windows tools and dependency list in this repository. The original Steam installation is read-only.
- Local Build, Sync and Launch entry points are copies of [these wrappers](scripts/windows/entrypoints). BaronyDev/Launch.ps1 forwards to [Launch-Content.ps1](scripts/Launch-Content.ps1). Both entry points run [Deploy-Content.ps1](scripts/Deploy-Content.ps1) before starting FMOD. The normal Play Game path consumes the resulting data. No mod folder is created or mounted. Only -Build requests C++ compilation. Starting the binary directly uses the last deployment.
- The rebuilt engine reads optional `scroll_magic_mapping_base_radius` and `scroll_magic_mapping_radius_per_beatitude` integers (0 through 46340). Defaults are 16 and 8 tiles. A zero base reveals the entire floor for uncursed and blessed scrolls. Curses and the spell are unchanged.
- [Validate-Content.ps1](scripts/Validate-Content.ps1) accepts a schema 2 manifest, the known native relative path and the version 1 integer XP field plus optional scroll radii. The native path is currently absent from the original base installation. The deployer never mirrors the directory. It stages verified bytes in BaronyDev/content-staging, preserves previous copies and checks runtime-fmod-gameplaymodifiers.sha256 to avoid overwriting unmanaged data. This receipt checks local edits only.
- When the manifest is disabled or -Vanilla is used, the deployer removes only the managed file. Deploy-Content.ps1 -Remove works independently of the source checkout. The next ordinary launch follows the manifest. All FMOD launches share the same saves. Use fresh slots.
- Before adding another native path, add its validator, Git exception, safe deployment and removal tests. Never overwrite an existing purchased database with a partial file.

## Loading and override behavior

[init.cpp](src/init.cpp#L64) mounts the holiday theme when applicable, the data path and the output directory. The Windows working directory determines local state. [MainMenu.cpp](src/ui/MainMenu.cpp#L28638) enumerates local folders and mounts selected mods. [Mods::mountAllExistingPaths](src/mod_tools.cpp#L11514) prepends paths in list order, so the last distinct successful mount wins shared paths. See the [PhysFS API](https://icculus.org/physfs/docs/html/physfs_8h.html). Using Play Modded Game separately could mask the native content.

The separate [Start Modded Game](src/ui/MainMenu.cpp#L28465) invokes [Mods::loadMods](src/mod_tools.cpp#L11813), which reloads resources and calls [initGameDatafiles(true)](src/init_game.cpp#L57). That function coordinates items, spells, UI, scripts, shops, hotbars, monster metadata, lighting, localization, appraisal and compendium data. Some paths resolve via PHYSFS_getRealDir and then use ordinary file I/O. Prefer loose directories and preserve relative paths. Never assume archive support, automatic activation or live reload.

Many loaders use RapidJSON directly. [json.cpp](src/json.cpp) implements structured FileHelper serialization with version-aware properties. Some loaders, such as [item localization](src/mod_tools.cpp#L1490), read base data first. Others replace a complete file. There is no general JSON merge. For full databases, plan a local tool to apply authored deltas to the user's own compatible base file, preserving order and IDs. Keep generated databases outside Git. The item loader reads under 600,000 bytes. The custom monster, curve and gameplay modifier readers have 65,536-byte buffers. Reject oversized inputs before parsing and review each loader individually.

## XP proof of concept

[menu.cpp](src/menu.cpp#L8734) reads the modifier when starting a run. [game.cpp](src/game.cpp#L2206) and [net.cpp](src/net.cpp#L2428) also read it during level loading. [GameplayCustomManager](src/mod_tools.hpp#L2051) resets defaults, resolves data/gameplaymodifiers.json and reads global_xp_award_percent as an integer. [entity.cpp](src/entity.cpp#L17916) scales xpGain by that value divided by 100 before sharing. The default is 100. Earlier and later adjustments can affect observed XP. A custom run affects achievements, modded conduct and the challenge multiplier branch. Use ordinary fresh single-player runs for comparison.

## Gameplay migration map

| Area | Existing entry points | Next feasible extension, pending approval |
|---|---|---|
| Classes | [initClassStats and initClass](src/charclass.cpp), descriptions and hotbars in data/. [PlayerCharacterClassManager](src/charclass.hpp) is dormant. Its proficiency read path needs review. | Load existing-ID stat, equipment and skill overrides before adding classes. |
| Races | Descriptions are external. Traits, restrictions and transformations span [actplayer.cpp](src/actplayer.cpp), charclass.cpp and entity.cpp. | Extract modifiers and abilities while retaining entitlement checks. |
| Equipment | [items/items.json loader](src/mod_tools.cpp#L886) reads weight, value, levels, categories, slots, images and attributes. Item order must match item_id. [Weapon attack](src/items.cpp#L4601) and [armor AC](src/items.cpp#L5517) still branch on types. | Verify combat outcomes separately from tooltips. Extract base values for existing items first. |
| Spells | [setupSpells](src/magic/setupSpells.cpp#L3436) applies expanded JSON parameters only to registered spells. Execution remains native. | Compose validated reusable effects after parity tests. |
| Enemies | [MonsterStatCustomManager and MonsterCurveCustomManager](src/mod_tools.hpp#L1087) support variants, stats, inventory, followers, weighted spawns and depth filters. monster_data.json mainly maps icons and models. | Reuse variants first. Keep core AI in actmonster.cpp and monster-specific source files until profiles are needed. |
| Loot | shop_consumables.json, inventories and item properties participate. [itemLevelCurve](src/items.cpp#L627) and special drops contain native rules. | Add weighted tables for one source at a time, rolled by the host. |
| Progression | XP tuning exists. [classStatGrowth](src/monster.hpp#L566) feeds [level-up selection](src/entity.cpp#L26207). | Move growth weights and curves into validated tables. |
| Dungeons | [Map loading](src/files.cpp#L3742) uses maps/levels.txt, secretlevels.txt and .lmp files. [generateDungeon](src/maps.cpp#L1204) combines seeds, rooms, traps and floor settings. | Keep generation code, expose additional region and room rules. |
| Balance | Gameplay modifiers cover XP, sharing, gold, movement, encumbrance and some floor rules. | Trace each field to its consumer. A parsed field alone does not establish a gameplay effect. |

## Scripting boundary

[ScriptTextParser](src/mod_tools.cpp#L7528) scans data/scripts and one folder below it for JSON entries including signs, dialogue and scripts. [TextSourceScript](src/actgeneral.cpp#L2950) implements event tags such as @triggerif, @setvar and @seteffect. Map text can reference external keys with a dollar prefix. [Console commands](src/interface/consolecommand.cpp#L4008) include /loaditems and /loadscripts. Availability and safe state transitions need testing. Prefer restarting.

No Lua runtime was found or added. Only consider it after native configuration and reusable effects prove insufficient. A possible future design uses a pinned [Lua C API](https://www.lua.org/manual/5.4/manual.html), protected event calls, bounded allocation and instruction budgets, checked entity handles, engine RNG and a small allowlist of operations. Keep arbitrary I/O, native modules and packets inaccessible. Start with trusted local sources. Restrictions alone do not guarantee isolation.

## Networking, versions and saves

[net.cpp](src/net.cpp#L1530) checks game version and save context. Packets carry numeric class, race and equipment IDs, sometimes in one or two bytes. Clients receive map seeds and load their own definitions. [Map and item checks](src/mod_tools.cpp#L11412) influence achievement eligibility. [Save prompts](src/ui/MainMenu.cpp#L23927) distinguish modded states. None establishes exact content equality for direct IP.

Preserve existing IDs and order. The baseline has 26 classes, 18 races, 225 spell slots and enum-bounded item and monster tables. Audit all packet widths, arrays and save fields before adding IDs. Plan stable namespaced IDs mapped explicitly to native numbers. Never assign by directory order.

Before multiplayer expansion, compare game, engine API, protocol, content schema and a SHA-256 over sorted normalized relative paths and effective file bytes including generated files, script inputs and load order. Exclude local paths, saves and the fingerprint itself. Reject mismatches before play, record compatibility metadata in saves and retain a vanilla profile. Use the host for new decisions and replicate results. Preserve deterministic seeded generation or replicate its decisions. No handshake, automatic distribution or save migration has been implemented.
