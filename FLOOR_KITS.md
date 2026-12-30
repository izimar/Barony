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
3. The rooms are attached outside the grid, each behind its doorway.
4. The native generator adds monsters, items, gold, breakables and traps, using its own odds and the host's settings.

All choices use the map seed. Every peer needs the same package.

## Properties

| Property | Meaning |
|---|---|
| `columns`, `rows`, `cell` | Grid size and the width of one piece in tiles. `cell` is odd. |
| `route_min`, `route_max`, `bends` | Pieces on the main route, including both ends, and its fewest turns. |
| `sides`, `min_sides` | Roles to hang off the route, in order, and how many must fit. Each doorway may take the place of one. |
| `rare_sides` | Optional. Each entry has a `role`, the role in `sides` it goes `instead_of`, and the `percent` of floors, 1 to 100, that get it. Swaps at most one side per entry. |
| `lit_roles` | Roles besides `path` whose maps always hold a light. All of them when left out. `dark_stretch` counts from these. |
| `chances` | Optional. Each entry has a `role`, a `sprite` drawn in its piece maps and the `percent` of those objects, 0 to 99, that appear. |
| `dark_stretch` | Light the last of this many dark route pieces in a row. 0 for never. |
| `quiet` | Steps from the start that stay free of random contents and traps. |
| `hall` | Keep tiles clear that have this much open floor on every side. 0 for off. |
| `wall_gap` | How far, from 0 to 7, chests, props and breakables stand from the walls beside them. Match how far the rock stands in front of the wall tiles. 16 is one tile. |
| `rooms` | Level set whose treasure rooms are used, such as `mine`. |
| `room_ceiling` | Ceiling tile for attached rooms that have none. Needed when the level uses a sky. |
| `pieces` | `id`, `role`, `open` and `lit`. `open` lists the open sides as `e`, `s`, `w` and `n`. |
| `props` | `count` objects, each picked from `sprites`, placed in corners. |
| `traps` | Scenery and room for native traps. See below. |

Roles are `start`, `exit`, `path`, `door` and any names used in `sides` or `rare_sides`. Route pieces need the shapes `ew`, `es` and `ewn` in some direction. All other pieces open to `e` only.

`traps.width` and `traps.reach` give the clear floor a trap needs, and `traps.light` its largest distance from a visible light. Leave `light` out to allow traps in the dark, as in the original game. With few lights, setting it makes each light give a trap away. `boulder` and `arrow` each hold `model`, `out` (distance from the middle of the wall tile), `height`, `first_plate` and `last_plate`. The generator skips a trap whose kind is left out, including the arrow traps it makes over a pit. It also skips a trap whose plates would reach into a piece with traps switched off, and a boulder whose plates would reach a pit. Models are scenery references, heights are quarter units and trap models face south. The kit never adds traps of its own.

## Piece maps

- A piece is `cell` tiles wide and high. The empty level is at least `columns` times `cell` plus 3 wide and `rows` times `cell` plus 2 high.
- Every side in `open` is open in the middle, and no other side is.
- The map's own trap, monster and loot flags apply to its tiles. Hand-placed monsters keep their name, stats and gear.
- Tiles named in a map script count from the piece's own corner, so each turn needs its own numbers.
- Solid tiles are walls for light, sight and movement. Scenery covers them.
- Close the rock all the way up. Draw every face next to open space, not only those seen from a few spots, or the sky shows through.
- Decide first whether the floor shows sky. If not, set the empty level's skybox to 247, which is plain black. Tile 246 is only transparent inside a level and shows as a bright sky here.
- A blank marker (sprite 0) keeps random contents off its tile.
- To make a wall that a pickaxe or digging magic can open, leave the empty level's no-dig flag off and put a no-dig marker (sprite 216) on every other wall that a player can reach. Cover the wall with a floor decoration (sprite 127) whose sixth value is 8. The engine removes it when the wall behind it is dug.
- `door` pieces also have a one tile doorway in the middle of the west side.
- Leave the empty level's adjacency flag off. Leave its trap and monster flags off too, unless the floor should have none.
- Shops and other rooms need about 20 free tiles around the grid. A floor that never has them needs a border of two.

The package is refused when a map is missing or has the wrong size, or when the settings leave no possible layout. A piece that is not open where it should be is logged as an error naming the map. A room with no free doorway is logged as a warning and left out.
