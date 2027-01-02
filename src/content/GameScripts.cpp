#include "../main.hpp"
#include "LonelyMountain.hpp"
#include "../game.hpp"
#include "../net.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../items.hpp"
#include "../player.hpp"
#include "../prng.hpp"
#include "../book.hpp"
#include "../monster.hpp"
#include "../magic/magic.hpp"
#include "../collision.hpp"
#include "../paths.hpp"
#include "GameScripts.hpp"
#include "../mod_tools.hpp"
#include <unordered_map>
#include "Species.hpp"
#include "Enemies.hpp"
#include "GondorHorn.hpp"
#include "ExtraModels.hpp"
#include "Scripts.hpp"
#include "ClassNames.hpp"
#include "ContentManager.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

static_assert(NUMCLASSES == firstAddedClass + addedClassSlots, "class slots");

namespace Overhaul
{
namespace GameScripts
{
namespace
{
// Players are identified by slot, which outlasts floors and exists before their entity does.
// Monsters are identified by entity UID.
constexpr uint32_t playerSlot = 0x80000000u;
constexpr int updateInterval = 5;           // ticks between update events
constexpr int resendInterval = TICKS_PER_SECOND; // for nonzero totals
Uint32 elapsed = 0; // game ticks, not advanced while paused

// A script's hold on a monster's target, until the elapsed tick given.
struct Hold
{
	Uint32 target = 0;
	Uint32 until = 0;
};
std::unordered_map<Uint32, Hold> holds;

// When each player was last told that a monster turned on them, in elapsed ticks (0: not yet).
Uint32 warned[MAXPLAYERS] = {};

// Help given to allies since the last tick, raised as events from update() so that a script
// reporting it is not run from inside its own handler.
struct Support
{
	uint32_t giver = 0, ally = 0;
	std::string ability;
};
std::vector<Support> supports;
constexpr size_t supportLimit = 256;

void queueSupport(uint32_t giver, uint32_t ally, const char* ability)
{
	if ( giver != ally && (giver & playerSlot) && supports.size() < supportLimit )
	{
		supports.push_back({ giver, ally, ability });
	}
}

bool creature(const Entity* entity)
{
	return entity && (entity->behavior == &actPlayer || entity->behavior == &actMonster);
}

uint32_t unitId(const Entity& entity)
{
	return entity.behavior == &actPlayer ? playerSlot | static_cast<uint32_t>(entity.skill[2]) : entity.getUID();
}

const char* className(int player)
{
	const int id = client_classes[player];
	if ( const auto* definition = classDefinition(id) ) { return definition->id.c_str(); }
	return id >= 0 && id < static_cast<int>(playerClassInternalNames.size())
		? playerClassInternalNames[id].c_str() + 6 : "";
}

constexpr int wornSlots = 11;

// The item each slot holds, or null if it cannot count there: anything can be held
// in a hand, but only what belongs in a slot gives its bonuses.
void wornItems(const Stat& stat, const Item* (&out)[wornSlots])
{
	const std::pair<const Item*, ItemEquippableSlot> slots[wornSlots] = {
		{ stat.weapon, EQUIPPABLE_IN_SLOT_WEAPON }, { stat.shield, EQUIPPABLE_IN_SLOT_SHIELD },
		{ stat.mask, EQUIPPABLE_IN_SLOT_MASK }, { stat.helmet, EQUIPPABLE_IN_SLOT_HELM },
		{ stat.gloves, EQUIPPABLE_IN_SLOT_GLOVES }, { stat.shoes, EQUIPPABLE_IN_SLOT_BOOTS },
		{ stat.breastplate, EQUIPPABLE_IN_SLOT_BREASTPLATE }, { stat.cloak, EQUIPPABLE_IN_SLOT_CLOAK },
		{ stat.amulet, EQUIPPABLE_IN_SLOT_AMULET }, { stat.ring, EQUIPPABLE_IN_SLOT_RING },
		{ stat.ring2, EQUIPPABLE_IN_SLOT_RING },
	};
	for ( int i = 0; i < wornSlots; ++i )
	{
		const Item* item = slots[i].first;
		out[i] = item && item->status != BROKEN && item->type >= 0 && item->type < NUMITEMS
			&& items[item->type].item_slot == slots[i].second ? item : nullptr;
	}
}

int piecesWorn(const Item* const (&worn)[wornSlots], const SetDefinition& set)
{
	return static_cast<int>(std::count_if(set.pieces.begin(), set.pieces.end(), [&worn](int piece) {
		return std::any_of(std::begin(worn), std::end(worn), [piece](const Item* item) {
			return item && item->type == piece;
		});
	}));
}

// By Category number.
const char* const categoryNames[] = { "weapon", "armor", "amulet", "potion", "scroll", "magicstaff", "ring",
	"spellbook", "gem", "thrown", "tool", "food", "book", "spell", "tome" };

// Whether walls and closed doors leave a line from one creature to another. Creatures standing
// between them do not count, so a front line does not hide the players behind it.
bool inOpen(Entity& from, Entity& to, real_t range)
{
	const real_t angle = atan2(to.y - from.y, to.x - from.x);
	std::vector<Entity*> passed;
	bool open = false;
	// A line trace leaves out invisible creatures. Whether to look at one is the caller's business,
	// so the creature asked about counts while its line is traced.
	const bool blocked = to.flags[BLOCKSIGHT], hidden = to.flags[INVISIBLE];
	to.flags[BLOCKSIGHT] = true;
	to.flags[INVISIBLE] = false;
	for ( ;; )
	{
		lineTrace(&from, from.x, from.y, angle, range, LINETRACE_IGNORE_ENTITIES, false);
		if ( !creature(hit.entity) || hit.entity == &to || hit.entity->flags[PASSABLE] )
		{
			open = hit.entity == &to;
			break;
		}
		hit.entity->flags[PASSABLE] = true;
		passed.push_back(hit.entity);
	}
	for ( Entity* entity : passed ) { entity->flags[PASSABLE] = false; }
	to.flags[BLOCKSIGHT] = blocked;
	to.flags[INVISIBLE] = hidden;
	return open;
}

class GameWorld : public Scripting::World
{
	struct Unit
	{
		int player = -1; // -1 for a monster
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
			if ( !entity || entity->behavior != &actMonster ) { return {}; }
			unit.entity = entity;
			unit.stats = entity->getStats();
			return unit.stats ? unit : Unit{};
		}
		unit.stats = stats[unit.player];
		return unit.stats ? unit : Unit{};
	}

	static Unit monster(uint32_t id)
	{
		return (id & playerSlot) ? Unit{} : find(id);
	}

	BaronyRNG* spawnRng = nullptr; // the spawning monster's own generator
public:
	Strike strike; // what the strike now being handled did
private:

	static Item** slotOf(Stat& stats, int slot)
	{
		Item** const slots[] = { &stats.weapon, &stats.shield, &stats.mask, &stats.helmet, &stats.gloves,
			&stats.shoes, &stats.breastplate, &stats.cloak, &stats.amulet, &stats.ring };
		return slot >= 0 && slot < static_cast<int>(sizeof(slots) / sizeof(slots[0])) ? slots[slot] : nullptr;
	}

	static int addedEffect(const char* name)
	{
		static_assert(firstAddedEffect > EFF_DUCKED && firstAddedEffect + addedEffectSlots <= NUMEFFECTS, "effect slots");
		for ( const auto& effect : package().effects )
		{
			if ( effect.id == name ) { return effect.number; }
		}
		return -1;
	}

	static int effectIndex(const char* name)
	{
		int index = 0;
		for ( const char* const known : speciesEffectNames )
		{
			if ( !std::strcmp(known, name) ) { return index; }
			++index;
		}
		return -1;
	}

