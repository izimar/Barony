#include "FloorKitBuild.hpp"

#include "../entity.hpp"
#include "../files.hpp"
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
constexpr int noDigging = 216;
constexpr int solidTile = 20;
constexpr int clearTile = 246; // blocks the way, but not sight or light
constexpr int border = 2; // tiles the generator keeps free at the map's edge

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

std::unique_ptr<Floor> Floor::find(const std::string& levelset)
{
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
		for ( int x = 0; x < kit.cell; ++x )
		{
			for ( int y = 0; y < kit.cell; ++y )
			{
				for ( int z = 0; z < MAPLAYERS; ++z ) { tile(*room, left + x, top + y, z) = tile(source, x, y, z); }
			}
		}
		if ( !cell.guest.empty() ) { hosted.push_back({ cell.guest, name, left, top, false }); }
		for ( node_t* node = source.entities->first; node && cell.guest.empty(); node = node->next )
		{
			auto* from = static_cast<Entity*>(node->element);
			bool kept = true;
			for ( const auto& chance : kit.chances )
			{
				if ( chance.role == cell.role && chance.sprite == from->sprite && pick(100) >= chance.percent ) { kept = false; }
			}
			if ( !kept ) { continue; }
			Entity* to = newEntity(from->sprite, 1, room->entities, nullptr);
			// Stats are only found on monsters, and a map sets no behavior.
			if ( checkSpriteType(from->sprite) == 1 && multiplayer != CLIENT ) { from->behavior = &actMonster; }
			setSpriteAttributes(to, from, from);
			// Scripts count tiles from the corner of their own piece. The generator adds the kit's place.
			to->mapGenerationRoomX = left;
			to->mapGenerationRoomY = top;
			to->x = from->x + left * 16;
			to->y = from->y + top * 16;
		}
		const Rules own{ left, top, source.flags[MAP_FLAG_DISABLETRAPS] == 1, source.flags[MAP_FLAG_DISABLEMONSTERS] == 1, source.flags[MAP_FLAG_DISABLELOOT] == 1 };
		if ( own.traps || own.monsters || own.loot ) { pieceRules.push_back(own); }
		if ( cell.out >= 0 )
		{
			doorways.push_back({ left + middle + dx[cell.out] * middle, top + middle + dy[cell.out] * middle, cell.out, false });
		}
	}
	list_FreeAll(&loaded);
	return ok;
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
		for ( int at = 0; at < kit.cell * kit.cell; ++at ) { full[own.x + at % kit.cell + (own.y + at / kit.cell) * width] = true; }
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

bool Floor::keeps(const map_t& copied, int x, int y) const
{
	if ( &copied != room ) { return false; }
	return std::any_of(hosted.begin(), hosted.end(), [&](const Hosted& own)
	{
		const int a = x - originX - own.x, b = y - originY - own.y;
		return own.placed && a >= 0 && b >= 0 && a < kit.cell && b < kit.cell;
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
	// The rooms the kit holds bring their own objects, which do not know about the walkways.
	for ( node_t *node = map.entities->first, *next = nullptr; node; node = next )
	{
		next = node->next;
		const auto* entity = static_cast<Entity*>(node->element);
		const std::pair<int, int> at(tileOf(entity->x) - originX, tileOf(entity->y) - originY);
		if ( entity->sprite == noDigging && std::find(walkways.begin(), walkways.end(), at) != walkways.end() ) { list_RemoveNode(node); }
	}
	for ( const auto& own : pieceRules )
	{
		for ( int x = originX + own.x; x < originX + own.x + kit.cell; ++x )
		{
			for ( int y = originY + own.y; y < originY + own.y + kit.cell; ++y )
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
			if ( layout.at((a - originX) / kit.cell, (b - originY) / kit.cell).role != "path" ) { return false; }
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
