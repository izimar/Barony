#include "../main.hpp"
#include "../game.hpp"
#include "../net.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../scores.hpp"
#include "../items.hpp"
#include "../player.hpp"
#include "../prng.hpp"
#include "../collision.hpp"
#include "../engine/audio/sound.hpp"
#include "GameScripts.hpp"
#include "Enemies.hpp"
#include "ContentManager.hpp"
#include "Species.hpp"
#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace Overhaul
{
namespace Enemies
{
namespace
{
const char* const attribute = "content_enemy";
const char* const appliedAttribute = "content_enemy_applied";
constexpr int resendInterval = 2 * TICKS_PER_SECOND;
// monsterSpecialState of a resting ghoul, which otherwise never uses it.
constexpr int restingState = 7;
// Waking by nearness, in world units (16 to a tile), checked every listenInterval ticks.
constexpr int listenInterval = TICKS_PER_SECOND / 5;
constexpr real_t walkingRange = 40.0;
constexpr real_t sneakingRange = 20.0;
constexpr int walkingChance = 8;       // percent per check
constexpr int sneakingDarkChance = 1;
constexpr int sneakingLitChance = 4;
constexpr int litThreshold = 100;

const EnemyDefinition* graveVariant(const std::string& special)
{
	for ( const auto& enemy : package().enemies )
	{
		if ( enemy.grave && enemy.base == "ghoul" && enemy.special == special ) { return &enemy; }
	}
	return nullptr;
}
const EnemyDefinition* previewed = nullptr;
std::unordered_map<uint32_t, int> variants; // by entity UID, to the number in package().enemies
std::unordered_map<uint32_t, int> looks;    // by entity UID, to the number in its variant's looks
uint64_t floorSeen = 0;

// UIDs are only meaningful on the floor they were given out on.
void checkFloor()
{
	// The seed tells a new game's floor from the last game's.
	const uint64_t now = (static_cast<uint64_t>(mapseed) << 32) | (currentlevel * 2 + (secretlevel ? 1 : 0) + 1);
	if ( now != floorSeen )
	{
		variants.clear();
		looks.clear();
		floorSeen = now;
	}
}

int numberOf(const std::string& id)
{
	const auto& enemies = package().enemies;
	for ( size_t i = 0; i < enemies.size(); ++i )
	{
		if ( enemies[i].id == id ) { return static_cast<int>(i); }
	}
	return -1;
}

int itemNumber(const std::string& name)
{
	for ( int i = 0; i < NUMITEMS; ++i )
	{
		if ( name == itemNameStrings[i + 2] ) { return i; }
	}
	for ( const auto& item : package().items )
	{
		if ( item.second.id == name ) { return item.first; }
	}
	return -1;
}

Item** slotOf(Stat& stat, const std::string& slot)
{
	return slot == "weapon" ? &stat.weapon : slot == "offhand" ? &stat.shield
		: slot == "helmet" ? &stat.helmet : slot == "breastplate" ? &stat.breastplate
		: slot == "gloves" ? &stat.gloves : slot == "boots" ? &stat.shoes
		: slot == "cloak" ? &stat.cloak : slot == "ring" ? &stat.ring
		: slot == "amulet" ? &stat.amulet : &stat.mask;
}

Item* makeItem(const std::string& name, list_t* inventory)
{
	const int type = itemNumber(name);
	return type < 0 ? nullptr
		: newItem(static_cast<ItemType>(type), SERVICABLE, 0, 1, local_rng.rand(), false, inventory);
}

void apply(const EnemyDefinition& enemy, Entity& monster, Stat& stat)
{
	for ( const auto& entry : enemy.stats )
	{
		const std::string& key = entry.first;
		const int value = entry.second;
		if ( key == "hp" ) { stat.HP = stat.MAXHP = stat.OLDHP = std::max(1, value); }
		else if ( key == "mp" ) { stat.MP = stat.MAXMP = std::max(0, value); }
		else if ( key == "str" ) { stat.STR = value; }
		else if ( key == "dex" ) { stat.DEX = value; }
		else if ( key == "con" ) { stat.CON = value; }
		else if ( key == "int" ) { stat.INT = value; }
		else if ( key == "per" ) { stat.PER = value; }
		else if ( key == "chr" ) { stat.CHR = value; }
		else if ( key == "level" ) { stat.LVL = std::max(1, value); }
		else if ( key == "gold" ) { stat.GOLD = std::max(0, value); }
		else if ( key.compare(0, 6, "skill_") == 0 )
		{
			for ( size_t i = 0; i < sizeof(speciesSkillNames) / sizeof(speciesSkillNames[0]); ++i )
			{
				if ( key.substr(6) == speciesSkillNames[i] ) { stat.setProficiency(static_cast<int>(i), value); }
			}
		}
	}
	if ( !enemy.name.empty() )
	{
		strncpy(stat.name, enemy.name.c_str(), sizeof(stat.name) - 1);
		stat.name[sizeof(stat.name) - 1] = '\0';
	}
	for ( const auto& entry : enemy.equipment )
	{
		Item* const item = makeItem(entry.second, nullptr);
		if ( !item ) { continue; }
		Item** const slot = slotOf(stat, entry.first);
		if ( *slot )
		{
			if ( (*slot)->node ) { list_RemoveNode((*slot)->node); }
			else { free(*slot); }
		}
		*slot = item;
	}
	for ( const auto& item : enemy.inventory ) { makeItem(item, &stat.inventory); }
}

void widen(Entity& monster, const EnemyDefinition& enemy)
{
	if ( enemy.radius )
	{
		monster.sizex = std::max<int>(monster.sizex, enemy.radius);
		monster.sizey = std::max<int>(monster.sizey, enemy.radius);
	}
}

// What the stock troll's boss gets on top of a troll: see initTroll.
void crownThumpus(Entity& monster, Stat& stat)
{
	auto& rng = monster.entity_rng ? *monster.entity_rng : local_rng;
	stat.HP *= 2;
	stat.MAXHP *= 2;
	stat.OLDHP = stat.HP;
	stat.GOLD += 300;
	stat.LVL += 10;
	for ( int i = 0; i < 3; ++i )
	{
		Entity* const gnome = summonMonster(GNOME, monster.x, monster.y);
		if ( !gnome ) { continue; }
		gnome->parent = monster.getUID();
		if ( Stat* const follower = gnome->getStats() ) { follower->leader_uid = gnome->parent; }
		gnome->seedEntityRNG(rng.getU32());
		newItem(MASK_MOUTH_ROSE, static_cast<Status>(1 + rng.rand() % 4), -1 + rng.rand() % 3, 1, rng.rand(),
			false, &stat.inventory);
	}
}

// The look a monster's "body_look" attribute names, -1 for the variant's own models.
int lookOf(const EnemyDefinition& enemy, Stat& stat)
{
	const std::string name = stat.getAttribute("body_look");
	for ( size_t i = 0; i < enemy.looks.size(); ++i )
	{
		if ( enemy.looks[i].first == name ) { return static_cast<int>(i); }
	}
	return -1;
}

void send(uint32_t uid, int number)
{
	const auto found = looks.find(uid);
	const int look = found == looks.end() ? -1 : found->second;
	for ( int i = 1; i < MAXPLAYERS; ++i )
	{
		if ( client_disconnected[i] || players[i]->isLocalPlayer() ) { continue; }
		strcpy(reinterpret_cast<char*>(net_packet->data), "ENMY");
		SDLNet_Write32(uid, &net_packet->data[4]);
		SDLNet_Write16(static_cast<Uint16>(number), &net_packet->data[8]);
		net_packet->address = net_clients[i - 1];
		net_packet->data[10] = static_cast<Uint8>(look + 1);
		net_packet->len = 11;
		sendPacketSafe(net_sock, -1, net_packet, i - 1);
	}
}

// Every load, unlike apply: these live on the entity, which is new each floor.
void voice(Entity& monster, Stat& stat, const EnemyDefinition& enemy)
{
	if ( enemy.spotSounds )
	{
		monster.skill[11] = enemySoundBase + enemy.spotSound; // MONSTER_SPOTSND
		monster.skill[12] = enemy.spotSounds;                 // MONSTER_SPOTVAR
	}
	if ( enemy.idleSounds )
	{
		monster.skill[19] = enemySoundBase + enemy.idleSound; // MONSTER_IDLESND
		stat.monster_idlevar = enemy.idleSounds;
	}
}

// Players' summons and followers keep their species.
bool playersOwn(Entity& monster, const Stat& stat)
{
	const Entity* const leader = stat.leader_uid ? uidToEntity(stat.leader_uid) : nullptr;
	return (leader && leader->behavior == &actPlayer) || monster.monsterAllySummonRank
		|| monster.monsterAllyGetPlayerLeader();
}

// A naturally spawned monster of the right species, rolled against each variant in turn.
int roll(Entity& monster, const Stat& stat)
{
	if ( playersOwn(monster, stat) ) { return -1; }
	const std::string special = const_cast<Stat&>(stat).getAttribute("special_npc");
	const auto& enemies = package().enemies;
	for ( size_t i = 0; i < enemies.size(); ++i )
	{
		const EnemyDefinition& enemy = enemies[i];
		if ( !enemy.spawnPercent || !enemy.replaces.empty() || enemy.base != monstertypename[stat.type]
			|| enemy.special != special
			|| currentlevel < enemy.minFloor )
		{
			continue;
		}
		// A monster named in a map keeps its identity. Shopkeepers are always named, and slimes
		// carry their species name.
		if ( special.empty() && stat.name[0] && stat.type != SHOPKEEPER
			&& getMonsterLocalizedName(stat.type) != stat.name ) { continue; }
		if ( static_cast<int>(local_rng.rand() % 100) < enemy.spawnPercent ) { return static_cast<int>(i); }
	}
	return -1;
}
}

void assign(Stat& stat, const char* id)
{
	// Before the species starts, which picks the head by sex.
	for ( const auto& enemy : package().enemies )
	{
		if ( enemy.id == id && enemy.sex >= 0 ) { stat.sex = enemy.sex ? FEMALE : MALE; }
	}
	stat.setAttribute(attribute, id);
	stat.MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS] = 1;
}

void replace(Entity& monster, Stat& stat)
{
	if ( multiplayer == CLIENT || playersOwn(monster, stat) || !stat.getAttribute(attribute).empty() ) { return; }
	std::string special = stat.getAttribute("special_npc");
	// A monster named in a map keeps its identity.
	if ( special.empty() && stat.name[0] && getMonsterLocalizedName(stat.type) != stat.name ) { return; }
	// The troll's boss roll, made here because the troll never initializes once replaced.
	if ( special.empty() && stat.type == TROLL && !monster.flags[USERFLAG2]
		&& !stat.MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS] && !stat.leader_uid
		&& (local_rng.rand() % 50 == 0 || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) )
	{
		for ( const auto& enemy : package().enemies )
		{
			if ( enemy.replaces == "troll" && enemy.special == "thumpus" ) { special = enemy.special; }
		}
	}
	for ( const auto& enemy : package().enemies )
	{
		if ( enemy.replaces != monstertypename[stat.type] || enemy.special != special || currentlevel < enemy.minFloor
			|| static_cast<int>(local_rng.rand() % 100) >= enemy.spawnPercent )
		{
			continue;
		}
		for ( int type = 0; type < NUMMONSTERS; ++type )
		{
			if ( enemy.base != monstertypename[type] ) { continue; }
			// The numbers stay. What it may wear and wield is the new species'.
			Stat base(type + 1000);
			for ( int i = 0; i < 10 * ITEM_SLOT_NUMPROPERTIES; ++i ) { stat.EDITOR_ITEMS[i] = base.EDITOR_ITEMS[i]; }
			stat.type = static_cast<Monster>(type);
			stat.setAttribute("spawn_no_sleep", "1");
			stat.setEffectActive(EFF_ASLEEP, 0);
			stat.EFFECTS_TIMERS[EFF_ASLEEP] = 0;
			assign(stat, enemy.id.c_str()); // also keeps it from becoming a boss of the new species
			return;
		}
	}
}

