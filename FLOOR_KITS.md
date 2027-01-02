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
| `open_edges` | Optional. Players can step off any tile that has neither floor nor wall, and die once the middle of the body is past the edge. Monsters and followers still treat it as blocked, but die if thrown over. Whoever dies over an edge leaves their things where they last stood. Use wall tile 246 where something must stop a levitating player. |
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

Each entry in `guests` has a `kind`, which is `secret`, `shop`, `treasure` or `station`, and a `role` that nothing else uses. `station` is for maze kits only: the room is there when the floor has a crafting station, and the station is placed in its middle. When the generator wants that room, a piece with the role takes its place and no doorway is needed. `rim` keeps it on the edge of the grid with its back to the outside. The odds stay native. A kit that hosts `treasure` can have a treasure room and a secret exit on the same floor, which the native generator does not allow.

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
- To make a wall that a pickaxe or digging magic can open, leave the empty level's no-dig flag off and put a no-dig marker (sprite 216) on every other wall that a player can reach. Cover the wall with a floor decoration (sprite 127) whose sixth value is 8. Its middle must be on the open tile in front. Use 9 when its middle is on the wall itself. The engine removes it when the wall behind it is dug.
- `door` pieces also have a one tile doorway in the middle of the west side.
- Leave the empty level's adjacency flag off. Leave its trap and monster flags off too, unless the floor should have none.
- Shops and other rooms need about 20 free tiles around the grid. A floor that never has them needs a border of two.

The package is refused when a map is missing or has the wrong size, or when the settings leave no possible layout. A piece that is not open where it should be is logged as an error naming the map. A room with no free doorway is logged as a warning and left out.

## Maze kits

A kit with `maze` in place of the grid settings builds a fixed frame with a random maze in part of it. It takes `guests`, `quiet`, `hall`, `leave_out`, `chances`, `props`, `traps`, `wall_gap`, `rooms`, `room_ceiling`, `open_edges` and `nodes` as above.

| Map | Purpose |
|---|---|
| `maps/<id>.lmp` | The empty level, at least 5 tiles wider and 4 higher than the frame. |
| `maps/<id>/frame.lmp` | Everything that is always there: start, exit, lights, scenery, and floor and ceiling under the maze. |
| `maps/<id>/<part>.lmp` | Small maps laid over the frame on some floors, such as a bridge or its remains. |
| `maps/<id>/<role>.lmp` | One for each room, `room_size` large. Only its objects are used. A `guests` room also keeps its clear walls (246), to stop players at a counter for example. |
| `maps/<id>/<door>_0.lmp` to `_3` | One tile: the locked door, by the side that leads out of the room (east, south, west, north). |
| `maps/<id>/<key>.lmp` | One tile: the key. |
| `maps/<id>/<stamp>.lmp` | One tile, for each `stamp` in `art`. |

| Property of `maze` | Meaning |
|---|---|
| `area`, `size` | Where the maze is in the frame, and its width and height in tiles. |
| `grid`, `spacing`, `drop` | Columns and rows of points the tunnels join, the tiles between them and the percent left out. |
| `loops` | Joins beyond those that connect everything. |
| `side`, `entrances`, `wide` | The side the maze opens on, a list for each opening of the grid rows it may use, and the percent chance that the route from each opening to the next is 2 tiles wide. An opening stands exactly on the row it uses, so with one row in each list the openings are in the same place every run. Each opening runs straight on through the frame until it reaches an open tile, so the frame needs floor under that stretch. |
| `tracks` | Percent of straight wide tunnels with tracks. They may stop partway. |
| `rooms`, `room_size` | Each has a `role`, a `percent` and may be `locked`. A role listed in `guests` appears when the game wants that room. |
| `dead_ends`, `trail_off` | Tunnel ends that must be left over, and how far they may run on. |
| `detour` | The least `steps` and `turns` of the walk through the maze from each opening to the next. A layout with an easier way is refused. |
| `shortcuts`, `hidden` | `least` and `most` of each. A shortcut is a short dig that `saves` that many tiles of walking. A hidden tunnel leads nowhere. |
| `apart`, `clear` | Distance between dug walls and nodes, and tiles by the entrance side kept free of them and of rooms. |
| `tries`, `fallback` | Layouts drawn before the fallback seed is used. The package is refused when the fallback gives none. |
| `door`, `key` | Names of the door and key maps, needed with a locked room. The door map's tile has rock on both sides. The tile outside it has rock on its side one quarter turn clockwise from the way out, so a wall lock can hang there. A lock powers the tile behind the wall it hangs on, so wire that tile, the tile outside and the door. |
| `door_leaf` | `model` and `height` of a leaf drawn in place of the native iron door and its frame, facing east. It swings open on its north side, so it must fit an opening 14 wide. |
| `dark_puts_out` | On a dark floor, remove the light sources inside the maze. Those of the frame stay. |
| `parts`, `choices` | Each part has an `id` and its `x` and `y` in the frame. One choice is drawn by `weight` and its `parts` are laid. |
| `art` | Scenery by shape, see below. |

Each `art` rule has `on` and `models` (`model`, `height`; one is picked) or a `stamp`. `on` is a tunnel tile's shape, `straight`, `bend`, `fork`, `cross`, `end` or `alone`, or `join` between two open tiles, `track`, `trail` (a tunnel that goes nowhere) `crack` (the cover of a wall that can be dug) or `span` (one frame across a tunnel 2 tiles wide, where it runs straight between two walls). `width` limits it to tight (1), wide (2) or room (3) tiles, `step` to one place along a trail, and `percent` and `most` to some of them. Models with a `percent` are left out in front of a wall that can be dug and outside the locked door, spans keep a few tiles from them, and traps stay off their tiles. Draw a straight open east and west, an end open east, a bend open east and south, a fork open east, south and west, a join, track or span running east, and a cover facing east, on the tile of its wall.

Scenery does not keep monsters, loot or props off its tile on a maze floor.

Every rule holds without digging: all rooms and openings are reached, and the key lies outside its door. Only cracked walls and nodes can be dug. Loot and monsters stay out of hidden tunnels, and chests and other furnishings go to rooms and tunnel ends. Breakables are moved clear of the walls by the size of their models.

## Reward nodes

A node is a definition under `definitions/dungeons/` with `node` in place of `kit`. Both kinds of kit list the ids they want in `nodes`.

| Property | Meaning |
|---|---|
| `closed` | `model` and `height` of the cover, drawn facing east. It vanishes when the wall is dug. |
| `opened` | Scenery inside the wall tile, seen once the wall is gone. |
| `counts` | `count` and `weight`: how many a floor gets. |
| `gold_percent` | All of the floor's nodes of this kind share this percent of the floor's other gold. |
| `table` | Or one roll for each node: `item`, `weight` and `least` and `most` of it. Items are unidentified. |

A pickaxe or digging magic pays a node out once, in place of the usual rocks. The reward comes from the map seed.

`Floor-Report.ps1 -Layouts` also saves each floor's tiles and scenery. `scripts/voxel/FloorCheck.cs` rebuilds a floor from them and lists see-through gaps, holes in roofs, faces that flicker, scenery a player can walk into or is shut in by, and floating pieces. Its header shows how to run it.
