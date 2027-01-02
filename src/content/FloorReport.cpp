#include "../main.hpp"
#include "../game.hpp"
#include "../entity.hpp"
#include "../stat.hpp"
#include "../monster.hpp"
#include "../player.hpp"
#include "../mod_tools.hpp"
#include "../magic/magic.hpp"
#include "Scenery.hpp"
#include "SceneryLoader.hpp"
#include "Edges.hpp"
#include "NodeSpots.hpp"
#include "FloorKitBuild.hpp"
#include "FloorReport.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Overhaul {
namespace FloorReport {
namespace {
std::vector<int> floors;
int count = 16;
std::string output = "floor-report.jsonl";
bool layouts = false;
size_t floorIndex = 0;
int run = 0;
bool requested = false; // a level change of ours is under way or done
Uint32 readyAt = 0;

bool wall(int x, int y)
{
	return x < 0 || y < 0 || x >= static_cast<int>(map.width) || y >= static_cast<int>(map.height)
		|| map.tiles[OBSTACLELAYER + y * MAPLAYERS + x * MAPLAYERS * map.height];
}

bool floorTile(int x, int y)
{
	return !wall(x, y) && map.tiles[y * MAPLAYERS + x * MAPLAYERS * map.height];
}

// Tiles that can be walked to from the start. Doors and gates stand on open tiles, so they count as open.
std::vector<char> reachable(int startX, int startY)
{
	std::vector<char> seen(map.width * map.height, 0);
	std::vector<std::pair<int, int>> next;
	auto visit = [&](int x, int y) {
		if ( !floorTile(x, y) || seen[x + y * map.width] ) { return; }
		seen[x + y * map.width] = 1;
		next.emplace_back(x, y);
	};
	visit(startX, startY);
	while ( !next.empty() )
	{
		const auto at = next.back();
		next.pop_back();
		visit(at.first + 1, at.second);
		visit(at.first - 1, at.second);
		visit(at.first, at.second + 1);
		visit(at.first, at.second - 1);
	}
	return seen;
}

const char* kind(const Entity& entity)
{
	const auto b = entity.behavior;
	if ( b == &actItem ) { return "items"; }
	if ( b == &actGoldBag ) { return "gold"; }
	if ( b == &actChest ) { return "chests"; }
	if ( b == &actWorkbench ) { return "workbenches"; }
	if ( b == &actCauldron ) { return "cauldrons"; }
	if ( b == &::actColliderDecoration ) { return "breakables"; }
	if ( b == &actFountain ) { return "fountains"; }
	if ( b == &actSink ) { return "sinks"; }
	if ( b == &actHeadstone ) { return "headstones"; }
	if ( b == &actCampfire ) { return "campfires"; }
	if ( b == &actFurniture ) { return "furniture"; }
	if ( b == &actBoulderTrap || b == &actBoulderTrapEast || b == &actBoulderTrapWest
		|| b == &actBoulderTrapNorth || b == &actBoulderTrapSouth ) { return "boulder_traps"; }
	if ( b == &actArrowTrap ) { return "arrow_traps"; }
	if ( b == &actSpearTrap ) { return "spear_traps"; }
	if ( b == &actMagicTrap ) { return "magic_traps"; }
	if ( b == &actSummonTrap ) { return "summon_traps"; }
	if ( b == &actSwitch || b == &actSwitchWithTimer ) { return "levers"; }
	if ( b == &actGate ) { return "gates"; }
	if ( b == &actDoor ) { return "doors"; }
	if ( b == &actWorkbench ) { return "workbenches"; }
	if ( b == &actCauldron ) { return "cauldrons"; }
	if ( b == &actDaedalusShrine ) { return "shrines"; }
	return nullptr;
}

bool isExit(const Entity& entity)
{
	return entity.behavior == &actLadder || entity.behavior == &actPortal
		|| entity.behavior == &actCustomPortal || entity.behavior == &actWinningPortal;
}

std::string quoted(const std::string& text)
{
	std::string result = "\"";
	for ( const char c : text )
	{
		if ( c == '"' || c == '\\' ) { result += '\\'; }
		if ( static_cast<unsigned char>(c) >= 32 ) { result += c; }
	}
	return result + '"';
}

std::string object(const std::map<std::string, int>& values)
{
	std::string result = "{";
	for ( const auto& value : values )
	{
		if ( result.size() > 1 ) { result += ','; }
		result += quoted(value.first) + ':' + std::to_string(value.second);
	}
	return result + '}';
}

// The tiles and scenery of the floor, for scripts/voxel/FloorCheck.cs. A tile is its floor, wall and ceiling;
// a model is its slot, middle, turn in eighths, height in quarters and the side that keeps it there.
// A thing is anything else that stands there with a model of its own: its name, sprite, middle, height, turn
// and size, then once for each sprite the cells its model fills.
void writeLayout(int floor)
{
	const std::string path = output + "." + std::to_string(floor) + "-" + std::to_string(run) + ".layout";
	FILE* file = fopen(path.c_str(), "wb");
	if ( !file ) { return; }
	fprintf(file, "size %u %u\n", map.width, map.height);
	if ( players[0] && players[0]->entity )
	{
		fprintf(file, "start %d %d\n", static_cast<int>(players[0]->entity->x) / 16, static_cast<int>(players[0]->entity->y) / 16);
	}
	for ( int y = 0; y < static_cast<int>(map.height); ++y )
	{
		for ( int x = 0; x < static_cast<int>(map.width); ++x )
		{
			const int at = y * MAPLAYERS + x * MAPLAYERS * map.height;
			fprintf(file, "tile %d %d %d %d %d\n", x, y, map.tiles[at], map.tiles[at + OBSTACLELAYER], map.tiles[at + MAPLAYERS - 1]);
		}
	}
	std::set<int> shapes;
	for ( node_t* node = map.entities->first; node; node = node->next )
	{
		Entity& entity = *static_cast<Entity*>(node->element);
		if ( !Scenery::isModel(entity.sprite) )
		{
			if ( entity.behavior == &actMonster && entity.getStats() )
			{
				fprintf(file, "monster %s %.2f %.2f %d\n", monstertypename[entity.getStats()->type], entity.x, entity.y, static_cast<int>(entity.sizex));
			}
			// Monsters move, and things lying flat are too small to matter.
			if ( entity.behavior == &actMonster || entity.flags[INVISIBLE] || entity.flags[SPRITE]
				|| entity.sprite < 0 || entity.sprite >= static_cast<int>(nummodels) || !models[entity.sprite]
				|| std::abs(entity.pitch) > .01 || std::abs(entity.roll) > .01 ) { continue; }
			const voxel_t& shape = *models[entity.sprite];
			if ( shapes.insert(entity.sprite).second )
			{
				std::string cells(static_cast<size_t>(shape.sizex) * shape.sizey * shape.sizez, '0');
				for ( size_t n = 0; n < cells.size(); ++n ) { if ( shape.data[n] != 255 ) { cells[n] = '1'; } }
				fprintf(file, "shape %d %d %d %d %s\n", entity.sprite, shape.sizex, shape.sizey, shape.sizez, cells.c_str());
			}
			const char* name = kind(entity);
			fprintf(file, "thing %s %d %.2f %.2f %.2f %.4f %.2f %.2f %.2f %.3f %.3f %.3f\n", name ? name : "unnamed", entity.sprite,
				entity.x, entity.y, entity.z, entity.yaw, entity.focalx, entity.focaly, entity.focalz,
				entity.scalex, entity.scaley, entity.scalez);
			continue;
		}
		fprintf(file, "model %d %.2f %.2f %d %d\n", entity.sprite - Scenery::models().first, entity.x, entity.y,
			static_cast<int>(std::lround(entity.yaw / (PI / 4))), static_cast<int>(std::lround((7.5 - entity.z) * 4)));
	}
	fclose(file);
}

void record(int floor)
{
	if ( layouts ) { writeLayout(floor); }
	std::map<std::string, int> counts, monsters, scenery;
	std::vector<char> seen(map.width * map.height, 0);
	if ( players[0] && players[0]->entity )
	{
		seen = reachable(static_cast<int>(players[0]->entity->x) / 16, static_cast<int>(players[0]->entity->y) / 16);
	}
	auto near = [&](int x, int y) {
		for ( int u = x - 1; u <= x + 1; ++u )
		{
			for ( int v = y - 1; v <= y + 1; ++v )
			{
				if ( u >= 0 && v >= 0 && u < static_cast<int>(map.width) && v < static_cast<int>(map.height)
					&& seen[u + v * map.width] ) { return true; }
			}
		}
		return false;
	};
	SceneryLoader::upload(); // nothing may have been drawn yet
	long long rectangles = 0;
	std::set<int> models;
	bool exitReachable = false;
	int inWalls = 0, lockedDoors = 0, overDrop = 0;
	Nodes::report(counts);
	for ( const auto& value : FloorKit::lastBuild() ) { counts[value.first] = value.second; }
	for ( node_t* node = map.entities->first; node; node = node->next )
	{
		Entity& entity = *static_cast<Entity*>(node->element);
		const int x = static_cast<int>(entity.x) / 16;
		const int y = static_cast<int>(entity.y) / 16;
		// Memory pays for each model once, however often the floor places it.
		if ( Scenery::isModel(entity.sprite) && models.insert(entity.sprite).second )
		{
			rectangles += polymodels[entity.sprite].numfaces / 2;
		}
		if ( isExit(entity) )
		{
			++counts["exits"];
			exitReachable = exitReachable || near(x, y);
		}
		// anything placed past an open edge
		if ( (entity.behavior == &actMonster || entity.behavior == &actItem || entity.behavior == &actGoldBag || entity.behavior == &actChest
			|| entity.behavior == &::actColliderDecoration) && Edges::over(entity.x, entity.y) ) { ++overDrop; }
		if ( entity.behavior == &actMonster )
		{
			if ( const Stat* stats = entity.getStats() )
			{
				++monsters[getMonsterLocalizedName(stats->type)];
				++counts["monsters"];
				if ( wall(x, y) ) { ++inWalls; }
			}
			continue;
		}
		if ( const char* name = kind(entity) )
		{
			++counts[name];
			if ( entity.behavior == &actGoldBag ) { counts["gold_value"] += entity.goldAmount; }
			if ( entity.behavior == &actDoor && entity.doorLocked ) { ++lockedDoors; }
			if ( (entity.behavior == &actItem || entity.behavior == &actGoldBag || entity.behavior == &actChest)
				&& wall(x, y) ) { ++inWalls; }
		}
	}
	counts["locked_doors"] = lockedDoors;
	if ( overDrop ) { counts["over_drop"] = overDrop; }

	FILE* file = fopen(output.c_str(), "ab");
	if ( !file )
	{
		printlog("[FloorReport] cannot write %s", output.c_str());
		mainloop = 0;
		return;
	}
	fprintf(file, "{\"floor\":%d,\"run\":%d,\"map\":%s,\"seed\":%u,\"width\":%u,\"height\":%u,"
		"\"dark\":%s,\"minotaur\":%s,\"exit_reachable\":%s,\"in_walls\":%d,"
		"\"scenery_models\":%d,\"scenery_rectangles\":%lld,\"counts\":%s,\"monsters\":%s}\n",
		floor, run, quoted(map.name).c_str(), static_cast<unsigned>(mapseed), map.width, map.height,
		darkmap ? "true" : "false", minotaurlevel ? "true" : "false", exitReachable ? "true" : "false", inWalls,
		static_cast<int>(models.size()), rectangles, object(counts).c_str(), object(monsters).c_str());
	fclose(file);
}
}

bool argument(const char* text)
{
	if ( !strncmp(text, "-floorreport=", 13) )
	{
		floors.clear();
		for ( const char* at = text + 13; *at; )
		{
			char* end = nullptr;
			const long floor = strtol(at, &end, 10);
			if ( end == at ) { break; }
			if ( floor > 0 ) { floors.push_back(static_cast<int>(floor)); }
			at = *end ? end + 1 : end;
		}
		return true;
	}
	if ( !strncmp(text, "-floorcount=", 12) )
	{
		count = std::max(1, atoi(text + 12));
		return true;
	}
	if ( !strcmp(text, "-floorlayout") )
	{
		layouts = true;
		return true;
	}
	if ( !strncmp(text, "-floorout=", 10) )
	{
		output = text + 10;
		return true;
	}
	return false;
}

void tick()
{
	if ( floors.empty() || intro ) { return; }
	godmode = true;
	if ( loading || loadnextlevel )
	{
		readyAt = 0;
		return;
	}
	if ( !readyAt )
	{
		readyAt = SDL_GetTicks() + 300; // let the level finish setting up
		return;
	}
	if ( SDL_GetTicks() < readyAt ) { return; }
	readyAt = 0;
	if ( requested )
	{
		record(floors[floorIndex]);
		if ( ++run >= count )
		{
			run = 0;
			if ( ++floorIndex >= floors.size() )
			{
				floors.clear();
				mainloop = 0;
				return;
			}
		}
	}
	if ( !requested )
	{
		// Each game also draws which floors get treasure rooms and stations. Fix that too.
		uniqueGameKey = 1;
		treasure_room_generator.init();
		mimic_generator.init();
	}
	requested = true;
	secretlevel = false;
	currentlevel = floors[floorIndex] - 1; // the level change adds one
	// One seed for each floor and run, so that reports repeat and can be compared.
	forceMapSeed = static_cast<Uint32>(floors[floorIndex] * 100003 + run * 7919 + 1);
	loadnextlevel = true;
}
}
}
