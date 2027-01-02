# Engine integration changelog

## 0.10.0 · Unreleased

- A package can keep the base game's classes out of character selection, random picks and the assist shrine with `progression/class_choice`. They stay in the game, and saved characters still load.
- Packages can add status effects that scripts set and that show their strength as a number, set the skill a spell needs, and make an area spell that only scripts act on. The new `healing` modifier raises what healing spells and potions give, and scripts can read it. Lobby protocol 24.
- The Lonely Mountain Dwarf's plate only halves a hit it can pay for in full, and is kept otherwise.
- Enemy variants can set a `glow`, a package can give a bestiary entry its own model, and a package data file can choose how props look. Engine API 17. Lobby protocol 23.
- Floor kits can build a fixed frame with a random maze in it, and can have open edges that players fall from. Reward nodes pay out once when dug. See [floor kits](FLOOR_KITS.md). The floor report counts nodes, their gold, refused layouts and anything past an edge, and now fixes the per-game draws so that reports repeat exactly. Lobby protocol 21. The floor check finds monsters and ground that are partly in a wall or a model.
- Enemy variants can have named `looks`, other bodies a script picks with the `body_look` attribute. Lobby peers need the same build.
- Add the `monster_look` Lua event and held models in `game/models/held/`, which change how a monster's gear looks without changing the gear. Engine API 16.
- Scripts can change what a monster sounds like with the `monster_sound` event: when it spots, idles, dies, wakes or makes any other sound. Engine API 16.
- Blocking and armor no longer stop a physical hit completely: a melee hit, arrow or thrown item that would do no damage to a player now reaches `before_damage` with an `amount` of 0, and the content's rule takes 1 HP. Blocking skill and on-hit effects still treat it as an absorbed hit.
- Custom classes put their race's abilities on the hotbar, in the first free slots.
- Scripts can read and change monster targets: `monster_damaged` and `monster_target` events, and `target`, `enemies`, `set_target`, `can_reach` and `warn` on monster units, `is_sneaking`, and a `player_heal` event. Play is unchanged without a script that uses them. Engine API 16.
- Add the Iron Hills Dwarf race with its Keg spell and drinking perks. Cure ailment sobers the dwarf.
- Add the Runesmith: a second ring slot on the equipment panel, a buff icon for jacinth runes, current rune strength in tooltips and on the stat sheet, a Runes window on the tinkering kit, fifteen gem runes and their icons and models. A Runesmith starts wearing a garnet rune. Classes may start with added items. The Runesmith's starting kit only works runes and salvages, and stays with them through death. Lobby protocol 19.
- Enemy variants of the ghoul can use whole-body `frames` and lie asleep in place of gravestones with `grave`. Slimes can now become variants.
- Enemy variants can take another species' place with `replaces`, be drawn larger or smaller with `size`, and fit what a humanoid wears with `adjust` keys `helmet` and `mask`. A variant's remains use its models for everyone.
- Wild monsters no longer fight each other, unless confusion, taboo or a ring of conflict makes them. Followers and summons still fight.
- Every class starts with at least four torches. The `meal_buff` event reports a buff from food a player ate.
- The Keg shows its range, and the dwarf bends its arms to hold things and wears headgear that fits. Lobby protocol 20.
- A package can hold 1,000 scenery models, up from 256.
- Scenery models load per map instead of all at startup, so memory no longer grows with every floor. Model numbers, maps, saves and network data are unchanged.
- Reloading models no longer leaves the old buffers of enemy and scenery models in graphics memory.
- Floor kits can keep chosen furnishings from being scattered on their floor with `leave_out`. See [floor kits](FLOOR_KITS.md).
- Floor kit pieces can have a `view`: closed sides that look out, such as through a hole in the wall. Such a piece is only used where nothing lies behind them.
- Pair schema 17 with engine API 15. Lobby protocol 17. Kits without the new settings make the same floors as before, except for the bats below.
- Dark floors of a floor kit with a black backdrop get their bats, as floors without a backdrop do.

## 0.9.0 · Unreleased

- Floor kits can draw the secret exit, shop and treasure room as pieces of their own with `guests`, and such a floor may have both a secret exit and a treasure room.
- Added `mix`, `links`, `sides_per_path`, `outer_ends`, piece `weight` and the `fill` role to floor kits, for larger floors with varied buildings and walkways between neighbors. See [floor kits](FLOOR_KITS.md).
- Floor kit traps no longer hang on tile 246, which only looks open, or on walls with a blank marker.
- Pair schema 15 with engine API 13. Lobby protocol 15 keeps builds that generate different floors apart. Kits without the new settings make the same floors as before.

