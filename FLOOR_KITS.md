# Floor kits

A floor kit lets a package replace the rooms of a generated floor with its own pieces. The engine joins the pieces differently for every map seed. No C++ change is needed for a new floor.

A kit is a definition anywhere under `definitions/dungeons/`. It applies to every `gen:` line in `levels.txt` that names its id, so `gen: cave` uses the kit with the id `cave`. It needs these maps:

| Map | Purpose |
|---|---|
| `maps/<id>.lmp` | The empty level. Holds the name, sky, flags and size. |
| `maps/<id>/<piece>_<turn>.lmp` | One piece in one direction. Turn 0 is as defined, each further turn is a quarter clockwise. |
| `maps/<id>/<piece>_<turn>_lit.lmp` | The same with a light. Only for pieces with `lit`. |

## What the engine does

1. The native generator decides whether the floor has a secret exit, shop, treasure room or other special room.
2. The kit walks a grid from the first row to the last without crossing itself, then adds side pieces, one doorway for each of those rooms, and lights.
3. The rooms are attached outside the grid, each behind its doorway. Rooms listed in `guests` use one of the kit's own pieces instead.
4. The native generator adds monsters, items, gold, breakables and traps, using its own odds and the host's settings.

All choices use the map seed. Every peer needs the same package.

## Properties

| Property | Meaning |
|---|---|
| `columns`, `rows`, `cell` | Grid size and the width of one piece in tiles. `cell` is odd. |
| `route_min`, `route_max`, `bends` | Pieces on the main route, including both ends, and its fewest turns. |
| `sides`, `min_sides` | Roles to hang off the route, in order, and how many must fit. Each doorway may take the place of one. |
| `sides_per_path` | Optional. Side pieces that one route piece can lead to, 1 or 2. With 2 the route also needs the shape `eswn`. |
| `outer_ends` | Optional. Puts the start and the exit on the edge of the grid, with their backs to the outside. |
| `guests` | Optional. Native rooms that the kit draws itself. See below. |
| `mix` | Optional. Side pieces drawn at random after `sides`: `least` and `most` of them in all, and `roles` with a `role`, its `weight` and the `most` a floor may have. Pieces beyond `least` are left out when there is no space. |
| `links` | Optional. Walkways between neighboring side pieces. See below. |
| `rare_sides` | Optional. Each entry has a `role`, the role in `sides` it goes `instead_of`, and the `percent` of floors, 1 to 100, that get it. Swaps at most one side per entry. |
| `lit_roles` | Roles besides `path` whose maps always hold a light. All of them when left out. `dark_stretch` counts from these. |
| `chances` | Optional. Each entry has a `role`, a `sprite` drawn in its piece maps and the `percent` of those objects, 0 to 99, that appear. |
| `leave_out` | Optional. Furnishings the generator may not scatter on the floor: `12` campfire, `14` fountain, `15` sink, `21` chest, `39` headstone, `59` table, `60` chair. Their spots stay empty. The kit's own `props` and objects drawn in piece maps are not affected. |
| `dark_stretch` | Light the last of this many dark route pieces in a row. 0 for never. |
| `quiet` | Steps from the start that stay free of random contents and traps. |
| `hall` | Keep tiles clear that have this much open floor on every side. 0 for off. |
| `wall_gap` | How far, from 0 to 7, chests, props and breakables stand from the walls beside them. Match how far the rock stands in front of the wall tiles. 16 is one tile. |
| `rooms` | Level set whose treasure rooms are used, such as `mine`. |
| `room_ceiling` | Ceiling tile for attached rooms that have none. Needed when the level uses a sky. |
| `pieces` | `id`, `role`, `open`, `view`, `lit` and `weight`. `open` lists the open sides as `e`, `s`, `w` and `n`. `view` lists closed sides that look out, such as through a hole in the wall. The piece is only used where nothing or a `fill` piece lies behind them, and another piece must cover the same `open`. `weight`, 1 when left out, is how often a piece is picked among those that fit. |
| `props` | `count` objects, each picked from `sprites`, placed in corners. |
| `traps` | Scenery and room for native traps. See below. |

Roles are `start`, `exit`, `path`, `door`, `fill` and any names used in `sides`, `rare_sides`, `mix` or `guests`. Route pieces need the shapes `ew`, `es` and `ewn` in some direction. A `fill` piece leaves `open` out and goes into every unused place of the grid. All other pieces open to `e` only.

