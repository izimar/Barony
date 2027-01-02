#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <rapidjson/document.h>
#include "FloorMaze.hpp"

// A floor kit builds a level from a grid of square map pieces that join through the middle of
// their sides. The package describes the kit; this file reads it and plans layouts. It has no
// engine dependencies, so the content probe can test it. FloorKitBuild.cpp turns a plan into a map.
namespace Overhaul {
namespace FloorKit {
// Directions are east, south, west, north. An opening mask has one bit for each.
constexpr int dx[] = { 1, 0, -1, 0 };
constexpr int dy[] = { 0, 1, 0, -1 };

struct Piece
{
	std::string id;    // maps/<kit>/<id>_<turn>.lmp, one file for each quarter turn it is used in
	std::string role;  // start, exit, path, door, fill or a side role named by the kit
	int open = 0;      // openings before turning
	int view = 0;      // closed sides that must not have a room behind them, before turning
	int weight = 1;    // how often it is picked among the pieces that fit
	bool lit = false;  // also has <id>_<turn>_lit.lmp for stretches that need a light
};

struct Prop
{
	int count = 0;
	std::vector<int> sprites; // one is picked at random each time
};

// Scenery around a native trap. Distances are in map units from the middle of the trap's wall tile.
struct TrapArt
{
	int model = 0; // a scenery reference, 0 when the kit has no art and so no such trap
	double out = 0;
	int height = 0; // quarter units above the floor
	int firstPlate = 1;
	int lastPlate = 1; // tiles from the wall
};

struct Traps
{
	int width = 3;  // straight wall needed, in tiles
	int reach = 5;  // open floor needed in front of it
	double light = 0; // farthest light source with a clear line, 0 to allow dark spots
	int plateModel = 0;
	int plateHeight = 0;
	TrapArt boulder, arrow;
};

// A side piece that now and then takes the place of another, such as a room behind rock.
struct RareSide
{
	std::string role;
	std::string insteadOf;
	int percent = 0; // of floors
};

// An object drawn into the pieces of a role that is only there some of the time.
struct Chance
{
	std::string role;
	int sprite = 0;
	int percent = 0; // of those objects
};

// A native room that is drawn as one of the kit's own side pieces instead of being attached to a door.
struct Guest
{
	std::string kind; // secret, shop or treasure
	std::string role;
	bool rim = false; // only on the grid's edge, with its back to the outside
};

// Side pieces drawn from a weighted bag, so a floor can have two of one kind and none of another.
struct Mix
{
	struct Role { std::string role; int weight = 1; int most = 1; };
	int least = 0, most = 0;
	std::vector<Role> roles;
};

// Side pieces that stand next to each other and face the same way are joined by a walkway.
struct Links
{
	struct Art { int model = 0; int height = 0; double out = 0; }; // out is measured from the middle of the piece
	std::vector<std::string> roles;
	int firstRow = 0, lastRow = 0; // tiles from the back of the piece
	int shortest = 0; // percent of the way to the exit that must remain
	Art open, closed; // the walkway, and the edge of a side without one
};

// The other kind of kit: one fixed map, frame.lmp, with a maze filling part of it.
struct MazeKit
{
	struct Part { std::string id; int x = 0, y = 0; }; // a small map laid over the frame
	struct Choice { int weight = 1; std::vector<int> parts; };
	struct Model { int model = 0; int height = 0; };
	struct Art
	{
		std::string on;   // a shape of tunnel tile, join, track, trail, crack or span
		int width = 0;    // 1 tight, 2 wide, 3 room, 0 any
		int step = 0;     // how far along a tunnel that trails off, 0 any
		int percent = 100;
		int most = 0;     // on one floor, 0 for any number
		std::vector<Model> models; // one is picked
		std::string stamp;         // a one tile map whose objects are placed
	};
	FloorMaze::Settings settings;
	int x = 0, y = 0; // of the maze in the frame
	std::vector<Part> parts;
	std::vector<Choice> choices;
	std::vector<Art> art;
	std::string door, key; // one tile maps for the locked room's door, one per side, and its key
	bool darkPutsOut = false; // a dark floor has no lights in the maze
	Model doorLeaf; // drawn in place of the locked door's native leaf and frame
};

struct Kit
{
	std::shared_ptr<const MazeKit> maze; // null for a kit of grid pieces
	std::vector<std::string> nodes;      // reward nodes placed on the floor
	int columns = 0, rows = 0, cell = 0;
	int routeMin = 0, routeMax = 0, bends = 0;
	std::vector<std::string> sides; // side pieces in order of importance
	int minSides = 0;
	int sidesPerPath = 1; // side pieces one path piece can lead to
	bool outerEnds = false; // the start and exit have their backs to the outside
	bool openEdges = false; // players can step off tiles that have no floor, and die
	std::vector<Guest> guests;
	Mix mix;
	Links links;
	std::vector<RareSide> rareSides;
	std::vector<Chance> chances;
	std::vector<int> leaveOut; // furnishings the generator may not add to the floor
	std::vector<std::string> litRoles; // pieces besides the path whose maps always hold a light
	int darkStretch = 0; // path pieces in a row before one is lit, 0 for never
	int quiet = 0;       // steps from the start kept free of random contents and traps
	int hall = 0;        // tiles with this much open floor on every side stay clear, 0 for off
	std::string rooms;   // level set whose treasure rooms this floor uses
	int wallGap = 0;     // units the scenery stands in front of its walls
	int roomCeiling = 0; // ceiling tile for shops and other native rooms that have none
	std::vector<Piece> pieces;
	std::vector<Prop> props;
	Traps traps;
	// Smallest level the kit fits in, with the generator's own margin and the blank start tile.
	int levelWidth() const { return columns * cell + 3; }
	int levelHeight() const { return rows * cell + 2; }
	const Guest* guest(const std::string& kind) const
	{
		for ( const auto& one : guests ) { if ( one.kind == kind ) { return &one; } }
		return nullptr;
	}
};

struct Cell
{
	std::string role; // empty when unused
	int mask = 0;
	int piece = -1;
	int turn = 0;
	int out = -1; // doors: the side a native room is attached to
	int links = 0; // sides joined to a neighbor by a walkway
	std::string guest; // kind of native room this piece holds
	bool light = false;
};

struct Plan
{
	int columns = 0, rows = 0;
	std::vector<Cell> cells;
	Cell& at(int x, int y) { return cells[x + y * columns]; }
	const Cell& at(int x, int y) const { return cells[x + y * columns]; }
	bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < columns && y < rows; }
};

// Returns a number from 0 to below its argument. Every peer must use the same seeded source.
using Pick = std::function<int(int)>;

// A corner has walls on two sides that meet, and the tile between its open sides is open too. An
// object there can always be walked around, unlike one in a passage a single tile wide.
template<typename Open> bool isCorner(const Open& open, int x, int y)
{
	for ( int d = 0; d < 4; ++d )
	{
		const int e = (d + 1) % 4, back = (d + 2) % 4, side = (d + 3) % 4;
		if ( open(x + dx[d], y + dy[d]) && open(x + dx[e], y + dy[e]) && !open(x + dx[back], y + dy[back])
			&& !open(x + dx[side], y + dy[side]) && open(x + dx[d] + dx[e], y + dy[d] + dy[e]) ) { return true; }
	}
	return false;
}

inline int turned(int mask, int turns) { return (mask << turns | mask >> (4 - turns)) & 15; }

// Native rooms the generator wants on this floor.
struct Needs
{
	int doors = 0; // rooms attached outside the grid, by side pieces on the rim
	std::vector<std::string> guests; // kinds that the kit draws itself, most important first
};

bool read(const rapidjson::Value& value, Kit& kit, std::string& error);
bool plan(const Kit& kit, const Needs& needs, const Pick& pick, Plan& result);
}
}