void spawned(Entity& monster, Stat& stat)
{
	if ( multiplayer == CLIENT || package().enemies.empty() ) { return; }
	checkFloor();
	const std::string id = stat.getAttribute(attribute);
	const int number = id.empty() ? roll(monster, stat) : numberOf(id);
	if ( number < 0 ) { return; }
	const EnemyDefinition& enemy = package().enemies[number];
	if ( enemy.base != monstertypename[stat.type] ) { return; }
	if ( stat.getAttribute(appliedAttribute).empty() )
	{
		apply(enemy, monster, stat);
		if ( enemy.replaces == "troll" && enemy.special == "thumpus" ) { crownThumpus(monster, stat); }
		stat.setAttribute(attribute, enemy.id);
		stat.setAttribute(appliedAttribute, "1"); // followers arrive on a new floor already changed
	}
	widen(monster, enemy);
	voice(monster, stat, enemy);
	variants[monster.getUID()] = number;
	looks[monster.getUID()] = lookOf(enemy, stat); // a saved monster keeps its look
	printlog("[Content] enemy %s spawned as a %s (uid %u)", enemy.id.c_str(), enemy.base.c_str(), monster.getUID());
	if ( multiplayer == SERVER ) { send(monster.getUID(), number); }
}

void update()
{
	if ( multiplayer != SERVER || package().enemies.empty() || ticks % resendInterval ) { return; }
	checkFloor();
	for ( node_t* node = map.creatures ? map.creatures->first : nullptr; node; node = node->next )
	{
		Entity* entity = static_cast<Entity*>(node->element);
		if ( !entity || entity->behavior != &actMonster ) { continue; }
		const auto found = variants.find(entity->getUID());
		if ( found != variants.end() ) { send(found->first, found->second); }
		// A client that was still loading the floor learns who is asleep.
		if ( resting(*entity) ) { serverUpdateEntitySkill(entity, 33); }
	}
}

