#pragma once
#include "ContentManager.hpp"
#include "Modifiers.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Overhaul
{
namespace Scripting
{
struct UnitState
{
	int hp = 0, maxHp = 0, mp = 0, maxMp = 0;
	const char* classId = ""; // class name without the class_ prefix, static storage; empty for monsters
	double x = 0, y = 0;      // in tiles
	const char* monster = ""; // species name, static storage; empty for players
	const char* creature = ""; // what body it has, players included
	bool player = false;
	const char* race = "";     // a player race the package adds, else empty
	const char* name = "";     // a monster's own name, often empty
	int strafe = 0;            // the circling a stance or species drives
};

// An item a script asks for by internal name.
struct ItemSpec
{
	const char* item = "";
	int status = 3, beatitude = 0, count = 1;
	uint32_t look = 0;
	bool undroppable = false; // a look no player can drop
	bool identified = false;
	int droppable = -1; // -1 leaves the item as it is made
};

// What a unit has in a slot.
struct SlotState
{
	bool filled = false;
	bool enabled = false; // the map's editor settings let spawn rolls fill it
	const char* category = ""; // static storage
	bool ranged = false, melee = false;
	int count = 0;
	const char* name = ""; // the item's, static storage
};

// What scripts can reach in the game. Scripts hold unit ids, never pointers.
class World
{
public:
	virtual ~World() = default;
	virtual bool unit(uint32_t id, UnitState& out) = 0; // false once the unit is gone
	virtual void heal(uint32_t id, int amount) = 0;
	virtual double healingReceived(uint32_t) { return 100.0; } // percent of a healing spell or potion it gets
	virtual bool setStatus(uint32_t, const char*, int, int) { return false; } // false if no added effect has the name
	virtual void restoreMp(uint32_t id, int amount) = 0;
	virtual void spendMp(uint32_t id, int amount) = 0; // down to none
	virtual void addMaxHp(uint32_t id, int amount) = 0;
	virtual void addMaxMp(uint32_t id, int amount) = 0;
	virtual int ac(uint32_t id) = 0;
	virtual int setCount(uint32_t id, const char* set) = 0; // pieces of a set worn
	// Whether an item is worn in its own slot, and its blessing as the engine counts it for this unit.
	virtual bool worn(uint32_t id, int item, int& blessing) = 0;
	virtual Modifiers* modifiers(uint32_t id) = 0; // null once the unit is gone
	virtual int allies(uint32_t id, uint32_t* out, int capacity) = 0; // friendly players and followers
	virtual bool banner(uint32_t id, double& x, double& y) = 0; // the unit's standing Rally banner
	// What a player holds, by hand: 0 weapon, 1 offhand. False if empty.
	virtual bool held(uint32_t id, int hand, std::string& item, bool& cursed) = 0;
	// Puts a held item away. The owner's machine does it, so it happens shortly after. False if it cannot.
	virtual bool unequip(uint32_t id, int hand) = 0;
	virtual int effect(uint32_t id, const char* name) = 0; // strength, 0 if inactive, -1 if unknown
	// Magic damage from a script, after the target's resistance. A lethal hit credits the source.
	virtual void damage(uint32_t id, int amount, uint32_t source) = 0;
	virtual int random(int count) = 0; // 0 to count - 1
	// Monster actions. canAct is false once a monster is gone or in no state to carry one on.
	virtual bool canAct(uint32_t id) = 0;
	virtual bool hold(uint32_t id, const char* category) = 0; // false if it has none
	virtual bool holdStack(uint32_t id, const char* category) { return hold(id, category); } // the whole pile
	virtual void release(uint32_t id) = 0; // puts back what hold() replaced
	// A monster's stance while it acts, "" to end it; false if it has no such stance.
	virtual bool pose(uint32_t, const char*) { return true; }
	virtual void attackNow(uint32_t) {} // its next attack is due at once
	virtual bool posed(uint32_t) { return true; } // still in the stance pose() put it in
	virtual bool hasItem(uint32_t, const char*) { return false; } // carried, not in hand
	virtual bool perform(uint32_t, const char*) { return false; } // an engine-run attack
	virtual bool inStance(uint32_t, const char*) { return false; }
	// Status effects as a blow leaves them. afflict sets one outright; strengthen may be resisted.
	virtual void afflict(uint32_t, const char*, int, uint32_t) {}
	virtual bool strengthen(uint32_t, const char*, int, int, uint32_t) { return false; }
	virtual int effectTicks(uint32_t, const char*) { return 0; }
	virtual void tell(uint32_t, int, int) {}        // a numbered game message to a player
	virtual void gore(uint32_t, int, int) {}        // gibs of a sprite
	virtual void sparkle(uint32_t, int) {}
	virtual void stealArmor(uint32_t, uint32_t) {}
	virtual void teleportNear(uint32_t, uint32_t) {} // the monster blinks to a few tiles from the other
	virtual int cooldown(uint32_t id) = 0; // ticks left before the next special
	virtual void setCooldown(uint32_t id, int ticks) = 0;
	virtual int enemiesWithin(uint32_t id, double tiles) = 0; // around a monster
	virtual void log(const char* message) = 0;

	// Targeting. Monster units only.
	virtual uint32_t target(uint32_t) { return 0; } // 0 without one
	// Turns the monster on an enemy. For holdTicks, being hit or catching sight of someone else
	// does not switch it back. False if the monster cannot take that target now.
	virtual bool setTarget(uint32_t, uint32_t, int) { return false; }
	// Players and their followers that are enemies of the monster, in range and in the open.
	virtual int enemies(uint32_t, double, uint32_t*, int) { return 0; }
	virtual bool canReach(uint32_t, uint32_t) { return true; } // whether the monster has a way there
	// An enemy with no wall or closed door between, at any range, invisible or not.
	virtual bool hasSightOf(uint32_t, uint32_t) { return false; }
	// The monster turns to the other, who is told if a player.
	virtual void warn(uint32_t, uint32_t) {}
	virtual bool sneaking(uint32_t) { return false; }
	virtual void support(uint32_t, uint32_t, const char*) {} // raises ally_support shortly after

	// Spawning and gear. These have defaults so that a world without them still works.
	virtual void beginSpawn(uint32_t) {} // random() now follows this monster's own generator
	virtual void endSpawn() {}
	virtual void slot(uint32_t, int, SlotState&) {} // by slotNames
	virtual bool hasRangedWeapon(uint32_t) { return false; }
	virtual bool giveItem(uint32_t, int, const ItemSpec&) { return false; } // slot -1: the inventory
	virtual void giveQuiver(uint32_t, bool) {} // true: a lesser monster's
	virtual void setDroppable(uint32_t, int, bool) {} // whether what is in a slot can drop
	virtual uint32_t randomLook() { return 0; }
	virtual const char* itemAfter(const char*, int) { return nullptr; } // the item listed that many places on
	virtual const char* levelItem(uint32_t, const char*, int, int) { return nullptr; } // one fit for those floors
	virtual const char* attribute(uint32_t, const char*) { return ""; }
	virtual void setAttribute(uint32_t, const char*, const char*) {}
	virtual const char* itemWithinValue(uint32_t, const char*, int, int) { return nullptr; } // of a category, by gold value
	virtual uint32_t bookLook(const char*) { return 0; } // the look that makes a readable book this title
	virtual bool hasLeader(uint32_t) { return false; }
	virtual uint32_t leader(uint32_t) { return 0; } // 0 when the leader cannot be found
	virtual uint32_t followed(uint32_t id) { return leader(id); } // or else whoever summoned it
	virtual uint32_t summonFollower(uint32_t, const char*, bool) { return 0; } // mutual: the two are partners
	virtual bool stat(uint32_t, const char*, int&) { return false; }
	virtual bool setStat(uint32_t, const char*, int) { return false; }
};

struct Event
{
	std::string name;     // one of the events in Scripts.cpp
	uint32_t unit = 0;
	std::string classId;  // the unit's class
	std::string item;     // consume, before_consume and before_durability_loss: item name
	std::string category; // before_consume: "ration"; consume: "food" or "potion"
	std::string spell;    // spell_cast: "rally"; spell_hit: the spell's internal name
	std::string effect;   // meal_buff: the status effect the food gave
	std::string type;     // before_damage and monster_damaged: "melee", "ranged" or "magic"
	std::string set;      // before_durability_loss: the item's set, if any
	bool cancel = false;  // before_durability_loss: handlers may change this
	int minutes = 0;      // before_consume: handlers may change this
	int strength = 1;     // before_consume: handlers may change this
	int ticks = 0;        // update: game ticks since the last one
	int floor = 0;        // update: changes whenever the party changes floors
	unsigned changed = 0; // equipment_changed: a bit per slot, in the order of slotNames
	bool blocked = false; // before_damage: the unit was blocking
	int amount = 0;       // before_damage: handlers may change this; monster_damaged: read only
	uint32_t target = 0;  // spell_hit, monster_target, player_heal and ally_support
	std::string ability;  // ally_support: what helped
	uint32_t attacker = 0; // monster_damaged: 0 if nobody
	int power = 100;      // spell_hit: the caster's spell power as a percentage
	std::string monster;  // monster_attack and monster_think: species name
	bool graze = false;   // monster_strike: the blow did no harm
	bool charged = false; // monster_strike: a player's fully charged one
	std::string variant;  // and the content enemy it is, empty for a stock one
	// monster_think also has a target
	double distance = 0;  // monster_attack: tiles to the target
	bool ranged = false;  // monster_attack: holding a ranged weapon other than a spellbook
	bool armed = false;   // monster_attack: holding anything
	bool spellbook = false; // monster_attack and monster_think: holding a spellbook
	std::string attack;   // monster_attack: handlers may set "slam" or "swing"; empty leaves it to the game
	int defaultItems = 0; // monster_spawn: item slots the map left to chance
	std::vector<std::pair<std::string, int>> traits; // monster_spawn: what the engine decided before it
	std::string slot;     // monster_look: one of slotNames
	std::string kind;     // monster_look: what is in the slot, such as "sword" or "shield"
	std::string model;    // monster_look: handlers may name a held model to draw instead
	bool hidden = false;  // monster_look: handlers set this by making e.model false
	std::string moment;   // monster_sound: "spot", "idle", "death", "wake" or "other"
	int sound = 0;        // monster_sound: handlers may change this; -1 for silence
};

constexpr const char* slotNames[] = { "weapon", "offhand", "mask", "helmet", "gloves", "boots",
	"breastplate", "cloak", "amulet", "ring", "ring2" };

// One Lua state holding every handler the package registered.
class Session
{
public:
	Session();
	~Session();
	Session(const Session&) = delete;
	Session& operator=(const Session&) = delete;

	// Runs every script once to collect on(...) calls. The package and world must outlive the
	// session. Without a world the scripts can be checked but no events fired.
	bool load(const Package& source, World* world, std::string& error);
	void close();
	bool loaded() const;
	// Runs matching handlers. A failing handler is logged and disabled until the next load.
	void fire(Event& event);
	// Moves script time forward one game tick and runs the timers that are due.
	void tick();
	// Monster actions. One per unit; it ends when its function returns, fails, is cancelled or
	// waits too long, and whatever it held is put back.
	bool acting(uint32_t unit) const;
	void attackReady(uint32_t unit); // resumes an action waiting for an attack
	void cancelActions();
	bool takeSkipAttack(); // true once if an action asked to skip the ready attack
	bool running() const;  // a script is executing now
	bool handles(const char* event) const;

	struct State;
private:
	std::unique_ptr<State> state;
};
}
}