	static Sint32* statField(Stat& stats, const char* name)
	{
		const std::pair<const char*, Sint32*> fields[] = { { "str", &stats.STR }, { "dex", &stats.DEX },
			{ "con", &stats.CON }, { "int", &stats.INT }, { "per", &stats.PER }, { "chr", &stats.CHR },
			{ "hp", &stats.HP }, { "max_hp", &stats.MAXHP }, { "old_hp", &stats.OLDHP }, { "mp", &stats.MP },
			{ "max_mp", &stats.MAXMP }, { "lvl", &stats.LVL }, { "gold", &stats.GOLD }, { "exp", &stats.EXP },
			{ "random_gold", &stats.RANDOM_GOLD }, { "hunger", &stats.HUNGER } };
		for ( const auto& field : fields )
		{
			if ( !std::strcmp(field.first, name) ) { return field.second; }
		}
		return nullptr;
	}

public:
	void beginSpawn(uint32_t id) override
	{
		const Unit found = monster(id);
		spawnRng = found.entity && found.entity->entity_rng ? found.entity->entity_rng : nullptr;
	}
	void endSpawn() override { spawnRng = nullptr; }

	void slot(uint32_t id, int slot, Scripting::SlotState& out) override
	{
		const Unit found = find(id);
		Item** const held = found.stats ? slotOf(*found.stats, slot) : nullptr;
		if ( !held ) { return; }
		const int editor[] = { ITEM_SLOT_WEAPON, ITEM_SLOT_SHIELD, ITEM_SLOT_MASK, ITEM_SLOT_HELM, ITEM_SLOT_GLOVES,
			ITEM_SLOT_BOOTS, ITEM_SLOT_ARMOR, ITEM_SLOT_CLOAK, ITEM_SLOT_AMULET, ITEM_SLOT_RING };
		out.enabled = found.stats->EDITOR_ITEMS[editor[slot]] == 1;
		const Item* const item = *held;
		out.count = item ? item->count : 0;
		if ( item ) { out.name = itemNameStrings[item->type + 2]; }
		if ( !item ) { return; }
		out.filled = true;
		const int category = itemCategory(item);
		if ( category >= 0 && category < static_cast<int>(sizeof(categoryNames) / sizeof(categoryNames[0])) )
		{
			out.category = categoryNames[category];
		}
		out.ranged = isRangedWeapon(*item);
		out.melee = isMeleeWeapon(*item);
	}

	void setDroppable(uint32_t id, int slot, bool value) override
	{
		const Unit found = find(id);
		Item** const held = found.stats ? slotOf(*found.stats, slot) : nullptr;
		if ( held && *held ) { (*held)->isDroppable = value; }
	}

	bool hasRangedWeapon(uint32_t id) override
	{
		const Unit found = find(id);
		return found.entity && found.entity->hasRangedWeapon();
	}

	bool giveItem(uint32_t id, int slot, const Scripting::ItemSpec& spec) override
	{
		const Unit found = find(id);
		const int type = itemTypeByName(spec.item);
		Item** const held = found.stats && slot >= 0 ? slotOf(*found.stats, slot) : nullptr;
		if ( !found.stats || type < 0 || (slot >= 0 && !held) ) { return false; }
		Item* const item = newItem(static_cast<ItemType>(type), static_cast<Status>(spec.status), spec.beatitude,
			spec.count, spec.undroppable ? MONSTER_ITEM_UNDROPPABLE_APPEARANCE : spec.look, spec.identified,
			held ? nullptr : &found.stats->inventory);
		if ( item && spec.droppable >= 0 ) { item->isDroppable = spec.droppable != 0; }
		if ( held ) { *held = item; }
		return true;
	}

	void giveQuiver(uint32_t id, bool lesser) override
	{
		const Unit found = monster(id);
		if ( found.entity ) { found.entity->monsterGenerateQuiverItem(found.stats, lesser); }
	}

	uint32_t randomLook() override { return spawnRng ? spawnRng->rand() : local_rng.rand(); }

	const char* itemAfter(const char* name, int offset) override
	{
		const int type = itemTypeByName(name);
		if ( type < 0 || type + offset < 0 || type + offset >= NUMITEMS ) { return nullptr; }
		return itemNameStrings[type + offset + 2];
	}

	const char* levelItem(uint32_t, const char* name, int low, int high) override
	{
		for ( int category = 0; category < static_cast<int>(sizeof(categoryNames) / sizeof(categoryNames[0])); ++category )
		{
			if ( std::strcmp(categoryNames[category], name) ) { continue; }
			const int type = itemLevelCurve(static_cast<Category>(category), low, high, spawnRng ? *spawnRng : local_rng);
			return type >= 0 && type < NUMITEMS ? itemNameStrings[type + 2] : nullptr;
		}
		return nullptr;
	}

	const char* itemWithinValue(uint32_t, const char* name, int low, int high) override
	{
		for ( int category = 0; category < static_cast<int>(sizeof(categoryNames) / sizeof(categoryNames[0])); ++category )
		{
			if ( std::strcmp(categoryNames[category], name) ) { continue; }
			const int type = itemTypeWithinGoldValue(category, low, high, spawnRng ? *spawnRng : local_rng);
			return type >= 0 && type < NUMITEMS ? itemNameStrings[type + 2] : nullptr;
		}
		return nullptr;
	}

	uint32_t bookLook(const char* title) override { return getBook(title); }

	bool hasLeader(uint32_t id) override
	{
		const Unit found = monster(id);
		return found.stats && found.stats->leader_uid != 0;
	}

	uint32_t leader(uint32_t id) override
	{
		const Unit found = monster(id);
		Entity* const other = found.stats && found.stats->leader_uid ? uidToEntity(found.stats->leader_uid) : nullptr;
		if ( !other ) { return 0; }
		if ( other->behavior == &actPlayer ) { return playerSlot | other->skill[2]; }
		return other->behavior == &actMonster ? other->getUID() : 0;
	}

	uint32_t followed(uint32_t id) override
	{
		const Unit found = monster(id);
		if ( !found.entity ) { return 0; }
		Entity* const other = found.stats->leader_uid ? uidToEntity(found.stats->leader_uid)
			: found.entity->parent ? uidToEntity(found.entity->parent) : nullptr;
		return other && other->getStats() ? unitId(*other) : 0;
	}

	uint32_t summonFollower(uint32_t id, const char* kind, bool mutual) override
	{
		const Unit found = monster(id);
		if ( !found.entity ) { return 0; }
		for ( int type = 0; type < NUMMONSTERS; ++type )
		{
			if ( std::strcmp(monstertypename[type], kind) ) { continue; }
			Entity* const entity = summonMonster(static_cast<Monster>(type), found.entity->x, found.entity->y);
			if ( !entity ) { return 0; }
			entity->parent = found.entity->getUID();
			if ( Stat* const follower = entity->getStats() ) { follower->leader_uid = entity->parent; }
			if ( mutual ) { found.entity->parent = entity->getUID(); }
			entity->seedEntityRNG(spawnRng ? spawnRng->getU32() : local_rng.getU32());
			return entity->getUID();
		}
		return 0;
	}

	const char* attribute(uint32_t id, const char* name) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return ""; }
		static std::string value;
		value = found.stats->getAttribute(name);
		return value.c_str();
	}

	void setAttribute(uint32_t id, const char* name, const char* value) override
	{
		const Unit found = find(id);
		if ( found.stats ) { found.stats->setAttribute(name, value); }
	}

	bool stat(uint32_t id, const char* name, int& value) override
	{
		const Unit found = find(id);
		if ( found.entity && !std::strcmp(name, "con_total") ) { value = found.entity->getCON(); return true; }
		Sint32* const field = found.stats ? statField(*found.stats, name) : nullptr;
		if ( !field ) { return false; }
		value = *field;
		return true;
	}

	bool setStat(uint32_t id, const char* name, int value) override
	{
		const Unit found = find(id);
		Sint32* const field = found.stats ? statField(*found.stats, name) : nullptr;
		if ( !field ) { return false; }
		*field = value;
		return true;
	}

