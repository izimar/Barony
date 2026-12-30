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
// Returns how many minutes the ration buff should last.
int beforeConsume(int player, const Item& item, const char* category, int minutes);
void spellCast(Entity& caster, const char* spell);
}
}
