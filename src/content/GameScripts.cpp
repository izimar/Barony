#include "../main.hpp"
#include "../game.hpp"
#include "../net.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../items.hpp"
#include "../player.hpp"
#include "../prng.hpp"
#include "GameScripts.hpp"
#include "Scripts.hpp"
#include "ClassNames.hpp"
#include <algorithm>

namespace Overhaul
{
namespace GameScripts
{
namespace
{
// Unit ids are entity UIDs. At run start there is no entity yet, so players use their slot.
constexpr uint32_t playerSlot = 0x80000000u;

const char* className(int player)
{
	const int id = client_classes[player];
	return id >= 0 && id < static_cast<int>(playerClassInternalNames.size())
		? playerClassInternalNames[id].c_str() + 6 : "";
}

// All units are players for now.
class GameWorld : public Scripting::World
{
	struct Unit
	{
		int player = -1;
		Entity* entity = nullptr;
		Stat* stats = nullptr;
	};

	static Unit find(uint32_t id)
	{
		Unit unit;
		if ( id & playerSlot )
		{
			const int player = static_cast<int>(id & ~playerSlot);
			if ( player < 0 || player >= MAXPLAYERS || client_disconnected[player] ) { return {}; }
			unit.player = player;
			unit.entity = players[player] ? players[player]->entity : nullptr;
		}
		else
		{
			Entity* entity = uidToEntity(id);
			if ( !entity || entity->behavior != &actPlayer ) { return {}; }
			unit.player = entity->skill[2];
			unit.entity = entity;
		}
		unit.stats = stats[unit.player];
		return unit.stats ? unit : Unit{};
	}

public:
	bool unit(uint32_t id, Scripting::UnitState& out) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return false; }
		out.hp = found.stats->HP;
		out.maxHp = found.stats->MAXHP;
		out.mp = found.stats->MP;
		out.maxMp = found.stats->MAXMP;
		out.classId = className(found.player);
		return true;
	}

	void heal(uint32_t id, int amount) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return; }
		const int hp = std::min<int>(found.stats->MAXHP, found.stats->HP + amount);
		if ( found.entity ) { found.entity->setHP(hp); }
		else { found.stats->HP = found.stats->OLDHP = hp; }
	}

	void restoreMp(uint32_t id, int amount) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return; }
		const int mp = std::min<int>(found.stats->MAXMP, found.stats->MP + amount);
		if ( found.entity ) { found.entity->setMP(mp); }
		else { found.stats->MP = mp; }
	}

	// Clients receive the new values with the host's regular player stat update.
	void addMaxHp(uint32_t id, int amount) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return; }
		found.stats->MAXHP += amount;
		found.stats->HP += amount;
		found.stats->OLDHP = found.stats->HP;
	}

	void addMaxMp(uint32_t id, int amount) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return; }
		found.stats->MAXMP += amount;
		found.stats->MP += amount;
	}

	int random(int count) override { return count > 0 ? local_rng.rand() % count : 0; }

	void log(const char* message) override { printlog("[Content] %s", message); }
};

GameWorld world;
Scripting::Session session;

bool ready()
{
	if ( multiplayer == CLIENT || package().scripts.empty() ) { return false; }
	if ( session.loaded() ) { return true; }
	std::string error;
	if ( session.load(package(), &world, error) ) { return true; }
	printlog("[Content] %s", error.c_str()); // mounting already checked these scripts
	return false;
}

void fire(Scripting::Event& event, int player)
{
	event.classId = className(player);
	session.fire(event);
}
}

void reset() { session.close(); }

void runStart(int player)
{
	if ( !ready() ) { return; }
	Scripting::Event event;
	event.name = "run_start";
	event.unit = playerSlot | static_cast<uint32_t>(player);
	fire(event, player);
}

int beforeConsume(int player, const Item& item, const char* category, int minutes)
{
	if ( !ready() || !players[player] || !players[player]->entity ) { return minutes; }
	Scripting::Event event;
	event.name = "before_consume";
	event.unit = players[player]->entity->getUID();
	event.item = itemNameStrings[item.type + 2];
	event.category = category;
	event.minutes = minutes;
	fire(event, player);
	return event.minutes;
}

void spellCast(Entity& caster, const char* spell)
{
	if ( caster.behavior != &actPlayer || !ready() ) { return; }
	Scripting::Event event;
	event.name = "spell_cast";
	event.unit = caster.getUID();
	event.spell = spell;
	fire(event, caster.skill[2]);
}
}
}