	bool unit(uint32_t id, Scripting::UnitState& out) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return false; }
		out.race = found.player >= 0 && found.stats->ironHillsTraits() ? "iron_hills_dwarf"
			: found.player >= 0 && found.stats->sindarElfTraits() ? "sindar_elf"
			: found.player >= 0 && LonelyMountain::is(*found.stats) ? "lonely_mountain_dwarf"
			: found.player >= 0 && found.stats->hobbitTraits() ? "tuckborough_hobbit" : "";
		out.hp = found.stats->HP;
		out.maxHp = found.stats->MAXHP;
		out.mp = found.stats->MP;
		out.maxMp = found.stats->MAXMP;
		out.classId = found.player >= 0 ? className(found.player) : "";
		out.monster = found.player < 0 ? monstertypename[found.stats->type] : "";
		out.creature = monstertypename[found.stats->type];
		out.player = (id & playerSlot) != 0;
		out.name = found.stats->name;
		if ( found.entity && !(id & playerSlot) )
		{
			out.strafe = found.entity->monsterStrafeDirection;
		}
		out.x = found.entity ? found.entity->x / 16.0 : 0.0;
		out.y = found.entity ? found.entity->y / 16.0 : 0.0;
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

	double healingReceived(uint32_t id) override
	{
		const Unit found = find(id);
		return found.entity ? 100.0 * found.entity->getHealingSpellPotionModifierFromEffects(false) : 100.0;
	}

	bool setStatus(uint32_t id, const char* name, int strength, int ticks) override
	{
		const int effect = addedEffect(name);
		if ( effect < 0 ) { return false; }
		const Unit found = find(id);
		if ( !found.stats ) { return true; }
		if ( strength ) { found.stats->setEffectActive(effect, static_cast<Uint8>(strength)); }
		else { found.stats->clearEffect(effect); }
		found.stats->EFFECTS_TIMERS[effect] = strength ? ticks : 0;
		if ( found.player >= 0 ) { serverUpdateEffects(found.player); }
		return true;
	}

	void restoreMp(uint32_t id, int amount) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return; }
		const int mp = std::min<int>(found.stats->MAXMP, found.stats->MP + amount);
		if ( found.entity ) { found.entity->setMP(mp); }
		else { found.stats->MP = mp; }
	}

	void spendMp(uint32_t id, int amount) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return; }
		const int mp = std::max<int>(0, found.stats->MP - amount);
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
		if ( !found.stats || (found.player >= 0 && LonelyMountain::is(*found.stats)) ) { return; }
		found.stats->MAXMP += amount;
		found.stats->MP += amount;
	}

	int ac(uint32_t id) override
	{
		const Unit found = find(id);
		return found.stats ? AC(found.stats) : 0;
	}

	Modifiers* modifiers(uint32_t id) override
	{
		const Unit found = find(id);
		return found.stats ? &found.stats->modifiers : nullptr;
	}

	int allies(uint32_t id, uint32_t* out, int capacity) override
	{
		const Unit self = find(id);
		if ( !self.entity ) { return 0; }
		int count = 0;
		for ( int i = 0; i < MAXPLAYERS && count < capacity; ++i )
		{
			Entity* other = !client_disconnected[i] && players[i] ? players[i]->entity : nullptr;
			if ( other && other != self.entity && self.entity->checkFriend(other) ) { out[count++] = unitId(*other); }
		}
		for ( node_t* node = map.creatures ? map.creatures->first : nullptr; node && count < capacity; node = node->next )
		{
			Entity* other = static_cast<Entity*>(node->element);
			if ( !other || other == self.entity || other->behavior != &actMonster ) { continue; }
			Stat* otherStats = other->getStats();
			if ( otherStats && (other->monsterAllyIndex >= 0 || otherStats->leader_uid)
				&& self.entity->checkFriend(other) )
			{
				out[count++] = unitId(*other);
			}
		}
		return count;
	}

	bool banner(uint32_t id, double& x, double& y) override
	{
		const Unit found = find(id);
		if ( !found.entity || !found.entity->rallyGeneration ) { return false; }
		const Uint32 age = ::ticks - found.entity->rallyStart;
		if ( !age || age > static_cast<Uint32>(package().rally.seconds * TICKS_PER_SECOND) ) { return false; }
		x = found.entity->rallyX / 16.0;
		y = found.entity->rallyY / 16.0;
		return true;
	}

	int setCount(uint32_t id, const char* set) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return 0; }
		const Item* worn[wornSlots];
		wornItems(*found.stats, worn);
		for ( const auto& known : package().sets )
		{
			if ( known.id == set ) { return piecesWorn(worn, known); }
		}
		return 0;
	}

	bool worn(uint32_t id, int type, int& blessing) override
	{
		const Unit found = find(id);
		if ( !found.stats ) { return false; }
		const Item* items[wornSlots];
		wornItems(*found.stats, items);
		for ( const Item* item : items )
		{
			if ( !item || item->type != type ) { continue; }
			blessing = shouldInvertEquipmentBeatitude(found.stats) ? std::abs(item->beatitude) : item->beatitude;
			return true;
		}
		return false;
	}

	int effect(uint32_t id, const char* name) override
	{
		for ( int effect = 0; effect < static_cast<int>(sizeof(speciesEffectNames) / sizeof(speciesEffectNames[0])); ++effect )
		{
			if ( std::strcmp(speciesEffectNames[effect], name) ) { continue; }
			const Unit found = find(id);
			return found.stats ? found.stats->getEffectActive(effect) : 0;
		}
		const int added = addedEffect(name);
		if ( added >= 0 )
		{
			const Unit found = find(id);
			return found.stats ? found.stats->getEffectActive(added) : 0;
		}
		return -1;
	}

	void damage(uint32_t id, int amount, uint32_t source) override
	{
		const Unit found = find(id);
		if ( !found.stats || !found.entity || found.stats->HP <= 0 ) { return; }
		amount = static_cast<int>(amount
			* Entity::getDamageTableMultiplier(found.entity, *found.stats, DAMAGE_TABLE_MAGIC));
		const Unit from = find(source);
		if ( from.entity && from.entity != found.entity )
		{
			if ( found.entity->behavior == &actPlayer ) { found.entity->setObituary(Language::get(1500)); }
			found.entity->modHP(-amount);
			if ( found.stats->HP <= 0 ) { from.entity->awardXP(found.entity, true, true); }
			return;
		}
		found.entity->modHP(-amount);
	}

	int random(int count) override { return count > 0 ? (spawnRng ? spawnRng->rand() : local_rng.rand()) % count : 0; }

	int enemiesWithin(uint32_t id, double tiles) override
	{
		const Unit found = monster(id);
		return found.entity ? numTargetsAroundEntity(found.entity, tiles * 16.0, PI, MONSTER_TARGET_ENEMY) : 0;
	}

	uint32_t target(uint32_t id) override
	{
		const Unit found = monster(id);
		if ( !found.entity ) { return 0; }
		const Entity* current = uidToEntity(found.entity->monsterTarget);
		return creature(current) ? unitId(*current) : 0;
	}

	bool setTarget(uint32_t id, uint32_t otherId, int holdTicks) override
	{
		const Unit found = monster(id);
		const Unit other = find(otherId);
		if ( !canAct(id) || !other.entity || !other.stats || other.stats->HP <= 0 || found.entity == other.entity ) { return false; }
		Entity& monster = *found.entity;
		// Followers take their orders from their leader.
		if ( monster.monsterAllyIndex >= 0 || found.stats->getEffectActive(EFF_DISORIENTED)
			|| found.stats->getEffectActive(EFF_CONFUSED) ) { return false; }
		// Only a monster that is waiting or already fighting: other states are its own attacks or talk.
		const Sint32 state = monster.monsterState;
		if ( state != MONSTER_STATE_WAIT && state != MONSTER_STATE_ATTACK
			&& state != MONSTER_STATE_PATH && state != MONSTER_STATE_HUNT ) { return false; }
		if ( !monster.checkEnemy(other.entity) ) { return false; }
		if ( uidToEntity(monster.monsterTarget) != other.entity )
		{
			// A script may run in the middle of an attack that still needs what it hit.
			const hit_t saved = hit;
			monster.monsterAcquireAttackTarget(*other.entity, MONSTER_STATE_PATH);
			hit = saved;
			if ( monster.monsterTarget != other.entity->getUID() ) { return false; }
			serverUpdateEntitySkill(&monster, 0);
		}
		if ( holdTicks > 0 ) { holds[monster.getUID()] = { static_cast<Uint32>(monster.monsterTarget), elapsed + static_cast<Uint32>(holdTicks) }; }
		else { holds.erase(monster.getUID()); }
		return true;
	}

	int enemies(uint32_t id, double tiles, uint32_t* out, int capacity) override
	{
		const Unit found = monster(id);
		if ( !found.entity ) { return 0; }
		Entity* const my = found.entity;
		const real_t range = tiles * 16.0;
		const hit_t saved = hit;
		int count = 0;
		const auto consider = [&](Entity* other) {
			if ( !other || other == my || count >= capacity || entityDist(my, other) > range ) { return; }
			const Stat* otherStats = other->getStats();
			if ( !otherStats || otherStats->HP <= 0 || !other->monsterIsTargetable() || other->isInvisible()
				|| !my->checkEnemy(other) ) { return; }
			if ( inOpen(*my, *other, range) ) { out[count++] = unitId(*other); }
		};
		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( !client_disconnected[i] && players[i] ) { consider(players[i]->entity); }
		}
		for ( node_t* node = map.creatures ? map.creatures->first : nullptr; node; node = node->next )
		{
			Entity* other = static_cast<Entity*>(node->element);
			if ( other && other->behavior == &actMonster && other->monsterAllyGetPlayerLeader() ) { consider(other); }
		}
		hit = saved;
		return count;
	}

	bool hasSightOf(uint32_t id, uint32_t otherId) override
	{
		const Unit found = monster(id);
		const Unit other = find(otherId);
		if ( !found.entity || !other.entity || !other.stats || other.stats->HP <= 0 || found.entity == other.entity
			|| !other.entity->monsterIsTargetable() || !found.entity->checkEnemy(other.entity) ) { return false; }
		const hit_t saved = hit;
		const bool open = inOpen(*found.entity, *other.entity, entityDist(found.entity, other.entity) + 16.0);
		hit = saved;
		return open;
	}

	void support(uint32_t id, uint32_t allyId, const char* ability) override
	{
		if ( find(id).entity && find(allyId).entity ) { queueSupport(id, allyId, ability); }
	}

	bool canReach(uint32_t id, uint32_t otherId) override
	{
		const Unit found = monster(id);
		const Unit other = find(otherId);
		if ( !found.entity || !other.entity ) { return false; }
		list_t* const path = generatePath(static_cast<int>(found.entity->x / 16), static_cast<int>(found.entity->y / 16),
			static_cast<int>(other.entity->x / 16), static_cast<int>(other.entity->y / 16),
			found.entity, other.entity, GeneratePathTypes::GENERATE_PATH_BOSS_TRACKING_IDLE);
		if ( !path ) { return false; }
		list_FreeAll(path);
		free(path);
		return true;
	}

	void warn(uint32_t id, uint32_t otherId) override
	{
		const Unit found = monster(id);
		const Unit other = find(otherId);
		if ( !found.entity || !found.stats || !other.entity ) { return; }
		found.entity->lookAtEntity(*other.entity);
		// A pack turning at once should not fill the message log.
		if ( other.player >= 0 && (!warned[other.player] || elapsed - warned[other.player] >= 3 * TICKS_PER_SECOND) )
		{
			warned[other.player] = elapsed;
			// A content variant goes by its own name, not its species'.
			const auto* variant = Enemies::of(found.entity->getUID());
			const std::string name = variant && !variant->name.empty() ? variant->name : getMonsterLocalizedName(found.stats->type);
			messagePlayerColor(other.player, MESSAGE_COMBAT, makeColorRGB(255, 160, 0), "The %s turns on you!", name.c_str());
		}
	}

	bool sneaking(uint32_t id) override
	{
		const Unit found = find(id);
		return found.stats && found.stats->sneaking;
	}

	// A stock special in progress, or anything that stops a monster choosing, ends an action.
	bool canAct(uint32_t id) override
	{
		const Unit found = monster(id);
		if ( !found.stats || found.stats->HP <= 0 || found.entity->monsterSpecialState != 0 ) { return false; }
		for ( int effect : { EFF_PARALYZED, EFF_STUNNED, EFF_ASLEEP, EFF_FEAR, EFF_PACIFY } )
		{
			if ( found.stats->getEffectActive(effect) ) { return false; }
		}
		return true;
	}

	bool hold(uint32_t id, const char* category) override { return take(id, category, false); }
	bool holdStack(uint32_t id, const char* category) override { return take(id, category, true); }

	bool take(uint32_t id, const char* category, bool stack)
	{
		const Unit found = monster(id);
		if ( !found.stats ) { return false; }
		const Category any = static_cast<Category>(-1);
		const bool spellbook = !std::strcmp(category, "spellbook");
		node_t* node = nullptr;
		if ( spellbook ) { node = itemNodeInInventory(found.stats, -1, SPELLBOOK); }
		else if ( !std::strcmp(category, "thrown") ) { node = itemNodeInInventory(found.stats, -1, THROWN); }
		else if ( !std::strcmp(category, "potion") ) { node = itemNodeInInventory(found.stats, -1, POTION); }
		else if ( !std::strcmp(category, "random_thrown") ) { node = itemNodeInInventory(found.stats, -1, THROWN, true); }
		else if ( !std::strcmp(category, "random_potion") ) { node = itemNodeInInventory(found.stats, -1, POTION, true); }
		else if ( !std::strcmp(category, "booze") ) { node = itemNodeInInventory(found.stats, POTION_BOOZE, any); }
		else if ( !std::strcmp(category, "healing_potion") )
		{
			node = itemNodeInInventory(found.stats, POTION_EXTRAHEALING, any);
			if ( !node ) { node = itemNodeInInventory(found.stats, POTION_HEALING, any); }
		}
		else
		{
			const auto item = ItemTooltips.itemNameStringToItemID.find(category);
			if ( item == ItemTooltips.itemNameStringToItemID.end() ) { return false; }
			node = itemNodeInInventory(found.stats, static_cast<ItemType>(item->second), any);
		}
		// A cursed weapon stays in hand, except that casters always reach their spellbook.
		const bool book = node && itemCategory(static_cast<Item*>(node->element)) == SPELLBOOK;
		return node && swapMonsterWeaponWithInventoryItem(found.entity, found.stats, node, stack, book);
	}

	void afflict(uint32_t id, const char* name, int ticks, uint32_t source) override
	{
		const Unit found = find(id);
		const int effect = effectIndex(name);
		if ( !found.entity || effect < 0 ) { return; }
		found.stats->setEffectActive(effect, 1);
		found.stats->EFFECTS_TIMERS[effect] = ticks;
		strike.inflicted = true;
		if ( effect == EFF_POISONED )
		{
			strike.poisoned = true;
			const Unit by = find(source);
			if ( by.entity ) { found.stats->poisonKiller = by.entity->getUID(); }
		}
		if ( id & playerSlot ) { serverUpdateEffects(found.entity->skill[2]); }
	}

	bool strengthen(uint32_t id, const char* name, int strength, int ticks, uint32_t source) override
	{
		const Unit found = find(id);
		const int effect = effectIndex(name);
		return found.entity && effect >= 0
			&& found.entity->setEffect(effect, static_cast<Uint8>(strength), ticks, false, true, false);
	}

	int effectTicks(uint32_t id, const char* name) override
	{
		const Unit found = find(id);
		const int effect = effectIndex(name);
		return found.stats && effect >= 0 ? found.stats->EFFECTS_TIMERS[effect] : 0;
	}

	void tell(uint32_t id, int line, int filtered) override
	{
		const Unit found = find(id);
		if ( found.entity && (id & playerSlot) )
		{
			messagePlayer(found.entity->skill[2], MESSAGE_COMBAT, Language::get(arachnophobia_filter ? filtered : line));
		}
	}

	void gore(uint32_t id, int sprite, int count) override
	{
		const Unit found = find(id);
		for ( int i = 0; found.entity && i < count; ++i )
		{
			serverSpawnGibForClient(spawnGib(found.entity, sprite));
		}
	}

	void sparkle(uint32_t id, int sprite) override
	{
		const Unit found = find(id);
		if ( found.entity ) { spawnMagicEffectParticles(found.entity->x, found.entity->y, found.entity->z, sprite); }
	}

	void stealArmor(uint32_t id, uint32_t victim) override
	{
		const Unit thief = find(id), other = find(victim);
		if ( thief.entity && other.entity ) { thief.entity->stealArmorFrom(*other.entity); }
	}

	bool inStance(uint32_t id, const char* name) override
	{
		const Unit found = monster(id);
		return found.entity && found.entity->monsterSpecialState
			&& found.entity->monsterSpecialState == monsterStanceState(found.stats->type, name);
	}

	bool pose(uint32_t id, const char* name) override
	{
		const Unit found = monster(id);
		const int state = !*name || !found.stats ? 0 : monsterStanceState(found.stats->type, name);
		if ( *name && !state ) { return false; }
		const auto stance = stances.find(id);
		// Ending a stance leaves alone whatever has since replaced it. A double throw ends as a single one.
		const bool mine = found.entity && stance != stances.end() && (found.entity->monsterSpecialState == stance->second
			|| (stance->second == INSECTOID_DOUBLETHROW_FIRST && found.entity->monsterSpecialState == INSECTOID_DOUBLETHROW_SECOND));
		if ( found.entity && (state || mine) )
		{
			found.entity->monsterSpecialState = state;
			serverUpdateEntitySkill(found.entity, 33);
		}
		if ( state ) { stances[id] = state; }
		else { stances.erase(id); }
		return true;
	}

	std::unordered_map<uint32_t, int> stances; // what each scripted stance set

	bool posed(uint32_t id) override
	{
		const Unit found = monster(id);
		const auto stance = stances.find(id);
		return found.entity && stance != stances.end() && found.entity->monsterSpecialState == stance->second;
	}

	bool hasItem(uint32_t id, const char* name) override
	{
		const Unit found = monster(id);
		const auto item = ItemTooltips.itemNameStringToItemID.find(name);
		return found.entity && item != ItemTooltips.itemNameStringToItemID.end()
			&& itemNodeInInventory(found.stats, item->second, static_cast<Category>(-1));
	}

	bool perform(uint32_t id, const char* name) override
	{
		const Unit found = monster(id);
		// An attack begun as a pose, or as a state the engine's attack code carries out.
		if ( !std::strcmp(name, "magic_windup3") )
		{
			if ( found.entity ) { found.entity->attack(MONSTER_POSE_MAGIC_WINDUP3, 0, nullptr); }
			return true;
		}
		const int state = found.stats ? monsterStanceState(found.stats->type, name) : monsterStanceState(NOTHING, name);
		if ( state && found.entity )
		{
			found.entity->monsterSpecialState = state;
			if ( !std::strcmp(name, "defensive_stance") )
			{
				// Circle, unless the leader is already circling and the toss says to stand.
				Entity* const leader = found.stats->leader_uid ? uidToEntity(found.stats->leader_uid)
					: found.entity->parent ? uidToEntity(found.entity->parent) : nullptr;
				if ( leader && leader->monsterStrafeDirection != 0 && local_rng.rand() % 2 == 0 )
				{
					found.entity->monsterStrafeDirection = 0;
				}
				else
				{
					found.entity->setBugbearStrafeDir(true);
				}
			}
		}
		return state != 0;
	}

	void teleportNear(uint32_t id, uint32_t target) override
	{
		const Unit found = monster(id);
		const Unit other = find(target);
		if ( !found.entity || !other.entity ) { return; }
		// Until its cooldown starts, the incubus is marked as on its way.
		if ( found.stats->type == INCUBUS ) { found.entity->monsterSpecialState = INCUBUS_TELEPORT; }
		found.entity->incubusTeleportToTarget(other.entity);
	}

	void attackNow(uint32_t id) override
	{
		const Unit found = monster(id);
		if ( found.entity ) { found.entity->monsterHitTime = HITRATE * 2; }
	}

	void release(uint32_t id) override
	{
		const Unit found = monster(id);
		if ( !found.stats || found.stats->HP <= 0 ) { return; } // the dead drop what they hold
		Item* const held = found.stats->weapon;
		const Category borrowed = held ? itemCategory(held) : WEAPON;
		if ( held && borrowed != SPELLBOOK && borrowed != POTION && borrowed != THROWN ) { return; }
		if ( node_t* node = itemNodeInInventory(found.stats, -1, WEAPON) )
		{
			swapMonsterWeaponWithInventoryItem(found.entity, found.stats, node, false, true);
		}
		else if ( held )
		{
			monsterUnequipSlotFromCategory(found.stats, &found.stats->weapon, borrowed);
		}
	}

	int cooldown(uint32_t id) override
	{
		const Unit found = monster(id);
		return found.entity ? found.entity->monsterSpecialTimer : 0;
	}

	void setCooldown(uint32_t id, int ticks) override
	{
		const Unit found = monster(id);
		if ( found.entity ) { found.entity->monsterSpecialTimer = ticks; }
	}

	bool held(uint32_t id, int hand, std::string& item, bool& cursed) override
	{
		const int player = static_cast<int>(id & ~playerSlot);
		if ( !(id & playerSlot) || player >= MAXPLAYERS || !stats[player] ) { return false; }
		Item* const equipped = hand ? stats[player]->shield : stats[player]->weapon;
		if ( !equipped ) { return false; }
		item = itemNameStrings[equipped->type + 2];
		cursed = !equipped->canUnequip(stats[player]);
		return true;
	}

	bool unequip(uint32_t id, int hand) override
	{
		std::string item;
		bool cursed = false;
		if ( !held(id, hand, item, cursed) || cursed ) { return false; }
		const int player = static_cast<int>(id & ~playerSlot);
		if ( players[player]->isLocalPlayer() )
		{
			unequipHand(player, hand);
		}
		else if ( multiplayer == SERVER && !client_disconnected[player] )
		{
			strcpy(reinterpret_cast<char*>(net_packet->data), "UNEQ");
			net_packet->data[4] = static_cast<Uint8>(hand);
			net_packet->address = net_clients[player - 1];
			net_packet->len = 5;
			sendPacketSafe(net_sock, -1, net_packet, player - 1);
		}
		return true;
	}

	void log(const char* message) override { printlog("[Content] %s", message); }
};