void dressed(Entity& monster, Stat& stat)
{
	const auto found = variants.find(monster.getUID());
	if ( multiplayer == CLIENT || found == variants.end() ) { return; }
	looks[monster.getUID()] = lookOf(package().enemies[found->second], stat);
	if ( multiplayer == SERVER ) { send(found->first, found->second); }
}

int look(uint32_t uid)
{
	checkFloor();
	const auto found = looks.find(uid);
	return found == looks.end() ? -1 : found->second;
}

void received(uint32_t uid, int number, int look)
{
	if ( number < 0 || number >= static_cast<int>(package().enemies.size()) ) { return; }
	checkFloor();
	variants[uid] = number;
	looks[uid] = look < static_cast<int>(package().enemies[number].looks.size()) ? look : -1;
	if ( Entity* monster = uidToEntity(uid) ) { widen(*monster, package().enemies[number]); }
}

const EnemyDefinition* of(const Stat& stat)
{
	if ( package().enemies.empty() ) { return nullptr; }
	const int number = numberOf(stat.getAttribute(attribute));
	// A polymorphed variant is another species for as long as it lasts.
	return number < 0 || package().enemies[number].base != monstertypename[stat.type]
		? nullptr : &package().enemies[number];
}

void dropLoot(const EnemyDefinition& enemy, Stat& stat)
{
	for ( const auto& drop : enemy.loot )
	{
		if ( static_cast<int>(local_rng.rand() % 1000) >= drop.permille ) { continue; }
		makeItem(drop.items[local_rng.rand() % drop.items.size()], &stat.inventory);
	}
}