## 0.8.2 · Unreleased

- Floor kit traps are only placed where all their plates work, not where the lane runs into a piece with traps switched off or, for boulders, a pit. Another wall is tried instead. Floors without either are unchanged. Lobby protocol 14 keeps builds that place traps differently apart.

## 0.8.1 · Unreleased

- Fixed floor kits: props no longer stand in passages one tile wide, treasure keys go into the chest they belong to, chests and other props are placed again on floors whose walls have no-dig markers, and a trap over a pit no longer gets the wrong scenery.
- Kit pieces keep the stats of hand-placed monsters, their own trap, monster and loot flags, and the tiles their scripts name.
- Packages with wrongly sized kit maps or an impossible layout are refused at startup. Schema and engine API are unchanged. Lobby protocol 13 keeps builds that generate different floors apart.

## 0.8.0 · Unreleased

- Added `monster_spawn_percent` to `dungeons/floor_rules`, which raises the number of randomly placed monsters without displacing loot.
- Added [floor kits](FLOOR_KITS.md), which assemble a floor from separate piece maps at run time and attach native shops, secret exits and treasure rooms. Pair schema 14 with engine API 12.
- Added `rare_sides` to floor kits, which swaps a side piece for a rarer one on a share of floors, such as a room behind a wall to dig out.
- Added `lit_roles` and `chances` to floor kits, which choose the pieces that always hold a light and how often an object in a piece appears.
- Kept kit chests, props and breakables clear of scenery walls with `wall_gap`, turned kit chests toward the room and closed hairline cracks in scenery models.

## 0.7.0 · Unreleased

- Added the content registry, starting with classes: definitions alone add a class, numbered by `ids.lock.json`. The compiled Captain and Cook entries and their fallback loadouts are removed. Pair schema 8 with engine API 6 and lobby protocol 6.
- Added source-keyed modifiers, synced to clients with the `MODS` packet, the `update` event and `before_consume`'s `strength`. Commanding Presence, Rally's bonuses and Double Strength are now scripts, and Captain and Cook starting stats and kits come from definitions with any item name. Without a package these classes keep their stats and kits but have no abilities. Pair schema 7 with engine API 5 and lobby protocol 5.

## 0.6.0 · Unreleased

- Replaced the per-script JSON bindings with `on(event, filter, handler)` in one Lua state per run. `class_start`, `ration_buff` and `rally_cast` became `run_start`, `before_consume` and `spell_cast`. A failing handler is disabled instead of discarding the whole event. Starting bonuses are now applied by the host only. Pair schema 6 with engine API 4 and lobby protocol 4.

## 0.5.0 · Unreleased

- Separated class loadouts from class-owned ability settings. Moved Lua bindings into matching owner folders and grouped schemas by subject.
- Added full path lookup, JSON patch inputs by reference, a VS Code path listing and native checks covering all runtime directories. Pair schema 5 with engine API 3. Lobby protocol 2 is unchanged.

## 0.4.0 · Unreleased

- Added automatic definition and script discovery, Lua abilities, native validation, a VS Code creation task and a runtime inventory for packages and lobby checks.
- Moved Magic Mapping into the item category and ration duration into an ability. Use matching schema 4, API 2 and protocol 2 builds.

## 0.3.0 · Unreleased

- Removed the team XP override. Normal and challenge XP rules remain active.
- Added shared worktree setup, VS Code tasks, AI instructions and automated checks.
- Introduced schema 3 and engine API 1 with a direct package mount and class definitions for Captain and Cook.
- Enabled original assets year-round and added a team lobby version and package comparison. Use matching builds and profiles.

## Unreleased | 2026-12-23

- Added optional Magic Mapping scroll radii to the gameplay manager and content validator.

- Added [Windows setup](SETUP.md), pinned public dependencies, portable MSVC build files, profile checks and repository versions of the local shortcuts. Verified both profiles in a disposable workspace.
- The standard launcher now installs enabled content directly into the development game before Play Game. Added -Vanilla, local edit protection and a native log check. This supersedes menu-based mod activation.
- Added Validate-Content.ps1, Deploy-Content.ps1, Launch-Content.ps1 and Test-Content.ps1 under scripts/ and narrow Git exceptions for them.
- Documented the two repositories, loader audit, test results, rollback and unfinished work.
- Verified a separate content-only XP experiment with the existing FMOD executable. The content experiment required no gameplay source changes.