GameWorld world;
Scripting::Session session;
int lastWorn[MAXPLAYERS][wornSlots]; // item type per slot, for equipment_changed
bool seenWorn[MAXPLAYERS];

bool ready()
{
	if ( multiplayer == CLIENT ) { return false; } // built-in scripts run with or without a package
	if ( session.loaded() ) { return true; }
	std::string error;
	if ( session.load(package(), &world, error) ) { return true; }
	printlog("[Content] %s", error.c_str()); // mounting already checked these scripts
	return false;
}

void fire(Scripting::Event& event, int player)
{
	event.unit = playerSlot | static_cast<uint32_t>(player);
	event.classId = className(player);
	session.fire(event);
}

// Plain item and set bonuses need no script. Rebuilt every tick from what is worn,
// so they survive loading and never need saving. Returns a bit for each slot that changed.
unsigned applyGear(int player)
{
	Stat& stat = *stats[player];
	const Item* worn[wornSlots];
	wornItems(stat, worn);
	unsigned changed = 0;
	// Hands are compared by what they hold, whether or not it belongs there.
	const Item* const held[2] = { stat.weapon, stat.shield };
	for ( int i = 0; i < wornSlots; ++i )
	{
		const int type = worn[i] ? static_cast<int>(worn[i]->type) : -1;
		const Item* const now = i < 2 ? held[i] : worn[i];
		const int seen = now ? static_cast<int>(now->type) : -1;
		if ( !seenWorn[player] || lastWorn[player][i] != seen ) { changed |= 1u << i; }
		lastWorn[player][i] = seen;
		const auto item = package().items.find(type);
		const std::string source = "gear:" + std::to_string(i);
		if ( item != package().items.end() ) { auto bonus = item->second.bonuses;
			if ( !item->second.gem.empty() )
			{
				for ( int& n : bonus.value ) { n = std::clamp(n * worn[i]->runeRank(), -modifierLimit, modifierLimit); }
			}
			stat.modifiers.set(source, bonus); }
		else { stat.modifiers.clear(source); }
	}
	seenWorn[player] = true;
	for ( const auto& set : package().sets )
	{
		const int count = piecesWorn(worn, set);
		ModifierValues total;
		bool any = false;
		for ( const auto& step : set.bonuses )
		{
			if ( step.first > count ) { break; }
			any = true;
			for ( int i = 0; i < MOD_COUNT; ++i ) { total.value[i] += step.second.value[i]; }
		}
		if ( any ) { stat.modifiers.set("set:" + set.id, total); }
		else { stat.modifiers.clear("set:" + set.id); }
	}
	return changed;
}

