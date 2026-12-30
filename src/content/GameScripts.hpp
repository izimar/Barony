#pragma once

class Entity;
class Item;

// The game's side of the script session. Handlers only run on the host or in solo play,
// so every function here does nothing on a client.
namespace Overhaul
{
namespace GameScripts
{
void reset(); // a run is starting or loading: discard the previous Lua state
void runStart(int player); // starting stats are set, before the player entity exists
// Every game tick: expires modifiers, fires the update event and syncs totals to clients.
void update();
struct Buff
{
	int minutes = 1;
	int strength = 1;
};
Buff beforeConsume(int player, const Item& item, const char* category);
void spellCast(Entity& caster, const char* spell);
}
}
