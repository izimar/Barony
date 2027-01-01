#pragma once

#include <initializer_list>
#include <utility>

struct list_t;
class BaronyRNG;

class Entity;
class Item;
class Stat;

// The game's side of the script session. Handlers only run on the host or in solo play,
// so every function here does nothing on a client.
namespace Overhaul
{
namespace GameScripts
{
void reset(); // a run is starting or loading: discard the previous Lua state
void runStart(int player); // starting stats are set, before the player entity exists
// Every game tick: applies worn item and set bonuses, expires modifiers, fires the
// equipment_changed and update events and syncs totals to clients.
void update();
// Puts away what this machine's player holds: 0 weapon, 1 offhand.
void unequipHand(int player, int hand);
// The host is filling a chest: roll each loot table.
void chestLoot(list_t& inventory, BaronyRNG& rng);
// The host's monster is dying: put any loot it drops in its inventory.
void monsterLoot(Entity& monster, Stat& stat);
// The host is stocking a shop of this store type.
void shopStock(list_t& inventory, int storeType, BaronyRNG& rng);
// The fixed price of an item that loot tables put in shops, else 0. Same on every peer.
int shopPrice(int itemType);
// True if beating the boss on this map ends the run because of classic mode.
bool classicEnding(const char* mapName);
struct Buff
{
	int minutes = 1;
	int strength = 1;
};
Buff beforeConsume(int player, const Item& item, const char* category);
void spellCast(Entity& caster, const char* spell);
// The host's monster is ready to attack. True if a script action has taken care of its special,
// so the stock special must not run. slam is set if a script chose the golem's ground slam.
// skip is set if an action gave up this attack.
bool monsterAttack(Entity& monster, Stat& stat, double distance, bool& slam, bool& skip);
// A monster's (or a shape-shifted player's) blow landed or grazed. What the handlers did.
struct Strike
{
	bool poisoned = false;  // poison was applied
	bool inflicted = false; // some effect was set outright
};
Strike monsterStrike(Entity& attacker, Stat& stat, Entity& victim, bool graze, bool charged);
// The host's monster is choosing a weapon. True if a script action has its hands, so the
// stock choice must not run.
bool monsterThink(Entity& monster, Stat& stat, Entity* target, double distance);

// Fires monster_spawn: the gear and drops rolled after a monster's numbers are set.
void monsterSpawn(Entity& monster, Stat& stat, int defaultItems,
	std::initializer_list<std::pair<const char*, int>> traits = {});
// Ends every monster action, putting held items back. Before saving or leaving a floor.
void cancelActions();
// The one place attacks take health from their target: runs before_damage for a player
// target, takes the health and leaves the amount that was applied in amount.
// type is "melee", "ranged" or "magic".
void damage(Entity& target, Entity* attacker, const char* type, int& amount);
// A player has eaten food or drunk a potion. category is "food" or "potion".
void consumed(int player, int itemType, const char* category);
// Food a player ate gave that player a buff. effect is a status effect number, ticks the time it added.
void mealBuff(int player, int itemType, int effect, int strength, int ticks);
// A content spell reached a target. power is the caster's spell power as a percentage.
void spellHit(Entity& caster, Entity& target, int spellID, int power);
// True if a spell definition covers this spell number.
bool spellDefined(int spellID);
// A player's equipped item is about to lose durability: true if a script stops it.
bool preventDurabilityLoss(int player, const Item& item);
// False for the first moments of a run or load, before unsaved modifiers have been set again.
bool modifiersSettled();
}
}