void sync(int player)
{
	Modifiers& modifiers = stats[player]->modifiers;
	if ( !modifiers.changed() && !(modifiers.any() && elapsed % resendInterval == 0) ) { return; }
	for ( int i = 1; i < MAXPLAYERS; ++i )
	{
		if ( client_disconnected[i] || players[i]->isLocalPlayer() ) { continue; }
		ModifierPacket::write(net_packet->data, player, modifiers.values());
		net_packet->address = net_clients[i - 1];
		net_packet->len = ModifierPacket::size;
		sendPacketSafe(net_sock, -1, net_packet, i - 1);
	}
	modifiers.markSent();
}
}

void reset()
{
	session.close();
	elapsed = 0;
	std::fill(std::begin(seenWorn), std::end(seenWorn), false);
}

void chestLoot(list_t& inventory, BaronyRNG& rng)
{
	if ( multiplayer == CLIENT ) { return; }
	for ( const auto& table : package().loot )
	{
		// Both rolls are always made, so one table does not shift the next.
		const int chance = rng.rand() % 100;
		const int pick = rng.rand() % static_cast<int>(table.items.size());
		const int status = WORN + rng.rand() % 3;
		const Uint32 appearance = rng.rand();
		if ( currentlevel >= table.minFloor && chance < table.chestPercent )
		{
			newItem(static_cast<ItemType>(table.items[pick]), static_cast<Status>(status), 0, 1,
				appearance, false, &inventory);
		}
	}
}

