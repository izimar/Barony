#pragma once

#include "FloorKit.hpp"
#include "PropSkins.hpp"
#include "../main.hpp"
#include <memory>

class Entity;

// Runs a floor kit inside generateDungeon. The kit supplies the rooms and says where native ones
// attach; monsters, loot, traps and everything else stay with the native generator.
namespace Overhaul {
namespace FloorKit {
// What the last floor built by a kit chose, for the floor report. Empty when no kit built it.
const std::map<std::string, int>& lastBuild();
// Whether a loaded model is the leaf of a kit's locked door. Clients only learn a door's model.
bool isDoorLeaf(int model);

class Floor
{
public:
	// Null when the package has no kit named after the level set.
	static std::unique_ptr<Floor> find(const std::string& levelset);

	const char* treasureSet() const { return kit.rooms.c_str(); }
	// Plans the floor and adds its two rooms to the list: a blank start room, which the generator
	// leaves empty, and the whole kit as one room.
	bool assemble(list_t& rooms, Needs needs, const Pick& pick);
	// True when the kit draws this kind of native room itself: secret, shop or treasure.
	bool hosts(const std::string& kind) const { return kit.guest(kind) != nullptr; }
	// Chooses where a room goes. Rooms from outside the kit are attached to a free door. A room that the
	// kit draws itself gets the contents of the kit's own map.
	bool place(map_t& room, const std::string& kind, bool first, const bool* open, int& x, int& y);
	// Moves a furnishing that would block a narrow tunnel to a room or the end of a tunnel.
	// Maze floors are dressed tile by tile, so their scenery leaves a tile free for what the floor generator places.
	bool openUnderScenery(const Entity& entity) const;
	void seat(int sprite, int& x, int& y, const bool* possible, const Pick& pick) const;
	// The middle of the kit's own station room, when this floor has one.
	bool station(int& x, int& y) const;
	// The kit is copied over the rooms it holds. Their objects have to stay.
	bool keeps(const map_t& copied, int x, int y) const;
	// Native rooms have gaps in the ceiling that would show the sky. Call once their contents are chosen.
	void closeCeilings();
	// Carries each piece's own settings into the level. Call once every room is in place.
	void applyPieces();

	// Moves an object clear of scenery that stands in front of the walls beside it. It can cross the
	// tile's edge, so find its tile with tileOf.
	void settle(Entity& entity) const;
	// Moves a barrel, crate or the like out of the walls it backs onto, by the size of its model. Only in a maze
	// kit. Call once its kind is known. False, and nothing done, if it is wider than its tunnel.
	bool settleBreakable(Entity& entity) const;
	// Whether the kit wants none of this furnishing from the generator.
	bool leavesOut(int sprite) const;
	static int tileOf(double position) { return static_cast<int>(position + 8) / 16; }

	// Traps. A side is the direction from the wall tile to the floor, as in the generator.
	bool trapFits(int x, int y, int side);
	bool hasTrap(bool arrow) const { return art(arrow).model != 0; }
	int firstPlate(bool arrow) const { return art(arrow).firstPlate; }
	int lastPlate(bool arrow) const { return art(arrow).lastPlate; }
	// Call after trapFits, once the kind is known.
	bool platesWork(int x, int y, int side, bool arrow) const;
	void dressTrap(int x, int y, int side, bool arrow);

private:
	struct Door { int x, y, out; bool used; };
	struct Area { int x, y, width, height; };
	struct Rules { int x, y, width, height; bool traps, monsters, loot; };
	struct Hosted { std::string kind, map; int x, y, width, height; bool placed; };
	const Kit& kit;
	const std::string id;
	Plan layout;
	map_t* room = nullptr; // owned by the generator's room list
	std::vector<Door> doorways;
	std::vector<Area> guests; // native rooms attached so far
	std::vector<Hosted> hosted; // native rooms the kit draws itself
	std::vector<std::pair<int, int>> walkways; // tiles opened between joined pieces
	std::vector<Rules> pieceRules; // pieces whose maps switch random contents off
	std::vector<PropSkins::Zone> zones; // where each piece lies, for prop skins
	std::vector<int> steps; // walking distance from the start, -1 for walls
	int originX = 0, originY = 0;
	int stationX = -1, stationY = -1; // in the kit's own room
	bool kitPlaced = false;
	bool scanned = false;
	std::vector<bool> taken, noTrap;
	std::vector<std::pair<int, int>> lights;
	std::unique_ptr<FloorMaze::Layout> maze; // of a maze kit
	std::vector<std::pair<std::string, FloorMaze::Face>> gridNodes; // nodes of a grid kit, by id

	Floor(const std::string& id, const Kit& kit) : kit(kit), id(id) {}
	const TrapArt& art(bool arrow) const { return arrow ? kit.traps.arrow : kit.traps.boulder; }
	bool copyPiece(const Cell& cell, int cellX, int cellY, const Pick& pick);
	bool link();
	bool assembleMaze(list_t& rooms, const Needs& needs, const Pick& pick);
	bool stamp(const std::string& name, const std::string& role, int left, int top, bool tiles, const Pick& pick);
	void copyObjects(map_t& source, const std::string& role, int left, int top, const Pick& pick);
	std::vector<std::pair<int, int>> props; // maze tiles with a model that only some tunnels have
	std::vector<std::pair<int, int>> passages; // carved beyond the maze, in its own tiles
	void dressMaze(const Pick& pick);
	void placeGridNodes(const Pick& pick);
	void furnish(const Pick& pick);
	void scan();
};
}
}
