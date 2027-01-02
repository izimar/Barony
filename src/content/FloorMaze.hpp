#pragma once

#include <functional>
#include <string>
#include <vector>

// The maze of a floor kit: crooked tunnels on a tile map, with loops, rooms at some ends and
// nothing at others, walls that can be dug through and spots for reward nodes. It has no engine
// dependencies, so the content probe can test it over many seeds.
namespace Overhaul {
namespace FloorMaze {
// Directions are east, south, west, north, as in FloorKit.
constexpr int dx[] = { 1, 0, -1, 0 };
constexpr int dy[] = { 0, 1, 0, -1 };

// Returns a number from 0 to below its argument.
using Pick = std::function<int(int)>;

struct Room
{
	std::string role;
	int percent = 100; // of floors, ignored for native rooms the generator asks for
	bool guest = false; // only when the generator wants it
	bool locked = false; // one way in, behind a door whose key lies outside
};

struct Settings
{
	int width = 0, height = 0; // of the maze, in tiles
	int columns = 0, rows = 0, spacing = 6; // grid of points the tunnels join
	int drop = 0;  // percent of points left out
	int loops = 0; // joins beyond those needed to connect everything
	int side = 0;  // side of the area the entrances are on
	// One list for each entrance, of the grid rows (or columns) it may use.
	std::vector<std::vector<int>> entrances;
	std::vector<int> wide; // percent chance that the route from each entrance to the next is 2 tiles wide
	int tracks = 0; // percent of straight wide tunnels that get tracks
	int roomWidth = 5, roomHeight = 4;
	std::vector<Room> rooms;
	int deadEnds = 0;   // tunnel ends that must be left after the rooms
	int trailOff = 0;   // tiles those ends may run on
	int shortcutLeast = 0, shortcutMost = 0, shortcutSaves = 18;
	int hiddenLeast = 0, hiddenMost = 0;
	// The walk through the maze from each entrance to the next has at least this many tiles and turns.
	int detourSteps = 0, detourTurns = 0;
	int apart = 9; // tiles between dug walls and nodes
	int clear = 0; // tiles next to the entrance side kept free of rooms, dug walls and nodes
	int tries = 200;
	unsigned fallback = 1; // seed of a layout used when every try fails
};

// A kind of reward node and how many of it this floor wants.
struct Wanted
{
	int node = 0;
	int count = 0;
};

enum Tile : unsigned char
{
	Rock = 0,
	Tight = 1,
	Wide = 2,
	Chamber = 3,
	Cracked = 4, // solid until dug
	Hidden = 5   // open, but only reached by digging
};

struct Spot { int x = 0, y = 0; };
// A wall tile seen from the tunnel in direction side.
struct Face { int x = 0, y = 0, side = 0; };
struct NodeSpot { int node = 0; Face face; };
struct Chosen { std::string role; int x = 0, y = 0; }; // top left corner
struct Track { Spot from, to; };

struct Layout
{
	int width = 0, height = 0;
	std::vector<unsigned char> tiles;
	std::vector<int> trail; // 1 and up on the tiles of a tunnel that goes nowhere, further is higher
	std::vector<Spot> mouths; // the tile of each entrance on the edge of the area, the upper of two
	std::vector<Chosen> rooms;
	std::vector<Track> tracks;
	std::vector<Face> cracks;
	std::vector<NodeSpot> nodes;
	bool hasDoor = false;
	Face door; // side is the way out of the room
	Spot key;
	int shortcuts = 0, hidden = 0;
	int refused = 0;       // layouts drawn and thrown away before this one
	bool fellBack = false; // the fallback seed was used

	Tile at(int x, int y) const
	{
		return x < 0 || y < 0 || x >= width || y >= height ? Rock : static_cast<Tile>(tiles[x + y * width]);
	}
	// Whether the tile is open floor before anything is dug.
	bool open(int x, int y) const { const Tile t = at(x, y); return t != Rock && t != Cracked; }
	// Walking distance from a tile to every open tile, -1 where it cannot be reached.
	std::vector<int> distances(int x, int y) const;
};

// Empty when the settings make sense.
std::string check(const Settings& settings);
// rooms holds indices into settings.rooms. False only when even the fallback seed gives no layout.
bool plan(const Settings& settings, const std::vector<int>& rooms, const std::vector<Wanted>& nodes, const Pick& pick, Layout& result);
// The shape of the open tiles around one: a bit for each side. The art is chosen by it.
int openSides(const Layout& layout, int x, int y);
}
}
