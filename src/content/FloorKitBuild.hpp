#pragma once

#include "FloorKit.hpp"
#include "../main.hpp"
#include <memory>

class Entity;

// Runs a floor kit inside generateDungeon. The kit supplies the rooms and says where native ones
// attach; monsters, loot, traps and everything else stay with the native generator.
namespace Overhaul {
namespace FloorKit {
class Floor
{
public:
	// Null when the package has no kit named after the level set.
	static std::unique_ptr<Floor> find(const std::string& levelset);

	const char* treasureSet() const { return kit.rooms.c_str(); }
	// Plans the floor and adds its two rooms to the list: a blank start room, which the generator
	// leaves empty, and the whole kit as one room.
	bool assemble(list_t& rooms, int doors, const Pick& pick);
	// Chooses where a room goes. Rooms from outside the kit are attached to a free door.
	bool place(map_t& room, bool first, const bool* open, int& x, int& y);
	// Native rooms have gaps in the ceiling that would show the sky. Call once their contents are chosen.
	void closeCeilings();

	// Moves an object clear of scenery that stands in front of the walls beside it. It stays on its tile.
	void settle(Entity& entity) const;

	// Traps. A side is the direction from the wall tile to the floor, as in the generator.
	bool trapFits(int x, int y, int side);
	bool hasTrap(bool arrow) const { return art(arrow).model != 0; }
	int firstPlate(bool arrow) const { return art(arrow).firstPlate; }
	int lastPlate(bool arrow) const { return art(arrow).lastPlate; }
	void dressTrap(int x, int y, int side, bool arrow);

private:
	struct Door { int x, y, out; bool used; };
	struct Area { int x, y, width, height; };
	const Kit& kit;
	const std::string id;
	Plan layout;
	map_t* room = nullptr; // owned by the generator's room list
	std::vector<Door> doorways;
	std::vector<Area> guests; // native rooms attached so far
	std::vector<int> steps; // walking distance from the start, -1 for walls
	int originX = 0, originY = 0;
	bool kitPlaced = false;
	bool scanned = false;
	std::vector<bool> taken;
	std::vector<std::pair<int, int>> lights;

	Floor(const std::string& id, const Kit& kit) : kit(kit), id(id) {}
	const TrapArt& art(bool arrow) const { return arrow ? kit.traps.arrow : kit.traps.boulder; }
	bool copyPiece(const Cell& cell, int cellX, int cellY, const Pick& pick);
	void furnish(const Pick& pick);
	void scan();
};
}
}