void monsterLoot(Entity& monster, Stat& stat)
{
	if ( multiplayer == CLIENT ) { return; }
	// Followers, summons and built gadgets would make drops farmable; shopkeepers are not monsters.
	if ( monster.monsterAllyGetPlayerLeader() || monster.monsterAllySummonRank != 0
		|| !stat.getAttribute("revenant_skeleton").empty() || stat.type == SHOPKEEPER
		|| stat.type == HOLOGRAM || stat.type == MONSTER_ADORCISED_WEAPON || stat.type == GYROBOT
		|| stat.type == SENTRYBOT || stat.type == SPELLBOT || stat.type == DUMMYBOT )
	{
		return;
	}
	const std::string special = stat.getAttribute("special_npc");
	const EnemyDefinition* const variant = Enemies::of(stat);
	if ( variant ) { Enemies::dropLoot(*variant, stat); }
	for ( const auto& table : package().loot )
	{
		const bool boss = table.bosses.count(monstertypename[stat.type]) || table.bosses.count(special)
			|| (variant && table.bosses.count(variant->id));
		const int chance = boss ? table.bossPermille : table.monsterPermille;
		if ( currentlevel < table.minFloor || static_cast<int>(local_rng.rand() % 1000) >= chance ) { continue; }
		const int type = table.items[local_rng.rand() % table.items.size()];
		newItem(static_cast<ItemType>(type), static_cast<Status>(WORN + local_rng.rand() % 3), 0, 1,
			local_rng.rand(), false, &stat.inventory);
	}
}

void shopStock(list_t& inventory, int storeType, BaronyRNG& rng)
{
	constexpr int armsAndArmor = 0, jewelry = 2, general = 9;
	if ( multiplayer == CLIENT || (storeType != armsAndArmor && storeType != jewelry && storeType != general) )
	{
		return;
	}
	for ( const auto& table : package().loot )
	{
		if ( !table.shopPrice || currentlevel < table.minFloor ) { continue; }
		std::vector<int> fits;
		for ( int type : table.items )
		{
			const Category category = items[type].category;
			if ( storeType == general || (storeType == armsAndArmor && category == ARMOR)
				|| (storeType == jewelry && (category == RING || category == AMULET)) )
			{
				fits.push_back(type);
			}
		}
		if ( fits.empty() ) { continue; }
		const int type = fits[rng.rand() % fits.size()];
		newItem(static_cast<ItemType>(type), static_cast<Status>(WORN + rng.rand() % 3), 0, 1,
			rng.rand(), false, &inventory);
	}
}

int shopPrice(int itemType)
{
	for ( const auto& table : package().loot )
	{
		if ( table.shopPrice && std::find(table.items.begin(), table.items.end(), itemType) != table.items.end() )
		{
			return table.shopPrice;
		}
	}
	return 0;
}

bool classicEnding(const char* mapName)
{
	if ( !(svFlags & SV_FLAG_CLASSIC) ) { return false; }
	return package().baronEndsClassicRun || std::strncmp(mapName, "Boss", 4);
}

void runStart(int player)
{
	if ( !ready() ) { return; }
	Scripting::Event event;
	event.name = "run_start";
	fire(event, player);
}

static void monsterTargets();

void update()
{
	if ( multiplayer == CLIENT || intro ) { return; }
	++elapsed;
	Enemies::update();
	GondorHorn::update();
	session.tick();
	// Expire before the handlers run, so one that keeps setting a modifier never lets it lapse.
	for ( int i = 0; i < MAXPLAYERS; ++i )
	{
		if ( stats[i] ) { stats[i]->modifiers.advance(); }
	}
	for ( node_t* node = map.creatures ? map.creatures->first : nullptr; node; node = node->next )
	{
		Entity* entity = static_cast<Entity*>(node->element);
		if ( !entity || entity->behavior != &actMonster ) { continue; }
		if ( Stat* monster = entity->getStats() ) { monster->modifiers.advance(); }
	}
	for ( int i = 0; i < MAXPLAYERS; ++i )
	{
		if ( client_disconnected[i] || !players[i] || !players[i]->entity || !stats[i] ) { continue; }
		auto& remaining = stats[i]->MISC_FLAGS[Stat::kegTicks];
		// Clients only display the cooldown, so refresh their copy once a second.
		if ( remaining > 0 && --remaining % TICKS_PER_SECOND == 0 ) { serverUpdateEntityStatFlag(players[i]->entity, Stat::kegTicks); }
		LonelyMountain::tick(i, elapsed);
		const unsigned changed = applyGear(i);
		if ( changed && ready() )
		{
			Scripting::Event event;
			event.name = "equipment_changed";
			event.changed = changed;
			fire(event, i);
		}
	}
	if ( elapsed % updateInterval == 0 && ready() )
	{
		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( client_disconnected[i] || !players[i] || !players[i]->entity || !stats[i] || stats[i]->HP <= 0 ) { continue; }
			Scripting::Event event;
			event.name = "update";
			event.ticks = updateInterval;
			event.floor = currentlevel + (secretlevel ? 1000 : 0);
			fire(event, i);
		}
	}
	if ( ready() )
	{
		std::vector<Support> given;
		given.swap(supports);
		for ( const Support& support : given )
		{
			const int player = static_cast<int>(support.giver & ~playerSlot);
			if ( client_disconnected[player] || !players[player] || !players[player]->entity ) { continue; }
			Scripting::Event event;
			event.name = "ally_support";
			event.target = support.ally;
			event.ability = support.ability;
			fire(event, player);
		}
		monsterTargets();
	}
	if ( multiplayer == SERVER )
	{
		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( stats[i] ) { sync(i); }
		}
	}
}

