#pragma once
#include "IronHills.hpp"
#include "../game.hpp"

class Entity;
class Stat;

// The Lonely Mountain Dwarf. Mithril Plate takes the place of mana: it is held in MP out
// of 100, is spent like mana, and halves the damage of hits while it holds the cost.
namespace LonelyMountain {
constexpr int raceTextLine = 9501;
constexpr int plateMax = 100;
constexpr int hitCost = 25;        // plate needed and spent to halve a hit that is not blocked
constexpr int blockedCost = 15;    // plate needed and spent to halve a blocked hit
constexpr int reductionPercent = 50;
constexpr int regenTicks = 3 * TICKS_PER_SECOND; // per point of plate
constexpr int healthPercent = 15;  // extra maximum health

inline int part(const char* name)
{
	return Overhaul::ExtraModels::find(std::string("game/models/player_races/lonely_mountain_dwarf/") + name + ".vox");
}
inline bool available() { return part("head") >= 0; }

bool is(const Stat& stats);
int plate(const Stat& stats);
// A new character starts with full plate.
void fill(Stat& stats);
// A hit on a player, before it costs health. Returns what the player takes; a halved hit also
// wears the plate down.
int hit(Entity& target, int amount, bool blocked);
// Once a game tick, on the host.
void tick(int player, Uint32 elapsed);
}