### Rooms of the kit's own

Each entry in `guests` has a `kind`, which is `secret`, `shop` or `treasure`, and a `role` that nothing else uses. When the generator wants that room, a piece with the role takes its place and no doorway is needed. `rim` keeps it on the edge of the grid with its back to the outside. The odds stay native. A kit that hosts `treasure` can have a treasure room and a secret exit on the same floor, which the native generator does not allow.

The piece map holds what the native room would: the shopkeeper and stock, the way to the secret level, or the lock, door and chests. A secret exit made with a custom exit (sprite 161) has to jump one level, as the native ladder does. A treasure piece with several locks can use one piece for each, with weights.

### Walkways

Two side pieces that stand next to each other, face the same way and have a role in `links.roles` are joined. Their maps keep the tiles `first_row` to `last_row`, counted from the back, open up to the last tile before the side. The engine opens the last tile. `open` is the scenery of a walkway and `closed` that of a side without one. Both hold `model`, `height` and `out`, the distance from the middle of the piece. `shortest` refuses layouts where walkways cut the way to the exit to less than this percentage.

`traps.width` and `traps.reach` give the clear floor a trap needs, and `traps.light` its largest distance from a visible light. Leave `light` out to allow traps in the dark, as in the original game. With few lights, setting it makes each light give a trap away. `boulder` and `arrow` each hold `model`, `out` (distance from the middle of the wall tile), `height`, `first_plate` and `last_plate`. The generator skips a trap whose kind is left out, including the arrow traps it makes over a pit. It also skips a trap whose plates would reach into a piece with traps switched off, and a boulder whose plates would reach a pit. Models are scenery references, heights are quarter units and trap models face south. The kit never adds traps of its own.

## Checking a floor

`scripts\Floor-Report.ps1 -Floors 2 -Count 40` generates a floor many times in the silent game and prints what is on it: counts, monster kinds, whether the exit can be walked to, objects inside walls and the scenery rectangles against a budget of 2 million. `-Stock` measures the original floor and `-Baseline` prints saved numbers beside yours. It runs in `BaronyDev\runtime-report` with its own saves. It does not check looks, doors, keys, shops, digging or multiplayer.

## Piece maps

- A piece is `cell` tiles wide and high. The empty level is at least `columns` times `cell` plus 3 wide and `rows` times `cell` plus 2 high.
- Every side in `open` is open in the middle, and no other side is.
- The map's own trap, monster and loot flags apply to its tiles. Hand-placed monsters keep their name, stats and gear.
- Tiles named in a map script count from the piece's own corner, so each turn needs its own numbers.
- Solid tiles are walls for light, sight and movement. Scenery covers them.
- Only the scenery models that the current map draws are in memory. The engine finds them in floor decorations (sprite 127) and custom portals (sprite 161) when it creates the map's entities. Scenery referenced any other way is not loaded, and the log says so when it is drawn.
- Close the rock all the way up. Draw every face next to open space, not only those seen from a few spots, or the sky shows through.
- Decide first whether the floor shows sky. If not, set the empty level's skybox to 247, which is plain black. Tile 246 is only transparent inside a level and shows as a bright sky here. Dark floors still get their bats with 247.
- A blank marker (sprite 0) keeps random contents off its tile. On a wall tile it keeps traps off that wall.
- Wall tile 246 blocks movement but not light or sight. Use it for open drops. Traps never hang on it.
- To make a wall that a pickaxe or digging magic can open, leave the empty level's no-dig flag off and put a no-dig marker (sprite 216) on every other wall that a player can reach. Cover the wall with a floor decoration (sprite 127) whose sixth value is 8. The engine removes it when the wall behind it is dug.
- `door` pieces also have a one tile doorway in the middle of the west side.
- Leave the empty level's adjacency flag off. Leave its trap and monster flags off too, unless the floor should have none.
- Shops and other rooms need about 20 free tiles around the grid. A floor that never has them needs a border of two.

The package is refused when a map is missing or has the wrong size, or when the settings leave no possible layout. A piece that is not open where it should be is logged as an error naming the map. A room with no free doorway is logged as a warning and left out.