// What a monster_attack or monster_think handler is told about the monster.
static Scripting::Event monsterEvent(const char* name, Entity& monster, Stat& stat, double distance)
{
	Scripting::Event event;
	event.name = name;
	event.unit = monster.getUID();
	event.monster = monstertypename[stat.type];
	event.variant = stat.getAttribute("content_enemy");
	event.distance = distance / 16.0;
	event.armed = stat.weapon != nullptr;
	event.spellbook = stat.weapon && itemCategory(stat.weapon) == SPELLBOOK;
	event.ranged = monster.hasRangedWeapon() && !event.spellbook;
	return event;
}

Strike monsterStrike(Entity& attacker, Stat& stat, Entity& victim, bool graze, bool charged)
{
	if ( !ready() || !victim.getStats() ) { return Strike(); }
	Scripting::Event event = monsterEvent("monster_strike", attacker, stat, 0.0);
	event.unit = unitId(attacker);
	event.target = unitId(victim);
	event.graze = graze;
	event.charged = charged;
	world.strike = Strike();
	session.fire(event);
	return world.strike;
}

bool monsterAttack(Entity& monster, Stat& stat, double distance, bool& slam, bool& skip)
{
	slam = skip = false;
	if ( !ready() ) { return false; }
	const uint32_t id = monster.getUID();
	session.takeSkipAttack(); // nothing left over from another monster
	if ( session.acting(id) )
	{
		session.attackReady(id);
		skip = session.takeSkipAttack();
		return true;
	}
	Scripting::Event event = monsterEvent("monster_attack", monster, stat, distance);
	session.fire(event);
	// The slam is the crystal golem's animation; other species have none.
	slam = stat.type == CRYSTALGOLEM && event.attack == "slam";
	skip = session.takeSkipAttack();
	return session.acting(id);
}

static const char* itemKind(const Item& item)
{
	if ( item.isShield() ) { return "shield"; }
	switch ( itemCategory(&item) )
	{
		case WEAPON: break;
		default: return "other";
	}
	switch ( getWeaponSkill(&item) )
	{
		case PRO_SWORD: return "sword";
		case PRO_AXE: return "axe";
		case PRO_MACE: return "mace";
		case PRO_POLEARM: return "polearm";
		case PRO_RANGED: return "ranged";
		default: return "other";
	}
}

int monsterLook(Entity& monster, Stat& stat, int slot, const Item& item)
{
	if ( !ready() || !session.handles("monster_look") ) { return lookDefault; }
	// Asked once for each item a monster shows on this floor, then remembered.
	struct Shown { int item = -1; int look = lookDefault; };
	static std::map<std::pair<uint32_t, int>, Shown> shown;
	static uint64_t floor = 0;
	const uint64_t now = (static_cast<uint64_t>(mapseed) << 32) | static_cast<uint32_t>(currentlevel * 2 + (secretlevel ? 1 : 0) + 1);
	if ( floor != now ) { shown.clear(); floor = now; }
	Shown& last = shown[std::make_pair(monster.getUID(), slot)];
	if ( last.item == item.type ) { return last.look; }
	Scripting::Event event = monsterEvent("monster_look", monster, stat, 0.0);
	// A polymorphed variant looks like what it has become.
	const EnemyDefinition* const variant = Enemies::of(stat);
	event.variant = variant ? variant->id : "";
	event.slot = Scripting::slotNames[slot];
	event.item = itemNameStrings[item.type + 2];
	event.kind = itemKind(item);
	session.fire(event);
	last.item = item.type;
	last.look = event.hidden ? lookHidden : lookDefault;
	if ( !event.model.empty() )
	{
		const std::string path = "game/models/held/" + event.model + ".vox";
		const int model = ExtraModels::find(path);
		if ( model >= 0 ) { last.look = model; }
		else { printlog("monster_look: there is no %s", path.c_str()); }
	}
	return last.look;
}

int monsterSound(Entity& monster, int stock, int sound, const char* cue)
{
	// A sound a script itself sets off is left as it is: scripts are not re-entered.
	if ( !ready() || session.running() || !session.handles("monster_sound") ) { return sound; }
	Stat* const stat = monster.getStats();
	if ( !stat ) { return sound; }
	const auto among = [stock](Sint32 first, int count)
	{
		const int from = static_cast<Uint16>(first);
		return stock >= from && stock < from + std::max(1, count);
	};
	Scripting::Event event = monsterEvent("monster_sound", monster, *stat, 0.0);
	// A polymorphed variant sounds like what it has become.
	const EnemyDefinition* const variant = Enemies::of(*stat);
	event.variant = variant ? variant->id : "";
	event.moment = cue ? cue
		: among(monster.skill[11], monster.skill[12]) ? "spot"                 // MONSTER_SPOTSND
		: among(monster.skill[19], stat->monster_idlevar) ? "idle" : "other";  // MONSTER_IDLESND
	event.sound = sound;
	session.fire(event);
	return event.sound < 0 ? 65535 : event.sound; // no such sound, so nothing plays
}

void monsterSpawn(Entity& monster, Stat& stat, int defaultItems,
	std::initializer_list<std::pair<const char*, int>> traits)
{
	if ( !ready() ) { return; }
	Scripting::Event event = monsterEvent("monster_spawn", monster, stat, 0.0);
	event.floor = currentlevel;
	event.defaultItems = defaultItems;
	event.traits.assign(traits.begin(), traits.end());
	session.fire(event);
	Enemies::dressed(monster, stat);
}

bool monsterThink(Entity& monster, Stat& stat, Entity* target, double distance)
{
	if ( !ready() ) { return false; }
	const uint32_t id = monster.getUID();
	if ( session.acting(id) ) { return true; }
	// Five times a second, between attacks and other specials, as stock specials were rolled. The
	// end of a plain swing (pose 1) has an event of its own, for specials that may start there.
	const bool recovering = monster.monsterAttack == 1 && monster.monsterAttackTime >= 25;
	if ( ::ticks % 10 || (monster.monsterAttack && !recovering) || monster.monsterSpecialState
		|| stat.getEffectActive(EFF_FEAR) ) { return false; }
	Scripting::Event event = monsterEvent(recovering ? "monster_recover" : "monster_think", monster, stat, distance);
	if ( target && target->getStats() ) { event.target = unitId(*target); }
	session.fire(event);
	// An action, teleport or attack stands in for the engine's choice of weapon.
	return session.acting(id) || monster.monsterSpecialState || (!recovering && monster.monsterAttack);
}

void cancelActions()
{
	holds.clear();
	supports.clear();
	session.cancelActions();
}

