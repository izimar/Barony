#include "FloorKitBuild.hpp"
#include "Edges.hpp"
#include "NodeSpots.hpp"
#include "Scenery.hpp"

#include "../entity.hpp"
#include "../files.hpp"
#include "../mod_tools.hpp"
#include "ContentManager.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

// Shared with the native generator in maps.cpp.
bool loadSubRoomData(std::string fullMapPath, list_t* mapList);

namespace Overhaul {
namespace FloorKit {
namespace {
constexpr int blankMarker = 0;   // removed on load, but the generator leaves its tile alone
constexpr int playerStart = 1;
constexpr int chest = 21;
constexpr int decoration = 127;
constexpr int lightSource = 131;
constexpr int ironDoorEast = 217, ironDoorNorth = 218;
constexpr int noDigging = 216;
constexpr int onOwnWall = 9; // a decoration that goes when the tile it stands on loses its wall
constexpr int solidTile = 20;
constexpr int clearTile = 246; // blocks the way, but not sight or light
constexpr int border = 2; // tiles the generator keeps free at the map's edge

std::map<std::string, int> built;

int& tile(map_t& level, int x, int y, int z) { return level.tiles[z + y * MAPLAYERS + x * MAPLAYERS * level.height]; }

map_t* newRoom(list_t& rooms, int width, int height, const char* name)
{
	// The room list frees its maps with mapDeconstructor, which expects malloc.
	auto* room = static_cast<map_t*>(calloc(1, sizeof(map_t)));
	room->width = width;
	room->height = height;
	snprintf(room->name, sizeof(room->name), "%s", name);
	snprintf(room->filename, sizeof(room->filename), "%s", name);
	room->tiles = static_cast<Sint32*>(calloc(width * height * MAPLAYERS, sizeof(Sint32)));
	room->entities = static_cast<list_t*>(calloc(1, sizeof(list_t)));
	room->creatures = new list_t;
	room->creatures->first = nullptr;
	room->creatures->last = nullptr;

	auto* entry = static_cast<list_t*>(calloc(1, sizeof(list_t)));
	node_t* node = list_AddNodeLast(&rooms);
	node->element = entry;
	node->deconstructor = &listDeconstructor;
	node = list_AddNodeLast(entry);
	node->element = room;
	node->deconstructor = &mapDeconstructor;
	return room;
}

template<typename T> void shuffle(std::vector<T>& list, const Pick& pick)
{
	for ( int n = static_cast<int>(list.size()) - 1; n > 0; --n ) { std::swap(list[n], list[pick(n + 1)]); }
}

void addMarker(map_t& level, int x, int y, int sprite = blankMarker)
{
	Entity* entity = newEntity(sprite, 1, level.entities, nullptr);
	entity->x = x * 16;
	entity->y = y * 16;
}

void addScenery(map_t& level, int model, int height, int turn, double x, double y)
{
	Entity* entity = newEntity(decoration, 1, level.entities, nullptr);
	setSpriteAttributes(entity, nullptr, nullptr);
	const int tileX = Floor::tileOf(x - 8), tileY = Floor::tileOf(y - 8);
	entity->x = tileX * 16;
	entity->y = tileY * 16;
	entity->floorDecorationModel = model;
	entity->floorDecorationRotation = turn * 2;
	entity->floorDecorationHeightOffset = height;
	entity->floorDecorationXOffset = static_cast<Sint32>(std::lround((x - 8 - tileX * 16) * 4));
	entity->floorDecorationYOffset = static_cast<Sint32>(std::lround((y - 8 - tileY * 16) * 4));
}
}

const std::map<std::string, int>& lastBuild() { return built; }

bool isDoorLeaf(int model)
{
	for ( const auto& kit : package().floorKits )
	{
		if ( kit.second.maze && kit.second.maze->doorLeaf.model && Scenery::resolve(kit.second.maze->doorLeaf.model) == model ) { return true; }
	}
	return false;
}

std::unique_ptr<Floor> Floor::find(const std::string& levelset)
{
	built.clear();
	const auto& kits = package().floorKits;
	const auto it = kits.find(levelset);
	return it == kits.end() ? nullptr : std::unique_ptr<Floor>(new Floor(it->first, it->second));
}

bool Floor::copyPiece(const Cell& cell, int cellX, int cellY, const Pick& pick)
{
	const Piece& piece = kit.pieces[cell.piece];
	const std::string name = id + "/" + piece.id + "_" + std::to_string(cell.turn) + (piece.lit && cell.light ? "_lit" : "");
	list_t loaded = {};
	if ( !loadSubRoomData(physfsFormatMapName(name.c_str()), &loaded) )
	{
		printlog("error: floor kit '%s' has no map '%s'.\n", id.c_str(), name.c_str());
		return false;
	}
	map_t& source = *static_cast<map_t*>(static_cast<list_t*>(loaded.first->element)->first->element);
	bool ok = static_cast<int>(source.width) == kit.cell && static_cast<int>(source.height) == kit.cell;
	const int middle = kit.cell / 2;
	for ( int d = 0; d < 4 && ok; ++d )
	{
		const bool open = !tile(source, middle + dx[d] * middle, middle + dy[d] * middle, OBSTACLELAYER);
		ok = open == ((cell.mask >> d & 1) || cell.out == d);
	}
	if ( !ok ) { printlog("error: floor kit map '%s' must be %d tiles wide and open where its definition says.\n", name.c_str(), kit.cell); }
	else
	{
		const int left = cellX * kit.cell, top = cellY * kit.cell;
		zones.push_back({ left, top, kit.cell, kit.cell, piece.id, cell.role });
		for ( int x = 0; x < kit.cell; ++x )
		{
			for ( int y = 0; y < kit.cell; ++y )
			{
				for ( int z = 0; z < MAPLAYERS; ++z ) { tile(*room, left + x, top + y, z) = tile(source, x, y, z); }
			}
		}
		if ( !cell.guest.empty() ) { hosted.push_back({ cell.guest, name, left, top, kit.cell, kit.cell, false }); }
		if ( cell.guest.empty() ) { copyObjects(source, cell.role, left, top, pick); }
		const Rules own{ left, top, kit.cell, kit.cell, source.flags[MAP_FLAG_DISABLETRAPS] == 1, source.flags[MAP_FLAG_DISABLEMONSTERS] == 1, source.flags[MAP_FLAG_DISABLELOOT] == 1 };
		if ( own.traps || own.monsters || own.loot ) { pieceRules.push_back(own); }
		if ( cell.out >= 0 )
		{
			doorways.push_back({ left + middle + dx[cell.out] * middle, top + middle + dy[cell.out] * middle, cell.out, false });
		}
	}
	list_FreeAll(&loaded);
	return ok;
}

void Floor::copyObjects(map_t& source, const std::string& role, int left, int top, const Pick& pick)
{
	for ( node_t* node = source.entities->first; node; node = node->next )
	{
		auto* from = static_cast<Entity*>(node->element);
		bool kept = true;
		for ( const auto& chance : kit.chances )
		{
			if ( chance.role == role && chance.sprite == from->sprite && pick(100) >= chance.percent ) { kept = false; }
		}
		if ( !kept ) { continue; }
		Entity* to = newEntity(from->sprite, 1, room->entities, nullptr);
		// Stats are only found on monsters, and a map sets no behavior.
		if ( checkSpriteType(from->sprite) == 1 && multiplayer != CLIENT ) { from->behavior = &actMonster; }
		setSpriteAttributes(to, from, from);
		// Scripts count tiles from the corner of their own map. The generator adds the kit's place.
		to->mapGenerationRoomX = left;
		to->mapGenerationRoomY = top;
		to->x = from->x + left * 16;
		to->y = from->y + top * 16;
		if ( kit.maze && role == "door" && (to->sprite == ironDoorEast || to->sprite == ironDoorNorth) )
		{
			to->skill[Scenery::doorLeafSkill] = kit.maze->doorLeaf.model;
			to->skill[Scenery::doorLeafHeightSkill] = kit.maze->doorLeaf.height;
		}
	}
}

// Lays one of the kit's small maps over the room, or only its objects.
bool Floor::openUnderScenery(const Entity& entity) const
{
	return kit.maze && entity.sprite == decoration && entity.floorDecorationModel >= 30000;
}

bool Floor::stamp(const std::string& name, const std::string& role, int left, int top, bool tiles, const Pick& pick)
{
	const std::string path = id + "/" + name;
	list_t loaded = {};
	if ( !loadSubRoomData(physfsFormatMapName(path.c_str()), &loaded) )
	{
		printlog("error: floor kit '%s' has no map '%s'.\n", id.c_str(), path.c_str());
		return false;
	}
	map_t& source = *static_cast<map_t*>(static_cast<list_t*>(loaded.first->element)->first->element);
	const bool fits = left >= 0 && top >= 0 && left + source.width <= room->width && top + source.height <= room->height;
	if ( fits )
	{
		for ( int x = 0; x < static_cast<int>(source.width) && tiles; ++x )
		{
			for ( int y = 0; y < static_cast<int>(source.height); ++y )
			{
				for ( int z = 0; z < MAPLAYERS; ++z ) { tile(*room, left + x, top + y, z) = tile(source, x, y, z); }
			}
		}
		copyObjects(source, role, left, top, pick);
		zones.push_back({ left, top, static_cast<int>(source.width), static_cast<int>(source.height), name, role });
		const Rules own{ left, top, static_cast<int>(source.width), static_cast<int>(source.height),
			source.flags[MAP_FLAG_DISABLETRAPS] == 1, source.flags[MAP_FLAG_DISABLEMONSTERS] == 1, source.flags[MAP_FLAG_DISABLELOOT] == 1 };
		if ( own.traps || own.monsters || own.loot ) { pieceRules.push_back(own); }
	}
	else { printlog("error: floor kit map '%s' does not fit in the floor.\n", path.c_str()); }
	list_FreeAll(&loaded);
	return fits;
}

// A maze kit: the frame, the parts this floor has, then the maze and everything in it.
bool Floor::assembleMaze(list_t& rooms, const Needs& needs, const Pick& pick)
{
	const MazeKit& art = *kit.maze;
	const FloorMaze::Settings& settings = art.settings;
	const std::string frame = id + "/frame";
	list_t loaded = {};
	if ( !loadSubRoomData(physfsFormatMapName(frame.c_str()), &loaded) )
	{
		printlog("error: floor kit '%s' has no frame map.", id.c_str());
		return false;
	}
	map_t& source = *static_cast<map_t*>(static_cast<list_t*>(loaded.first->element)->first->element);
	const int width = source.width, height = source.height;
	list_FreeAll(&loaded);
	if ( width + 2 * border + 1 > static_cast<int>(map.width) || height + 2 * border > static_cast<int>(map.height) )
	{
		printlog("error: level '%s' must be at least %d by %d tiles for its floor kit.", id.c_str(), width + 2 * border + 1, height + 2 * border);
		return false;
	}
	map_t* blank = newRoom(rooms, 1, 1, "blank");
	for ( int z = 0; z < MAPLAYERS; ++z ) { tile(*blank, 0, 0, z) = tile(map, 0, 0, z); }
	tile(*blank, 0, 0, OBSTACLELAYER) = solidTile;
	room = newRoom(rooms, width, height, id.c_str());
	if ( !stamp("frame", "frame", 0, 0, true, pick) ) { return false; }
	if ( !art.choices.empty() )
	{
		int total = 0;
		for ( const auto& choice : art.choices ) { total += choice.weight; }
		int roll = pick(total);
		size_t n = 0;
		while ( roll >= art.choices[n].weight ) { roll -= art.choices[n++].weight; }
		for ( const int part : art.choices[n].parts )
		{
			if ( !stamp(art.parts[part].id, art.parts[part].id, art.parts[part].x, art.parts[part].y, true, pick) ) { return false; }
		}
		printlog("floor kit '%s' chose layout %d of its parts.", id.c_str(), static_cast<int>(n));
		built["parts_choice_" + std::to_string(n)] = 1;
	}

	// What the floor wants is settled before any layout is drawn, so that refusing one cannot change the odds.
	std::vector<int> chosen;
	for ( int n = 0; n < static_cast<int>(settings.rooms.size()); ++n )
	{
		const auto& wanted = settings.rooms[n];
		bool has = false;
		if ( !wanted.guest ) { has = pick(100) < wanted.percent; }
		for ( const auto& guest : kit.guests )
		{
			if ( wanted.guest && guest.role == wanted.role ) { has = std::count(needs.guests.begin(), needs.guests.end(), guest.kind) > 0; }
		}
		if ( has ) { chosen.push_back(n); }
	}
	std::vector<FloorMaze::Wanted> nodes;
	for ( int n = 0; n < static_cast<int>(kit.nodes.size()); ++n )
	{
		nodes.push_back({ n, Nodes::rollCount(package().floorNodes.at(kit.nodes[n]), pick) });
	}
	maze.reset(new FloorMaze::Layout());
	if ( !FloorMaze::plan(settings, chosen, nodes, pick, *maze) )
	{
		printlog("error: floor kit '%s' found no maze.", id.c_str());
		return false;
	}

	for ( int x = 0; x < settings.width; ++x )
	{
		for ( int y = 0; y < settings.height; ++y )
		{
			int& wall = tile(*room, art.x + x, art.y + y, OBSTACLELAYER);
			if ( maze->open(x, y) ) { wall = 0; }
			else if ( !wall ) { wall = solidTile; }
		}
	}
	// Each opening runs on through the frame's rock until it comes out, so the way out of the maze can be uneven.
	for ( const auto& mouth : maze->mouths )
	{
		for ( int lane = 0; lane < 2; ++lane )
		{
			int a = art.x + mouth.x + (settings.side % 2 ? lane : 0), b = art.y + mouth.y + (settings.side % 2 ? 0 : lane);
			for ( ;; )
			{
				a += FloorMaze::dx[settings.side];
				b += FloorMaze::dy[settings.side];
				if ( a < 0 || b < 0 || a >= width || b >= height )
				{
					printlog("error: floor kit '%s' has no way out of its maze at %d, %d.", id.c_str(), art.x + mouth.x, art.y + mouth.y);
					return false;
				}
				if ( !tile(*room, a, b, OBSTACLELAYER) ) { break; }
				tile(*room, a, b, OBSTACLELAYER) = 0;
				// The way out is part of the maze, under the same roof.
				tile(*room, a, b, 2) = tile(*room, art.x + mouth.x, art.y + mouth.y, 2);
				passages.push_back({ a - art.x, b - art.y });
			}
		}
	}
	for ( const auto& one : maze->rooms )
	{
		built["room_" + one.role] = 1;
		const int left = art.x + one.x, top = art.y + one.y;
		std::string guest;
		for ( const auto& own : kit.guests ) { if ( own.role == one.role ) { guest = own.kind; } }
		if ( guest == "station" )
		{
			// The station itself is placed by the generator, in the middle of this room.
			if ( !stamp(one.role, one.role, left, top, false, pick) ) { return false; }
			stationX = left + settings.roomWidth / 2;
			stationY = top + settings.roomHeight / 2;
		}
		else if ( !guest.empty() ) { hosted.push_back({ guest, id + "/" + one.role, left, top, settings.roomWidth, settings.roomHeight, false }); }
		else if ( !stamp(one.role, one.role, left, top, false, pick) ) { return false; }
	}
	if ( maze->hasDoor )
	{
		if ( !stamp(art.door + "_" + std::to_string(maze->door.side), "door", art.x + maze->door.x, art.y + maze->door.y, false, pick)
			|| !stamp(art.key, "key", art.x + maze->key.x, art.y + maze->key.y, false, pick) ) { return false; }
	}
	built["key_doors"] = maze->hasDoor;
	built["layouts_refused"] = maze->refused;
	built["layouts_fallback"] = maze->fellBack;
	built["shortcuts"] = maze->shortcuts;
	built["hidden_tunnels"] = maze->hidden;
	dressMaze(pick);
	furnish(pick);
	printlog("floor kit '%s' drew a maze with %d rooms, %d nodes, %d shortcuts and %d hidden tunnels after refusing %d%s.",
		id.c_str(), static_cast<int>(maze->rooms.size()), static_cast<int>(maze->nodes.size()), maze->shortcuts, maze->hidden,
		maze->refused, maze->fellBack ? ", using the fallback" : "");
	return true;
}

void Floor::dressMaze(const Pick& pick)
{
	const MazeKit& kitArt = *kit.maze;
	const FloorMaze::Layout& plan = *maze;
	std::vector<int> used(kitArt.art.size(), 0);
	// Tiles in front of a wall that can be dug, and of the locked door. Timber that only some tunnels have would hide it.
	std::set<std::pair<int, int>> fronts;
	const auto front = [&](const FloorMaze::Face& face) { fronts.insert({ face.x + FloorMaze::dx[face.side], face.y + FloorMaze::dy[face.side] }); };
	for ( const auto& crack : plan.cracks ) { front(crack); }
	for ( const auto& node : plan.nodes ) { front(node.face); }
	if ( plan.hasDoor ) { front(plan.door); } // the lock hangs there
	// Places every rule for one spot, at x and y in tiles of the maze.
	const auto dress = [&](const char* on, int width, int step, double x, double y, int turn)
	{
		for ( size_t n = 0; n < kitArt.art.size(); ++n )
		{
			const auto& art = kitArt.art[n];
			if ( art.on != on || (art.width && art.width != width) || (art.step && art.step != step) || (art.most && used[n] >= art.most) ) { continue; }
			if ( art.percent < 100 && pick(100) >= art.percent ) { continue; }
			if ( art.percent < 100 && !art.models.empty() && fronts.count({ static_cast<int>(x), static_cast<int>(y) }) ) { continue; }
			++used[n];
			if ( art.percent < 100 && !art.models.empty() )
			{
				props.push_back({ static_cast<int>(x), static_cast<int>(y) }); // a frame stands across two tiles
				props.push_back({ static_cast<int>(std::ceil(x)), static_cast<int>(std::ceil(y)) });
			}
			if ( !art.models.empty() )
			{
				const auto& model = art.models[pick(static_cast<int>(art.models.size()))];
				addScenery(*room, model.model, model.height, turn, (kitArt.x + x + .5) * 16, (kitArt.y + y + .5) * 16);
			}
			if ( !art.stamp.empty() ) { stamp(art.stamp, art.stamp, kitArt.x + static_cast<int>(x), kitArt.y + static_cast<int>(y), false, pick); }
		}
	};
	// The open sides of each shape as its art is drawn: an end opens east, a bend east and south,
	// a fork east, south and west.
	const auto turnOf = [](int mask, int drawn) { int turn = 0; while ( turn < 3 && turned(drawn, turn) != mask ) { ++turn; } return turn; };
	for ( int x = 0; x < plan.width; ++x )
	{
		for ( int y = 0; y < plan.height; ++y )
		{
			if ( !plan.open(x, y) ) { continue; }
			const int width = plan.at(x, y) == FloorMaze::Hidden ? 1 : plan.at(x, y);
			int mask = FloorMaze::openSides(plan, x, y);
			for ( const auto& mouth : plan.mouths ) // open to the passage out
			{
				const int side = kitArt.settings.side;
				const int across = side % 2 ? x - mouth.x : y - mouth.y, along = side % 2 ? y - mouth.y : x - mouth.x;
				if ( along == 0 && (across == 0 || across == 1) ) { mask |= 1 << side; }
			}
			int count = 0;
			for ( int d = 0; d < 4; ++d ) { count += mask >> d & 1; }
			const bool straight = mask == 5 || mask == 10;
			const char* shape = count == 0 ? "alone" : count == 1 ? "end" : count == 3 ? "fork" : count == 4 ? "cross" : straight ? "straight" : "bend";
			const int drawn = count == 1 ? 1 : count == 3 ? 7 : count == 4 ? 15 : count == 0 ? 0 : straight ? 5 : 3;
			dress(shape, width, 0, x, y, turnOf(mask, drawn));
			const int step = plan.trail.empty() ? 0 : plan.trail[x + y * plan.width];
			if ( step ) { dress("trail", width, step, x, y, turnOf(mask, count == 1 ? 1 : 5)); }
			for ( int d = 0; d < 2; ++d ) // the join to the next tile east or south
			{
				if ( !plan.open(x + FloorMaze::dx[d], y + FloorMaze::dy[d]) ) { continue; }
				const int other = plan.at(x + FloorMaze::dx[d], y + FloorMaze::dy[d]);
				dress("join", std::min(width, other == FloorMaze::Hidden ? 1 : other), 0, x + FloorMaze::dx[d] * .5, y + FloorMaze::dy[d] * .5, d);
			}
		}
	}
	// Whole frames across a tunnel two tiles wide, where it runs straight between two walls. Each is one model,
	// so its two sides always meet.
	for ( int x = 1; x < plan.width - 1; ++x )
	{
		for ( int y = 1; y < plan.height - 1; ++y )
		{
			for ( int along = 0; along < 2; ++along )
			{
				const int ax = FloorMaze::dx[along], ay = FloorMaze::dy[along], sx = ay, sy = ax;
				const auto both = [&](int step) { return plan.at(x + ax * step, y + ay * step) == FloorMaze::Wide && plan.at(x + sx + ax * step, y + sy + ay * step) == FloorMaze::Wide; };
				if ( !both(0) || !both(-1) || !both(1) || plan.open(x - sx, y - sy) || plan.open(x + sx * 2, y + sy * 2)
					|| fronts.count({ x, y }) || fronts.count({ x + sx, y + sy }) ) { continue; }
				if ( std::any_of(props.begin(), props.end(), [&](const auto& o) { return std::max(std::abs(o.first - x), std::abs(o.second - y)) < 4; }) ) { continue; }
				dress("span", 2, 0, x + sx * .5, y + sy * .5, along);
			}
		}
	}
	for ( const auto& passage : passages )
	{
		int mask = 0, count = 0;
		for ( int d = 0; d < 4; ++d )
		{
			const int a = kitArt.x + passage.first + FloorMaze::dx[d], b = kitArt.y + passage.second + FloorMaze::dy[d];
			if ( a >= 0 && b >= 0 && a < static_cast<int>(room->width) && b < static_cast<int>(room->height) && !tile(*room, a, b, OBSTACLELAYER) )
			{
				mask |= 1 << d;
				++count;
			}
		}
		const bool straight = mask == 5 || mask == 10;
		const char* shape = count == 3 ? "fork" : count == 4 ? "cross" : straight ? "straight" : count == 2 ? "bend" : "end";
		const int drawn = count == 1 ? 1 : count == 3 ? 7 : count == 4 ? 15 : straight ? 5 : 3;
		dress(shape, 2, 0, passage.first, passage.second, turnOf(mask, drawn));
	}
	std::set<std::pair<int, int>> railed; // tracks that cross or run together share a tile's rails
	for ( const auto& track : plan.tracks )
	{
		const int sx = (track.to.x > track.from.x) - (track.to.x < track.from.x), sy = (track.to.y > track.from.y) - (track.to.y < track.from.y);
		for ( int x = track.from.x, y = track.from.y; ; x += sx, y += sy )
		{
			if ( plan.open(x, y) && plan.at(x, y) != FloorMaze::Chamber && railed.insert({ x, y }).second ) { dress("track", plan.at(x, y), 0, x, y, sy ? 1 : 0); }
			if ( x == track.to.x && y == track.to.y ) { break; }
		}
	}
	// Covers stand in the tunnel in front of their wall, and vanish when it is dug.
	const auto cover = [&](const FloorMaze::Face& face, int model, int height)
	{
		const int sx = FloorMaze::dx[face.side], sy = FloorMaze::dy[face.side];
		const int x = kitArt.x + face.x, y = kitArt.y + face.y;
		Entity* entity = newEntity(decoration, 1, room->entities, nullptr);
		setSpriteAttributes(entity, nullptr, nullptr);
		entity->x = (x + sx) * 16;
		entity->y = (y + sy) * 16;
		entity->floorDecorationModel = model;
		entity->floorDecorationRotation = face.side * 2;
		entity->floorDecorationHeightOffset = height - 1;
		// Quarter units, back onto the wall. One more keeps its sides out of line with the tunnel's.
		entity->floorDecorationXOffset = -sx * 64 - 1;
		entity->floorDecorationYOffset = -sy * 64 - 1;
		entity->floorDecorationDestroyIfNoWall = onOwnWall;
		addMarker(*room, x + sx, y + sy); // nothing is left lying in front of it
	};
	for ( const auto& crack : plan.cracks )
	{
		for ( size_t n = 0; n < kitArt.art.size(); ++n )
		{
			const auto& art = kitArt.art[n];
			if ( art.on == "crack" && !art.models.empty() )
			{
				const auto& model = art.models[pick(static_cast<int>(art.models.size()))];
				cover(crack, model.model, model.height);
			}
		}
	}
	for ( const auto& node : plan.nodes )
	{
		const Nodes::Def& def = package().floorNodes.at(kit.nodes[node.node]);
		const int x = kitArt.x + node.face.x, y = kitArt.y + node.face.y;
		cover(node.face, def.closed.model, def.closed.height);
		// Inside the wall, so it is only seen once the wall is gone.
		addScenery(*room, def.opened.model, def.opened.height, node.face.side, (x + .5) * 16, (y + .5) * 16);
	}
	// no loot or monsters where only digging leads
	for ( int x = 0; x < plan.width; ++x )
	{
		for ( int y = 0; y < plan.height; ++y )
		{
			if ( plan.at(x, y) == FloorMaze::Hidden ) { addMarker(*room, kitArt.x + x, kitArt.y + y); }
		}
	}
}

// A kit of grid pieces puts its nodes in walls that have rock behind them and a passage in front.
void Floor::placeGridNodes(const Pick& pick)
{
	const int width = room->width, height = room->height;
	const auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < width && y < height && tile(*room, x, y, OBSTACLELAYER) && tile(*room, x, y, OBSTACLELAYER) != clearTile; };
	std::vector<std::pair<int, FloorMaze::Face>> spots;
	for ( int at = 0; at < width * height; ++at )
	{
		if ( steps[at] <= kit.quiet ) { continue; }
		for ( int d = 0; d < 4; ++d )
		{
			const int x = at % width + dx[d], y = at / width + dy[d];
			bool fits = true;
			for ( int g = -1; g < 2 && fits; ++g ) { fits = solid(x + dy[d] * g, y + dx[d] * g) && solid(x + dx[d] + dy[d] * g, y + dy[d] + dx[d] * g); }
			if ( fits ) { spots.push_back({ at, { x, y, (d + 2) % 4 } }); }
		}
	}
	shuffle(spots, pick);
	std::vector<FloorMaze::Face> taken;
	size_t next = 0;
	for ( const auto& name : kit.nodes )
	{
		const Nodes::Def& def = package().floorNodes.at(name);
		for ( int wanted = Nodes::rollCount(def, pick); wanted > 0 && next < spots.size(); ++next )
		{
			const FloorMaze::Face face = spots[next].second;
			if ( std::any_of(taken.begin(), taken.end(), [&](const FloorMaze::Face& other) { return std::abs(other.x - face.x) + std::abs(other.y - face.y) < 6; }) ) { continue; }
			taken.push_back(face);
			--wanted;
			gridNodes.push_back({ name, face });
			const int x = face.x + FloorMaze::dx[face.side], y = face.y + FloorMaze::dy[face.side];
			Entity* entity = newEntity(decoration, 1, room->entities, nullptr);
			setSpriteAttributes(entity, nullptr, nullptr);
			entity->x = x * 16;
			entity->y = y * 16;
			entity->floorDecorationModel = def.closed.model;
			entity->floorDecorationRotation = face.side * 2;
			entity->floorDecorationHeightOffset = def.closed.height;
			entity->floorDecorationXOffset = -FloorMaze::dx[face.side] * 64;
			entity->floorDecorationYOffset = -FloorMaze::dy[face.side] * 64;
			entity->floorDecorationDestroyIfNoWall = onOwnWall;
			addMarker(*room, x, y);
			addScenery(*room, def.opened.model, def.opened.height, face.side, (face.x + .5) * 16, (face.y + .5) * 16);
		}
	}
}

// Opens the sides of joined pieces. The maps leave those rows open up to the tile before the edge.
bool Floor::link()
{
	const auto& links = kit.links;
	if ( links.roles.empty() ) { return true; }
	const int middle = kit.cell / 2;
	for ( int y = 0; y < layout.rows; ++y )
	{
		for ( int x = 0; x < layout.columns; ++x )
		{
			const Cell& cell = layout.at(x, y);
			if ( std::find(links.roles.begin(), links.roles.end(), cell.role) == links.roles.end() ) { continue; }
			int front = 0;
			while ( !(cell.mask >> front & 1) ) { ++front; }
			const int left = x * kit.cell, top = y * kit.cell;
			const double along = (links.firstRow + links.lastRow) / 2. - middle;
			for ( const int side : { (front + 1) % 4, (front + 3) % 4 } )
			{
				const bool joined = cell.links >> side & 1;
				const auto& art = joined ? links.open : links.closed;
				const double out = joined ? kit.cell * 8. : art.out;
				// A walkway belongs to both pieces, so only one of them draws it.
				if ( art.model && (!joined || side < 2) )
				{
					addScenery(*room, art.model, art.height, joined ? front : (side + 3) % 4, (left + middle + .5 + dx[front] * along) * 16 + dx[side] * out,
						(top + middle + .5 + dy[front] * along) * 16 + dy[side] * out);
				}
				for ( int row = links.firstRow; row <= links.lastRow && joined; ++row )
				{
					const int a = left + middle + dx[front] * (row - middle) + dx[side] * middle, b = top + middle + dy[front] * (row - middle) + dy[side] * middle;
					if ( tile(*room, a - dx[side], b - dy[side], OBSTACLELAYER) )
					{
						printlog("error: floor kit '%s' cannot join piece '%s' on its side.\n", id.c_str(), kit.pieces[cell.piece].id.c_str());
						return false;
					}
					tile(*room, a, b, OBSTACLELAYER) = 0;
					walkways.push_back({ a, b });
				}
			}
		}
	}
	const auto onWalkway = [&](int a, int b) { return std::find(walkways.begin(), walkways.end(), std::make_pair(a, b)) != walkways.end(); };
	for ( node_t *node = room->entities->first, *next = nullptr; node; node = next )
	{
		next = node->next;
		const auto* entity = static_cast<Entity*>(node->element);
		if ( entity->sprite == noDigging && onWalkway(tileOf(entity->x), tileOf(entity->y)) ) { list_RemoveNode(node); }
	}
	for ( const auto& at : walkways )
	{
		for ( int d = 0; d < 4; ++d )
		{
			const int a = at.first + dx[d], b = at.second + dy[d];
			if ( a >= 0 && b >= 0 && a < static_cast<int>(room->width) && b < static_cast<int>(room->height) && tile(*room, a, b, OBSTACLELAYER) ) { addMarker(*room, a, b, noDigging); }
		}
	}
	return true;
}

bool Floor::assemble(list_t& rooms, Needs needs, const Pick& pick)
{
	if ( kit.maze ) { return assembleMaze(rooms, needs, pick); }
	if ( static_cast<int>(map.width) < kit.levelWidth() || static_cast<int>(map.height) < kit.levelHeight() )
	{
		printlog("error: level '%s' must be at least %d by %d tiles for its floor kit.", id.c_str(), kit.levelWidth(), kit.levelHeight());
		return false;
	}
	// A floor that cannot fit every doorway is still playable without the rooms behind them.
	while ( !plan(kit, needs, pick, layout) )
	{
		if ( needs.doors ) { --needs.doors; }
		else if ( !needs.guests.empty() ) { needs.guests.pop_back(); }
		else
		{
			printlog("error: floor kit '%s' has no possible layout.", id.c_str());
			return false;
		}
	}
	map_t* blank = newRoom(rooms, 1, 1, "blank");
	room = newRoom(rooms, layout.columns * kit.cell, layout.rows * kit.cell, id.c_str());
	// Floor and ceiling match the level's own, and unused cells are solid.
	for ( map_t* level : { blank, room } )
	{
		for ( int x = 0; x < static_cast<int>(level->width); ++x )
		{
			for ( int y = 0; y < static_cast<int>(level->height); ++y )
			{
				tile(*level, x, y, 0) = tile(map, 0, 0, 0);
				tile(*level, x, y, OBSTACLELAYER) = solidTile;
				tile(*level, x, y, MAPLAYERS - 1) = tile(map, 0, 0, MAPLAYERS - 1);
			}
		}
	}
	for ( int y = 0; y < layout.rows; ++y )
	{
		for ( int x = 0; x < layout.columns; ++x )
		{
			if ( !layout.at(x, y).role.empty() && !copyPiece(layout.at(x, y), x, y, pick) ) { return false; }
		}
	}
	if ( !link() ) { return false; }
	furnish(pick);
	if ( !kit.nodes.empty() ) { placeGridNodes(pick); }
	std::string shape;
	for ( const auto& cell : layout.cells ) { shape += cell.role.empty() || cell.role == "fill" ? '.' : static_cast<char>((cell.piece < 26 ? 'a' : 'A' - 26) + cell.piece); }
	printlog("floor kit '%s' planned %s with %d doors and %d rooms of its own.", id.c_str(), shape.c_str(), needs.doors, static_cast<int>(hosted.size()));
	return true;
}

// Adds the kit's props and the markers that steer the generator's random contents.
void Floor::furnish(const Pick& pick)
{
	const int width = room->width, height = room->height;
	const auto open = [&](int x, int y) { return x >= 0 && y >= 0 && x < width && y < height && !tile(*room, x, y, OBSTACLELAYER); };
	std::vector<bool> full(width * height, false), marked(width * height, false);
	steps.assign(width * height, -1);
	std::vector<int> queue;
	for ( node_t* node = room->entities->first; node; node = node->next )
	{
		const auto* entity = static_cast<Entity*>(node->element);
		const int at = tileOf(entity->x) + tileOf(entity->y) * width;
		if ( entity->sprite == blankMarker ) { marked[at] = true; }
		else if ( entity->sprite != decoration && open(at % width, at / width) ) { full[at] = true; } // no-dig markers sit on walls
		if ( entity->sprite == playerStart && queue.empty() ) { queue.push_back(at); steps[at] = 0; }
	}
	for ( size_t n = 0; n < queue.size(); ++n )
	{
		const int x = queue[n] % width, y = queue[n] / width;
		for ( int d = 0; d < 4; ++d )
		{
			const int to = x + dx[d] + (y + dy[d]) * width;
			if ( open(x + dx[d], y + dy[d]) && steps[to] < 0 ) { steps[to] = steps[queue[n]] + 1; queue.push_back(to); }
		}
	}

	for ( const auto& own : hosted ) // the generator fills these
	{
		for ( int at = 0; at < own.width * own.height; ++at ) { full[own.x + at % own.width + (own.y + at / own.width) * width] = true; }
	}

	// Props stand in corners, where they cannot close a passage.
	for ( const auto& prop : kit.props )
	{
		for ( int n = 0; n < prop.count; ++n )
		{
			std::vector<int> spots;
			for ( int at = 0; at < width * height; ++at )
			{
				const int x = at % width, y = at / width;
				if ( steps[at] <= 4 || full[at] || marked[at] ) { continue; }
				bool clear = isCorner(open, x, y);
				for ( int a = -2; a <= 2 && clear; ++a )
				{
					for ( int b = -2 + std::abs(a); b <= 2 - std::abs(a) && clear; ++b )
					{
						clear = x + a < 0 || y + b < 0 || x + a >= width || y + b >= height || !full[x + a + (y + b) * width];
					}
				}
				if ( clear ) { spots.push_back(at); }
			}
			if ( spots.empty() ) { break; }
			const int at = spots[pick(static_cast<int>(spots.size()))];
			Entity* entity = newEntity(prop.sprites[pick(static_cast<int>(prop.sprites.size()))], 1, room->entities, nullptr);
			setSpriteAttributes(entity, nullptr, nullptr);
			entity->x = at % width * 16;
			entity->y = at / width * 16;
			settle(*entity);
			if ( entity->sprite == chest )
			{
				int side = 0;
				while ( side < 3 && !open(at % width + dx[side], at / width + dy[side]) ) { ++side; }
				entity->yaw = side; // quarter turns until the level starts
			}
			full[at] = true;
			addMarker(*room, at % width, at / width); // settling can move it over the tile's edge
		}
	}

	for ( int at = 0; at < width * height; ++at )
	{
		const int x = at % width, y = at / width;
		if ( steps[at] < 0 || full[at] || marked[at] ) { continue; }
		bool hall = kit.hall > 0;
		for ( int a = -kit.hall; a <= kit.hall && hall; ++a )
		{
			for ( int b = -kit.hall; b <= kit.hall && hall; ++b ) { hall = open(x + a, y + b); }
		}
		if ( hall || steps[at] <= kit.quiet ) { addMarker(*room, x, y); }
	}
	// nothing random over an open edge
	for ( int at = 0; at < width * height && kit.openEdges; ++at )
	{
		const int x = at % width, y = at / width;
		if ( !tile(*room, x, y, 0) && open(x, y) ) { addMarker(*room, x, y); }
	}
}

void Floor::seat(int sprite, int& x, int& y, const bool* possible, const Pick& pick) const
{
	// campfire, fountain, sink, chest, headstone, table and chair
	const bool blocks = sprite == 12 || sprite == 14 || sprite == 15 || sprite == chest || sprite == 39 || sprite == 59 || sprite == 60;
	if ( !maze || !blocks ) { return; }
	// Rooms, and the last tile of a tunnel that goes nowhere: nothing has to get past there.
	std::vector<std::pair<int, int>> spots;
	for ( int a = 0; a < maze->width; ++a )
	{
		for ( int b = 0; b < maze->height; ++b )
		{
			const FloorMaze::Tile at = maze->at(a, b);
			int sides = 0;
			for ( int d = 0; d < 4; ++d ) { sides += FloorMaze::openSides(*maze, a, b) >> d & 1; }
			bool room = at == FloorMaze::Chamber;
			for ( int d = 0; d < 4 && room; ++d ) { room = maze->at(a + FloorMaze::dx[d], b + FloorMaze::dy[d]) != FloorMaze::Tight && maze->at(a + FloorMaze::dx[d], b + FloorMaze::dy[d]) != FloorMaze::Wide; }
			const bool end = at == FloorMaze::Tight && sides == 1;
			const int worldX = originX + kit.maze->x + a, worldY = originY + kit.maze->y + b;
			if ( (room || end) && possible[worldY + worldX * map.height] ) { spots.push_back({ worldX, worldY }); }
		}
	}
	if ( spots.empty() ) { return; }
	const auto spot = spots[pick(static_cast<int>(spots.size()))];
	x = spot.first;
	y = spot.second;
}

bool Floor::station(int& x, int& y) const
{
	if ( stationX < 0 ) { return false; }
	x = originX + stationX;
	y = originY + stationY;
	return true;
}

bool Floor::leavesOut(int sprite) const { return std::find(kit.leaveOut.begin(), kit.leaveOut.end(), sprite) != kit.leaveOut.end(); }

void Floor::settle(Entity& entity) const
{
	// The kit is laid out in its own room first and then copied into the level.
	const map_t& level = kitPlaced ? map : *room;
	const int left = kitPlaced ? originX : 0, top = kitPlaced ? originY : 0;
	const int x = static_cast<int>(entity.x) / 16, y = static_cast<int>(entity.y) / 16;
	const auto inside = [&](int a, int b) { return a >= left && b >= top && a < left + static_cast<int>(room->width) && b < top + static_cast<int>(room->height); };
	if ( !inside(x, y) ) { return; } // a native room, whose walls are flat
	for ( int d = 0; d < 4; ++d )
	{
		const int a = x + dx[d], b = y + dy[d];
		if ( !inside(a, b) || level.tiles[OBSTACLELAYER + b * MAPLAYERS + a * MAPLAYERS * level.height] )
		{
			entity.x -= dx[d] * kit.wallGap;
			entity.y -= dy[d] * kit.wallGap;
		}
	}
}

bool Floor::settleBreakable(Entity& entity) const
{
	const auto kind = EditorEntityData_t::colliderData.find(entity.colliderDamageTypes);
	if ( !kit.maze || kind == EditorEntityData_t::colliderData.end() ) { return true; }
	auto& data = kind->second;
	const int model = data.hasOverride("model") ? data.getOverride("model") : 0;
	if ( model <= 0 || model >= static_cast<int>(nummodels) || !models[model] ) { return true; }
	const int before = entity.colliderDecorationRotation;
	const int x = tileOf(entity.x), y = tileOf(entity.y);
	const auto wall = [&](int axis, int side)
	{
		const int a = x + (axis ? 0 : side), b = y + (axis ? side : 0);
		return a < 0 || b < 0 || a >= static_cast<int>(map.width) || b >= static_cast<int>(map.height) || tile(map, a, b, OBSTACLELAYER);
	};
	constexpr double room = 7; // from the middle of a tile; the rock of a maze's walls stands a little in front of them
	for ( int turned = 0; turned < 2; ++turned )
	{
		// where the game will stand it, in units from the middle of its tile
		static const char* const sides[] = { "east", "south", "west", "north" };
		const int dir = entity.colliderDecorationRotation;
		const double yaw = (dir + (data.hasOverride("dir_offset") ? data.getOverride("dir_offset") : 0)) * (PI / 4);
		const double c = std::abs(std::cos(yaw)), s = std::abs(std::sin(yaw));
		const double half[2] = { (models[model]->sizex * c + models[model]->sizey * s) / 2, (models[model]->sizex * s + models[model]->sizey * c) / 2 };
		double move[2] = { 0, 0 };
		bool fits = true;
		for ( int axis = 0; axis < 2; ++axis )
		{
			double at = 0;
			if ( dir >= 0 && dir < 8 && dir % 2 == 0 )
			{
				const std::string key = std::string(sides[dir / 2]) + (axis ? "_y" : "_x");
				if ( data.hasOverride(key) ) { at = data.getOverride(key) * .25; }
			}
			const double most = room - half[axis]; // how far its middle can be from the tile's
			double to = at;
			if ( wall(axis, 1) && wall(axis, -1) )
			{
				fits = fits && most > -2; // the rock of both sides may close in on it a little
				to = most > 0 ? std::max(-most, std::min(most, at)) : 0;
			}
			else if ( wall(axis, 1) ) { to = std::min(most, at); }
			else if ( wall(axis, -1) ) { to = std::max(-most, at); }
			move[axis] = to - at;
		}
		if ( fits )
		{
			entity.x += move[0];
			entity.y += move[1];
			return true;
		}
		if ( dir < 0 ) { break; }
		entity.colliderDecorationRotation = (dir + 2) % 8; // it may lie along the tunnel
	}
	entity.colliderDecorationRotation = before;
	return false;
}

bool Floor::keeps(const map_t& copied, int x, int y) const
{
	// A maze draws the walls of its guests' rooms itself, so there it works the other way round too.
	if ( &copied != room && !kit.maze ) { return false; }
	return std::any_of(hosted.begin(), hosted.end(), [&](const Hosted& own)
	{
		const int a = x - originX - own.x, b = y - originY - own.y;
		return own.placed && a >= 0 && b >= 0 && a < own.width && b < own.height;
	});
}

bool Floor::place(map_t& guest, const std::string& kind, bool first, const bool* open, int& x, int& y)
{
	const int width = map.width, height = map.height;
	if ( first )
	{
		x = y = border;
		return true;
	}
	originX = std::max(border + 1, (width - static_cast<int>(room->width)) / 2);
	originY = std::max(border, (height - static_cast<int>(room->height)) / 2);
	if ( &guest == room )
	{
		if ( kitPlaced ) { return false; }
		x = originX;
		y = originY;
		kitPlaced = true;
		return true;
	}

	if ( hosts(kind) )
	{
		const auto own = std::find_if(hosted.begin(), hosted.end(), [&](const Hosted& one) { return one.kind == kind && !one.placed; });
		list_t loaded = {};
		if ( own == hosted.end() || !loadSubRoomData(physfsFormatMapName(own->map.c_str()), &loaded) ) { return false; }
		map_t& source = *static_cast<map_t*>(static_cast<list_t*>(loaded.first->element)->first->element);
		std::swap(guest.tiles, source.tiles);
		std::swap(guest.width, source.width);
		std::swap(guest.height, source.height);
		std::swap(guest.entities, source.entities);
		std::swap(guest.creatures, source.creatures);
		std::memcpy(guest.flags, source.flags, sizeof(guest.flags));
		list_FreeAll(&loaded);
		// A maze has already cut the room's walls, wherever its tunnel comes in.
		for ( int a = 0; a < own->width && maze && static_cast<int>(guest.width) == own->width; ++a )
		{
			for ( int b = 0; b < own->height; ++b )
			{
				// a clear wall in the room's own map stays, for a counter and the like
				const bool blocked = tile(guest, a, b, OBSTACLELAYER) == clearTile && !tile(*room, own->x + a, own->y + b, OBSTACLELAYER);
				for ( int z = 0; z < MAPLAYERS; ++z ) { tile(guest, a, b, z) = tile(*room, own->x + a, own->y + b, z); }
				if ( blocked ) { tile(guest, a, b, OBSTACLELAYER) = tile(*room, own->x + a, own->y + b, OBSTACLELAYER) = clearTile; }
			}
		}
		own->placed = true;
		x = originX + own->x;
		y = originY + own->y;
		return true;
	}

	const int across = guest.width, down = guest.height;
	const auto fits = [&](int left, int top)
	{
		for ( int b = top; b < top + down; ++b )
		{
			for ( int a = left; a < left + across; ++a )
			{
				if ( a < border || b < border || a >= width - border || b >= height - border || !open[a + b * width] ) { return false; }
				if ( a >= originX && b >= originY && a < originX + static_cast<int>(room->width) && b < originY + static_cast<int>(room->height) ) { return false; }
			}
		}
		return true;
	};
	// Native rooms have a walkway around them. First look for a place where it meets a door, then
	// allow opening one wall tile of a room whose edge is closed on that side.
	for ( const bool carve : { false, true } )
	{
		for ( auto& door : doorways )
		{
			if ( door.used ) { continue; }
			const int side = door.out % 2 ? across : down;
			for ( int n = 0; n < side; ++n )
			{
				const int slide = side / 2 + (n % 2 ? -(n + 1) / 2 : n / 2);
				if ( slide < 0 || slide >= side ) { continue; }
				// The room's own tile that touches the door, then the room's corner.
				const int inX = door.out == 0 ? 0 : door.out == 2 ? across - 1 : slide;
				const int inY = door.out == 1 ? 0 : door.out == 3 ? down - 1 : slide;
				const int left = originX + door.x + dx[door.out] - inX, top = originY + door.y + dy[door.out] - inY;
				if ( tile(guest, inX, inY, OBSTACLELAYER) )
				{
					const int nextX = inX + dx[door.out], nextY = inY + dy[door.out];
					if ( !carve || nextX < 0 || nextY < 0 || nextX >= across || nextY >= down || tile(guest, nextX, nextY, OBSTACLELAYER) ) { continue; }
				}
				if ( !fits(left, top) ) { continue; }
				tile(guest, inX, inY, OBSTACLELAYER) = 0;
				door.used = true;
				x = left;
				y = top;
				guests.push_back({ x, y, across, down });
				printlog("floor kit '%s' attached '%s' at x:%d y:%d.", id.c_str(), guest.filename, x, y);
				return true;
			}
		}
	}
	printlog("warning: floor kit '%s' has no free door for '%s'.", id.c_str(), guest.filename);
	return false;
}

void Floor::closeCeilings()
{
	for ( const auto& area : guests )
	{
		for ( int a = area.x; a < area.x + area.width && kit.roomCeiling; ++a )
		{
			for ( int b = area.y; b < area.y + area.height; ++b )
			{
				int& ceiling = tile(map, a, b, MAPLAYERS - 1);
				if ( !ceiling ) { ceiling = kit.roomCeiling; }
			}
		}
	}
}

void Floor::applyPieces()
{
	if ( kit.openEdges ) { Edges::mark(); }
	for ( auto zone : zones )
	{
		zone.x += originX;
		zone.y += originY;
		PropSkins::addZone(zone);
	}
	std::vector<std::pair<std::string, FloorMaze::Face>> placed = gridNodes;
	if ( maze )
	{
		const int left = originX + kit.maze->x, top = originY + kit.maze->y;
		for ( const auto& node : maze->nodes ) { placed.push_back({ kit.nodes[node.node], { kit.maze->x + node.face.x, kit.maze->y + node.face.y, node.face.side } }); }
		// Only the walls that were planned for it can be dug.
		std::vector<bool> diggable(map.width * map.height, false);
		for ( const auto& crack : maze->cracks ) { diggable[left + crack.x + (top + crack.y) * map.width] = true; }
		for ( const auto& node : placed ) { diggable[originX + node.second.x + (originY + node.second.y) * map.width] = true; }
		for ( int x = 0; x < static_cast<int>(map.width); ++x )
		{
			for ( int y = 0; y < static_cast<int>(map.height); ++y )
			{
				if ( tile(map, x, y, OBSTACLELAYER) && !diggable[x + y * map.width] )
				{
					map.tileAttributes[OBSTACLELAYER + y * MAPLAYERS + x * MAPLAYERS * map.height] |= map_t::TILE_ATTRIBUTE_NODIG;
				}
			}
		}
		if ( kit.maze->darkPutsOut && darkmap )
		{
			for ( node_t *node = map.entities->first, *next = nullptr; node; node = next )
			{
				next = node->next;
				const auto* entity = static_cast<Entity*>(node->element);
				const int x = tileOf(entity->x) - left, y = tileOf(entity->y) - top;
				if ( entity->sprite == lightSource && x >= 0 && y >= 0 && x < maze->width && y < maze->height ) { list_RemoveNode(node); }
			}
		}
	}
	for ( const auto& node : placed )
	{
		Nodes::add(originX + node.second.x, originY + node.second.y, node.first, package().floorNodes.at(node.first),
			[](int count) { return static_cast<int>(map_rng.rand() % count); });
	}
	// The rooms the kit holds bring their own objects, which do not know about the walkways.
	for ( node_t *node = map.entities->first, *next = nullptr; node; node = next )
	{
		next = node->next;
		const auto* entity = static_cast<Entity*>(node->element);
		const std::pair<int, int> at(tileOf(entity->x) - originX, tileOf(entity->y) - originY);
		const bool holdsNode = std::any_of(gridNodes.begin(), gridNodes.end(), [&](const std::pair<std::string, FloorMaze::Face>& one) { return one.second.x == at.first && one.second.y == at.second; });
		if ( entity->sprite == noDigging && (holdsNode || std::find(walkways.begin(), walkways.end(), at) != walkways.end()) ) { list_RemoveNode(node); }
	}
	for ( const auto& own : pieceRules )
	{
		for ( int x = originX + own.x; x < originX + own.x + own.width; ++x )
		{
			for ( int y = originY + own.y; y < originY + own.y + own.height; ++y )
			{
				const int at = x + y * map.width;
				if ( own.traps ) { map.trapexcludelocations[at] = true; }
				if ( own.monsters ) { map.monsterexcludelocations[at] = true; }
				if ( own.loot ) { map.lootexcludelocations[at] = true; }
			}
		}
	}
}

void Floor::scan()
{
	scanned = true;
	taken.assign(map.width * map.height, false);
	noTrap.assign(map.width * map.height, false);
	lights.clear();
	for ( node_t* node = map.entities->first; node; node = node->next )
	{
		const auto* entity = static_cast<Entity*>(node->element);
		const int x = tileOf(entity->x), y = tileOf(entity->y);
		if ( x < 0 || y < 0 || x >= static_cast<int>(map.width) || y >= static_cast<int>(map.height) ) { continue; }
		if ( entity->sprite == blankMarker ) { noTrap[x + y * map.width] = true; }
		if ( entity->sprite != blankMarker && entity->sprite != decoration ) { taken[x + y * map.width] = true; }
		if ( entity->sprite == lightSource ) { lights.push_back({ x, y }); }
	}
}

bool Floor::trapFits(int x, int y, int side)
{
	if ( !scanned ) { scan(); }
	const int width = room->width, height = room->height;
	const auto& rules = kit.traps;
	const auto inRoom = [&](int a, int b) { return a >= originX && b >= originY && a < originX + width && b < originY + height; };
	for ( int across = -rules.width / 2; across <= rules.width / 2; ++across )
	{
		for ( int ahead = 0; ahead <= rules.reach; ++ahead )
		{
			const int a = x + dx[side] * ahead - dy[side] * across, b = y + dy[side] * ahead + dx[side] * across;
			if ( !inRoom(a, b) || (tile(map, a, b, OBSTACLELAYER) != 0) != (ahead == 0) ) { return false; }
			// Nothing hangs on a drop that only looks open, or on a wall that a piece keeps clear.
			if ( !ahead && (tile(map, a, b, OBSTACLELAYER) == clearTile || noTrap[a + b * map.width]) ) { return false; }
			// A maze traps its tunnels, a grid its route pieces.
			if ( maze )
			{
				const FloorMaze::Tile at = maze->at(a - originX - kit.maze->x, b - originY - kit.maze->y);
				if ( ahead && at != FloorMaze::Tight && at != FloorMaze::Wide ) { return false; }
				// Timber would stand in the trap's own scenery.
				if ( ahead && std::count(props.begin(), props.end(), std::make_pair(a - originX - kit.maze->x, b - originY - kit.maze->y)) ) { return false; }
			}
			else if ( layout.at((a - originX) / kit.cell, (b - originY) / kit.cell).role != "path" ) { return false; }
			if ( ahead && (taken[a + b * map.width] || steps[a - originX + (b - originY) * width] <= kit.quiet) ) { return false; }
		}
	}
	if ( rules.light <= 0 ) { return true; }
	const double toX = x + dx[side] * 2, toY = y + dy[side] * 2;
	return std::any_of(lights.begin(), lights.end(), [&](const std::pair<int, int>& light)
	{
		const double goX = toX - light.first, goY = toY - light.second, length = std::sqrt(goX * goX + goY * goY);
		if ( length > rules.light ) { return false; }
		for ( double at = 0; at < length; at += .25 )
		{
			if ( tile(map, static_cast<int>(light.first + .5 + goX * at / length), static_cast<int>(light.second + .5 + goY * at / length), OBSTACLELAYER) ) { return false; }
		}
		return true;
	});
}

bool Floor::platesWork(int x, int y, int side, bool arrow) const
{
	// The generator stops wiring at a tile without traps and, for boulders, at a pit.
	for ( int n = 1; n <= lastPlate(arrow); ++n )
	{
		const int a = x + dx[side] * n, b = y + dy[side] * n;
		if ( map.trapexcludelocations[a + b * map.width] || (!arrow && !tile(map, a, b, 0)) ) { return false; }
	}
	return true;
}

void Floor::dressTrap(int x, int y, int side, bool arrow)
{
	const auto& rules = kit.traps;
	const auto& piece = art(arrow);
	const auto decorate = [&](int model, int height, double out)
	{
		Entity* entity = newEntity(decoration, 1, map.entities, nullptr);
		setSpriteAttributes(entity, nullptr, nullptr);
		entity->x = x * 16;
		entity->y = y * 16;
		entity->floorDecorationModel = model;
		// Trap models are authored facing south.
		entity->floorDecorationRotation = (side + 3) % 4 * 2;
		entity->floorDecorationHeightOffset = height;
		entity->floorDecorationXOffset = static_cast<Sint32>(std::lround(dx[side] * out * 4));
		entity->floorDecorationYOffset = static_cast<Sint32>(std::lround(dy[side] * out * 4));
	};
	decorate(piece.model, piece.height, piece.out);
	for ( int n = piece.firstPlate; n <= piece.lastPlate; ++n ) { decorate(rules.plateModel, rules.plateHeight, n * 16); }
	for ( int across = -rules.width / 2; across <= rules.width / 2; ++across )
	{
		for ( int ahead = 0; ahead <= rules.reach; ++ahead )
		{
			const int a = x + dx[side] * ahead - dy[side] * across, b = y + dy[side] * ahead + dx[side] * across;
			taken[a + b * map.width] = true;
			if ( across && ahead ) { addMarker(map, a, b); }
		}
	}
}
}
}
