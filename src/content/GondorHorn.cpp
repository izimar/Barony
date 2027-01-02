#include "../main.hpp"
#include "../game.hpp"
#include "../net.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../items.hpp"
#include "../player.hpp"
#include "../collision.hpp"
#include "../prng.hpp"
#include "../engine/audio/sound.hpp"
#include "../magic/magic.hpp"
#include "ContentManager.hpp"
#include "Enemies.hpp"
#include "GondorHorn.hpp"
#include "IronHills.hpp"
#include <algorithm>
#include <cstdlib>
#include <string>

namespace Overhaul
{
namespace GondorHorn
{
namespace
{
const char* const ticksLeft = "horn_soldier"; // on each soldier: game ticks before they leave
const char* const calledAt = "horn_level";    // the caster's level when they came
const char* const soldiers[] = { "gondor_swordsman", "gondor_spearman" };

const SpellDefinition* definition()
{
	const auto* spell = spellDefinition("spell_horn_of_gondor");
	return spell && spell->base == "spell_rally" ? spell : nullptr;
}

void wear(Item*& slot, ItemType type)
{
	if ( slot )
	{
		if ( slot->node ) { list_RemoveNode(slot->node); }
		else { free(slot); }
		slot = nullptr;
	}
	slot = newItem(type, EXCELLENT, 0, 1, 0, true, nullptr);
	if ( slot ) { slot->isDroppable = false; }
}

// Where a soldier appears: to one side of the caster, or anywhere close if that is taken.
Entity* arrive(Entity& caster, int side)
{
	const real_t turns[] = { 0.7, 1.4, 2.2, 3.0, -0.4, -1.4 };
	for ( const real_t turn : turns )
	{
		const real_t yaw = caster.yaw + side * turn;
		const real_t x = caster.x + 18.0 * cos(yaw), y = caster.y + 18.0 * sin(yaw);
		const int tile = (static_cast<int>(y) >> 4) * MAPLAYERS + (static_cast<int>(x) >> 4) * MAPLAYERS * map.height;
		if ( x < 16 || y < 16 || x >= (map.width - 1) * 16 || y >= (map.height - 1) * 16
			|| map.tiles[OBSTACLELAYER + tile] || !map.tiles[tile] ) { continue; }
		if ( Entity* monster = summonMonster(HUMAN, x, y, false) ) { return monster; }
	}
	return summonMonster(HUMAN, caster.x, caster.y, false);
}
}

int spell()
{
	const auto* found = definition();
	return found ? found->number : -1;
}

bool summoned(Stat& stat)
{
	return !stat.getAttribute(ticksLeft).empty();
}

int recharging(int player)
{
	return player >= 0 && player < MAXPLAYERS && stats[player] ? std::max(0, stats[player]->MISC_FLAGS[Stat::hornTicks]) : 0;
}

int spellRecharge(int player, int spellID)
{
	if ( spellID < 0 || player < 0 || player >= MAXPLAYERS || !stats[player] ) { return -1; }
	if ( spellID == spell() ) { return recharging(player); }
	if ( spellID == IronHills::keg() ) { return std::max(0, stats[player]->MISC_FLAGS[Stat::kegTicks]); }
	return -1;
}

bool ready(Entity& caster)
{
	if ( caster.behavior != &actPlayer || !definition() ) { return false; }
	const int player = caster.skill[2];
	const int remaining = recharging(player);
	if ( remaining <= 0 ) { return true; }
	const int seconds = (remaining + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
	messagePlayer(player, MESSAGE_HINT, "Horn of Gondor ready in %d:%02d.", seconds / 60, seconds % 60);
	return false;
}

Entity* blow(Entity& caster)
{
	const auto* horn = definition();
	Stat* const owner = caster.getStats();
	if ( multiplayer == CLIENT || !horn || !owner || owner->HP <= 0 || !ready(caster) ) { return nullptr; }
	const int player = caster.skill[2];
	Entity* first = nullptr;
	for ( int i = 0; i < 2; ++i )
	{
		Entity* const monster = arrive(caster, i ? -1 : 1);
		Stat* const stat = monster ? monster->getStats() : nullptr;
		if ( !stat ) { continue; }
		monster->seedEntityRNG(local_rng.getU32());
		monster->yaw = caster.yaw;
		stat->sex = MALE;
		stat->stat_appearance = 0;
		strcpy(stat->name, "soldier of Gondor");
		stat->setAttribute(ticksLeft, std::to_string(std::max(1, horn->seconds) * TICKS_PER_SECOND));
		stat->setAttribute(calledAt, std::to_string(std::max<int>(1, owner->LVL)));
		stat->setAttribute("spawn_no_sleep", "1"); // they answer the call awake
		Enemies::assign(*stat, soldiers[i]);
		forceFollower(caster, *monster);
		monster->monsterAllyIndex = player;
		monster->monsterAllyPickupItems = ALLY_PICKUP_NONE;
		stat->allyItemPickup = ALLY_PICKUP_NONE;
		monster->flags[USERFLAG2] = true;
		if ( multiplayer == SERVER )
		{
			serverUpdateEntitySkill(monster, 42); // monsterAllyIndex
			serverUpdateEntitySkill(monster, 44); // monsterAllyPickupItems
			serverUpdateEntityFlag(monster, USERFLAG2);
		}
		if ( !first ) { first = monster; }
	}
	if ( !first )
	{
		messagePlayer(player, MESSAGE_HINT, "There is no room for anyone to answer the Horn.");
		return nullptr;
	}
	const auto& settings = package().horn;
	owner->MISC_FLAGS[Stat::hornTicks] = settings.cooldown * TICKS_PER_SECOND;
	serverUpdateEntityStatFlag(&caster, Stat::hornTicks);
	// Everyone hears the call, wherever they are.
	if ( settings.sound >= 0 )
	{
		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( client_disconnected[i] || (splitscreen && i != player) ) { continue; }
			playSoundPlayer(i, static_cast<Uint16>(enemySoundBase + settings.sound), 128);
		}
	}
	return first;
}

void equip(Entity& monster, Stat& stat)
{
	if ( multiplayer == CLIENT || !summoned(stat) ) { return; }
	const auto& horn = package().horn;
	const int level = std::max(1, std::atoi(stat.getAttribute(calledAt).c_str()));
	const int past = level - 1;
	stat.LVL = level;
	stat.HP = stat.MAXHP = stat.OLDHP = horn.hp + horn.hpPerLevel * past;
	stat.MP = stat.MAXMP = 0;
	stat.STR = horn.strength + horn.strengthPerTen * past / 10;
	stat.DEX = horn.dexterity + horn.dexterityPerTwenty * past / 20;
	stat.CON = horn.constitution + horn.constitutionPerTen * past / 10;
	stat.PER = 2 + past / 4;
	stat.INT = 0;
	stat.CHR = 0;
	stat.GOLD = 0;
	// From the starting skill at level 1 up to 100 at the full skill level.
	const int climb = std::max(1, horn.fullSkillLevel - 1);
	const int skill = horn.skill + (100 - horn.skill) * std::min(past, climb) / climb;
	for ( const int which : { PRO_SWORD, PRO_POLEARM, PRO_SHIELD } ) { stat.setProficiency(which, skill); }
	stat.MISC_FLAGS[STAT_FLAG_NO_DROP_ITEMS] = 1;
	stat.MISC_FLAGS[STAT_FLAG_MONSTER_DISABLE_HC_SCALING] = 1;
	list_FreeAll(&stat.inventory);
	stat.weapon = stat.shield = stat.helmet = stat.breastplate = stat.gloves = stat.shoes = nullptr;
	stat.cloak = stat.ring = stat.amulet = stat.mask = nullptr;
	// Better metal and more armor as the Captain grows. Their look does not change. No leather
	// sword, spear or shield exists, so the first tier takes the weakest of each.
	const int tier = level >= horn.steelLevel ? 2 : level >= horn.ironLevel ? 1 : 0;
	const bool spear = std::string(stat.getAttribute("content_enemy")) == soldiers[1];
	const ItemType swords[] = { BRONZE_SWORD, IRON_SWORD, STEEL_SWORD };
	const ItemType spears[] = { QUARTERSTAFF, IRON_SPEAR, STEEL_HALBERD };
	const ItemType shields[] = { WOODEN_SHIELD, IRON_SHIELD, STEEL_SHIELD };
	const ItemType helmets[] = { LEATHER_HELM, IRON_HELM, STEEL_HELM };
	const ItemType chests[] = { LEATHER_BREASTPIECE, IRON_BREASTPIECE, STEEL_BREASTPIECE };
	wear(stat.weapon, spear ? spears[tier] : swords[tier]);
	wear(stat.shield, shields[tier]);
	wear(stat.helmet, helmets[tier]);
	wear(stat.breastplate, chests[tier]);
	if ( tier == 1 ) { wear(stat.shoes, IRON_BOOTS); }
	if ( tier == 2 )
	{
		wear(stat.shoes, STEEL_BOOTS);
		wear(stat.gloves, GAUNTLETS);
	}
	const int player = monster.monsterAllyIndex;
	if ( multiplayer == SERVER && player > 0 && player < MAXPLAYERS && !client_disconnected[player] )
	{
		serverUpdateAllyStat(player, monster.getUID(), stat.LVL, stat.HP, stat.MAXHP, stat.type);
	}
}

void update()
{
	if ( multiplayer == CLIENT || !definition() ) { return; }
	for ( int i = 0; i < MAXPLAYERS; ++i )
	{
		if ( client_disconnected[i] || !players[i] || !players[i]->entity || !stats[i] ) { continue; }
		auto& remaining = stats[i]->MISC_FLAGS[Stat::hornTicks];
		// Clients only show the cooldown, so refresh their copy once a second.
		if ( remaining > 0 && --remaining % TICKS_PER_SECOND == 0 ) { serverUpdateEntityStatFlag(players[i]->entity, Stat::hornTicks); }
	}
	for ( node_t* node = map.creatures ? map.creatures->first : nullptr; node; node = node->next )
	{
		auto* monster = static_cast<Entity*>(node->element);
		Stat* const stat = monster && monster->behavior == &actMonster ? monster->getStats() : nullptr;
		if ( !stat || stat->HP <= 0 || !summoned(*stat) ) { continue; }
		const int left = std::atoi(stat->getAttribute(ticksLeft).c_str()) - 1;
		if ( left > 0 )
		{
			stat->setAttribute(ticksLeft, std::to_string(left));
			continue;
		}
		spawnPoof(monster->x, monster->y, 0, 1.0, true);
		// Their time is up: say that, not the "dies randomly" of an unknown cause.
		stat->setAttribute("skip_obituary", "1");
		if ( monster->monsterAllyIndex >= 0 && monster->monsterAllyIndex < MAXPLAYERS && !client_disconnected[monster->monsterAllyIndex] )
		{
			messagePlayer(monster->monsterAllyIndex, MESSAGE_HINT, "Your soldier of Gondor departs.");
		}
		monster->setHP(0);
	}
}
}
}