namespace
{
const char* soundCue = nullptr; // what the sound about to play is for, when the caller says
}

SoundCue::SoundCue(const char* moment) : previous(soundCue) { soundCue = moment; }
SoundCue::~SoundCue() { soundCue = previous; }

int sound(uint32_t uid, int stock)
{
	int chosen = stock;
	if ( const EnemyDefinition* const enemy = package().enemies.empty() ? nullptr : of(uid) )
	{
		const auto found = enemy->replacedSounds.find(stock);
		if ( found != enemy->replacedSounds.end() ) { chosen = enemySoundBase + found->second; }
	}
	if ( multiplayer == CLIENT ) { return chosen; }
	Entity* const monster = uidToEntity(uid);
	return monster && monster->behavior == &actMonster
		? GameScripts::monsterSound(*monster, stock, chosen, soundCue) : chosen;
}

bool hasGraveVariant(const char* special)
{
	return graveVariant(special) != nullptr;
}

uint32_t buryResting(Entity& grave, bool enslaved)
{
	const char* const special = enslaved ? "enslaved ghoul" : "";
	const EnemyDefinition* const enemy = graveVariant(special);
	if ( multiplayer == CLIENT || !enemy ) { return 0; }
	// The gravestone still blocks its own spot.
	const bool passable = grave.flags[PASSABLE];
	grave.flags[PASSABLE] = true;
	Entity* const monster = summonMonsterNoSmoke(GHOUL, grave.x, grave.y, false);
	grave.flags[PASSABLE] = passable;
	Stat* const stat = monster ? monster->getStats() : nullptr;
	if ( !stat ) { return 0; }
	auto& rng = grave.entity_rng ? *grave.entity_rng : local_rng;
	monster->seedEntityRNG(rng.getU32());
	monster->z = -0.25; // already out of the ground
	monster->yaw = grave.yaw;
	if ( enslaved )
	{
		strcpy(stat->name, "enslaved ghoul");
		stat->setAttribute("special_npc", special);
	}
	assign(*stat, enemy->id.c_str());
	monster->monsterSpecialState = restingState;
	serverUpdateEntitySkill(monster, 33);
	return monster->getUID();
}