void unequipHand(int player, int hand)
{
	if ( player < 0 || player >= MAXPLAYERS || !players[player]->isLocalPlayer() || !stats[player] ) { return; }
	Item** const slot = hand ? &stats[player]->shield : &stats[player]->weapon;
	Item* const item = *slot;
	if ( !item || !item->canUnequip(stats[player]) ) { return; }
	const ItemType type = item->type;
	const Status status = item->status;
	const Sint16 beatitude = item->beatitude;
	const int count = item->count;
	const Uint32 appearance = item->appearance;
	const bool identified = item->identified;
	// Refused while the hand is busy or the backpack is full; scripts ask again.
	const EquipItemResult result = equipItem(item, slot, player, true);
	if ( multiplayer == CLIENT && result == EQUIP_ITEM_SUCCESS_UNEQUIP )
	{
		clientSendEquipUpdateToServer(hand ? EQUIP_ITEM_SLOT_SHIELD : EQUIP_ITEM_SLOT_WEAPON, result, player,
			type, status, beatitude, count, appearance, identified);
	}
}

Buff beforeConsume(int player, const Item& item, const char* category)
{
	Buff buff;
	if ( !ready() || !players[player] || !players[player]->entity ) { return buff; }
	Scripting::Event event;
	event.name = "before_consume";
	event.item = itemNameStrings[item.type + 2];
	event.category = category;
	event.minutes = buff.minutes;
	fire(event, player);
	buff.minutes = event.minutes;
	buff.strength = event.strength;
	return buff;
}

bool preventDurabilityLoss(int player, const Item& item)
{
	if ( player < 0 || player >= MAXPLAYERS || !ready() ) { return false; }
	Scripting::Event event;
	event.name = "before_durability_loss";
	event.ranged = isRangedWeapon(item);
	event.item = itemNameStrings[item.type + 2];
	for ( const auto& set : package().sets )
	{
		if ( std::find(set.pieces.begin(), set.pieces.end(), static_cast<int>(item.type)) != set.pieces.end() )
		{
			event.set = set.id;
			break;
		}
	}
	fire(event, player);
	return event.cancel;
}

bool modifiersSettled() { return elapsed >= 2 * updateInterval; }

void damage(Entity& target, Entity* attacker, const char* type, int& amount, bool reportAbsorbed)
{
	const bool absorbed = reportAbsorbed && amount <= 0;
	// Arrows, bolts, stones and thrown weapons.
	if ( amount > 0 && attacker && attacker != &target && attacker->behavior == &actPlayer && !std::strcmp(type, "ranged") )
	{
		if ( const int percent = stats[attacker->skill[2]]->modifiers.total(MOD_RANGED_DAMAGE) )
		{
			// A fraction of a point is a chance of a point, so small hits keep the whole bonus over time.
			const int scaled = amount * std::max(0, 100 + percent);
			amount = scaled / 100 + (local_rng.rand() % 100 < scaled % 100 ? 1 : 0);
		}
	}
	int lost = amount;
	if ( (amount > 0 || absorbed) && target.behavior == &actPlayer && ready() )
	{
		const int player = target.skill[2];
		Scripting::Event event;
		event.name = "before_damage";
		event.type = type;
		event.blocked = stats[player]->defending && stats[player]->shield;
		event.amount = absorbed ? 0 : amount;
		fire(event, player);
		lost = event.amount;
	}
	if ( (amount > 0 || absorbed) && target.behavior == &actPlayer )
	{
		const Stat& hit = *stats[target.skill[2]];
		lost = LonelyMountain::hit(target, lost, hit.defending && hit.shield);
	}
	else if ( amount > 0 && target.behavior == &actMonster && ready() )
	{
		if ( Stat* targetStats = target.getStats() )
		{
			Scripting::Event event = monsterEvent("monster_damaged", target, *targetStats, 0.0);
			event.type = type;
			event.amount = amount;
			if ( creature(attacker) && attacker != &target ) { event.attacker = unitId(*attacker); }
			session.fire(event);
		}
	}
	target.modHP(-lost);
	if ( !absorbed ) { amount = lost; }
}

void supported(Entity* caster, Entity& ally, const char* ability)
{
	if ( multiplayer == CLIENT || !caster || caster->behavior != &actPlayer || !creature(&ally)
		|| !caster->checkFriend(&ally) ) { return; }
	queueSupport(unitId(*caster), unitId(ally), ability);
}

void playerHealed(Entity* healer, Entity& target, int amount)
{
	if ( amount <= 0 || !healer || healer == &target || healer->behavior != &actPlayer || !creature(&target) || !ready() ) { return; }
	Scripting::Event event;
	event.name = "player_heal";
	event.target = unitId(target);
	event.amount = amount;
	fire(event, healer->skill[2]);
}

bool keepsTarget(const Entity& monster, const Entity& other)
{
	if ( holds.empty() || !creature(&other) ) { return false; }
	const auto found = holds.find(monster.getUID());
	if ( found == holds.end() || elapsed >= found->second.until || monster.monsterTarget != found->second.target ) { return false; }
	// Fear and confusion outrank a script's choice.
	if ( Stat* stats = const_cast<Entity&>(monster).getStats(); stats && (stats->getEffectActive(EFF_FEAR) || stats->getEffectActive(EFF_CONFUSED)) ) { return false; }
	const Entity* held = uidToEntity(monster.monsterTarget);
	const Stat* heldStats = held ? const_cast<Entity*>(held)->getStats() : nullptr;
	return held && held != &other && heldStats && heldStats->HP > 0;
}

// About once a second for every monster that is fighting or chasing, each on its own tick.
static void monsterTargets()
{
	std::vector<Uint32> due;
	for ( node_t* node = map.creatures ? map.creatures->first : nullptr; node; node = node->next )
	{
		Entity* entity = static_cast<Entity*>(node->element);
		if ( !entity || entity->behavior != &actMonster || (elapsed + entity->getUID()) % TICKS_PER_SECOND ) { continue; }
		const Sint32 state = entity->monsterState;
		if ( state == MONSTER_STATE_ATTACK || state == MONSTER_STATE_PATH || state == MONSTER_STATE_HUNT )
		{
			due.push_back(entity->getUID());
		}
	}
	for ( Uint32 id : due )
	{
		Entity* entity = uidToEntity(id);
		Stat* monster = entity ? entity->getStats() : nullptr;
		Entity* target = entity ? uidToEntity(entity->monsterTarget) : nullptr;
		if ( !monster || monster->HP <= 0 || !creature(target) ) { continue; }
		Scripting::Event event = monsterEvent("monster_target", *entity, *monster, entityDist(entity, target));
		event.target = unitId(*target);
		session.fire(event);
	}
}

void consumed(int player, int itemType, const char* category)
{
	if ( !ready() || !players[player] || !players[player]->entity ) { return; }
	Scripting::Event event;
	event.name = "consume";
	event.item = itemNameStrings[itemType + 2];
	event.category = category;
	fire(event, player);
}

void mealBuff(int player, int itemType, int effect, int strength, int ticks)
{
	if ( !ready() || !players[player] || !players[player]->entity || ticks <= 0 ) { return; }
	Scripting::Event event;
	event.name = "meal_buff";
	event.item = itemNameStrings[itemType + 2];
	event.effect = speciesEffectNames[effect];
	event.strength = strength;
	event.ticks = ticks;
	fire(event, player);
}

void spellHit(Entity& caster, Entity& target, int spellID, int power)
{
	if ( caster.behavior != &actPlayer || !ready() ) { return; }
	for ( const auto& spell : package().spells )
	{
		const auto found = allGameSpells.find(spellID);
		if ( found == allGameSpells.end() || spell.internalName != found->second->spell_internal_name ) { continue; }
		Scripting::Event event;
		event.name = "spell_hit";
		event.spell = spell.internalName;
		event.target = unitId(target);
		event.power = power;
		fire(event, caster.skill[2]);
		return;
	}
}

bool spellDefined(int spellID)
{
	const auto found = allGameSpells.find(spellID);
	return found != allGameSpells.end() && spellDefinition(found->second->spell_internal_name);
}

void spellCast(Entity& caster, const char* spell)
{
	if ( caster.behavior != &actPlayer || !ready() ) { return; }
	Scripting::Event event;
	event.name = "spell_cast";
	event.spell = spell;
	fire(event, caster.skill[2]);
}
}
}