bool resting(const Entity& monster)
{
	return monster.behavior == &actMonster && monster.monsterSpecialState == restingState
		&& of(monster.getUID());
}

void wake(Entity& monster, Entity* by)
{
	if ( multiplayer == CLIENT || !resting(monster) ) { return; }
	monster.monsterSpecialState = 0;
	serverUpdateEntitySkill(&monster, 33);
	{
		const SoundCue cue("wake");
		playSoundEntity(&monster, 29, 128);
	}
	// A moment to react. Set last: a stunned monster will not take a target.
	const auto stun = [&monster]() { monster.setEffect(EFF_STUNNED, true, TICKS_PER_SECOND / 2, false); };
	if ( !by ) { stun(); return; }
	monster.lookAtEntity(*by);
	if ( monster.checkEnemy(by) )
	{
		monster.monsterAcquireAttackTarget(*by, MONSTER_STATE_PATH, true);
	}
	stun();
	if ( by->behavior == &actPlayer )
	{
		const EnemyDefinition* const enemy = of(monster.getUID());
		messagePlayerColor(by->skill[2], MESSAGE_INTERACTION, makeColorRGB(255, 128, 0),
			"The %s wakes!", enemy->name.c_str());
	}
}

void listen(Entity& monster)
{
	if ( multiplayer == CLIENT || (ticks + monster.getUID()) % listenInterval ) { return; }
	for ( int i = 0; i < MAXPLAYERS; ++i )
	{
		Entity* const player = players[i] ? players[i]->entity : nullptr;
		Stat* const stat = player ? player->getStats() : nullptr;
		if ( !stat || stat->HP <= 0 || !monster.checkEnemy(player) ) { continue; }
		const real_t distance = sqrt(pow(monster.x - player->x, 2) + pow(monster.y - player->y, 2));
		const bool sneaking = stat->sneaking;
		if ( distance > (sneaking ? sneakingRange : walkingRange) ) { continue; }
		// Walls stop the noise.
		const real_t angle = atan2(player->y - monster.y, player->x - monster.x);
		lineTraceTarget(&monster, monster.x, monster.y, angle, walkingRange, 0, false, player);
		if ( hit.entity != player ) { continue; }
		int chance = walkingChance;
		if ( sneaking )
		{
			chance = player->entityLightAfterReductions(*stat, &monster) > litThreshold
				? sneakingLitChance : sneakingDarkChance;
			// The Stealth skill takes off up to two thirds.
			const int skill = std::min(100, std::max(0, stat->getModifiedProficiency(PRO_STEALTH)));
			chance = local_rng.rand() % 150 < skill ? 0 : chance;
		}
		else if ( entityInsideEntity(&monster, player) )
		{
			chance = 100;
		}
		if ( static_cast<int>(local_rng.rand() % 100) < chance )
		{
			wake(monster, player);
			return;
		}
	}
}
void preview(const char* special)
{
	previewed = nullptr;
	if ( !special || firstModel() < 0 ) { return; }
	for ( const EnemyDefinition& enemy : package().enemies )
	{
		if ( enemy.special == special && enemy.spawnPercent >= 100 ) { previewed = &enemy; return; }
	}
}

const EnemyDefinition* of(uint32_t uid)
{
	if ( uid == previewUid ) { return previewed; }
	checkFloor();
	const auto found = variants.find(uid);
	if ( found == variants.end() ) { return nullptr; }
	const EnemyDefinition& enemy = package().enemies[found->second];
	// Records outlive their monsters, for death sounds and gibs. Should another monster
	// turn up under the same UID, it must not look or sound like the dead one.
	Entity* const monster = uidToEntity(uid);
	if ( !monster || monster->behavior != &actMonster ) { return &enemy; }
	if ( multiplayer == CLIENT )
	{
		const Monster species = monster->getMonsterTypeFromSprite();
		return species != NOTHING && enemy.base != monstertypename[species] ? nullptr : &enemy;
	}
	Stat* const stat = monster->getStats();
	if ( !stat ) { return &enemy; }
	if ( stat->getAttribute(attribute) != enemy.id )
	{
		printlog("[Content] uid %u was a %s and is now another %s; forgetting the variant",
			uid, enemy.id.c_str(), monstertypename[stat->type]);
		variants.erase(found);
		return nullptr;
	}
	return of(*stat);
}
}
}
