#include "../main.hpp"
#include "../game.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../prng.hpp"
#include "Species.hpp"
#ifndef EDITOR
#include "../engine/audio/sound.hpp"
#include "../net.hpp"
#include "../mod_tools.hpp"
#include "../magic/magic.hpp"
#endif
#include "ContentManager.hpp"
#ifndef EDITOR
#include "Enemies.hpp"
#endif
#include "BuiltinSpecies.inc"
#include <bitset>
#include <rapidjson/document.h>
#include <algorithm>
#include <set>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

char gibtype[NUMMONSTERS];
std::vector<Sint32> monsterSprites[NUMMONSTERS];
unsigned monsterSpritesGeneration = 0;
bool swornenemies[NUMMONSTERS][NUMMONSTERS]; // which monsters fight which
bool monsterally[NUMMONSTERS][NUMMONSTERS];  // which come to the aid of which
double damagetables[NUMMONSTERS][7];
double sightranges[NUMMONSTERS];

namespace Overhaul
{
namespace
{
using Record = std::unique_ptr<rapidjson::Document>;

struct Builtins
{
	std::map<std::string, Record> records;
	std::map<int, std::string> sprites;
};

Record parse(const std::string& text)
{
	Record doc(new rapidjson::Document);
	doc->Parse(text.c_str());
	return doc;
}

const Builtins& builtins()
{
	static const Builtins loaded = []
	{
		Builtins result;
		for ( const auto& file : builtinSpecies )
		{
			Record doc = parse(file.second);
			if ( doc->HasParseError() || !doc->IsObject() )
			{
				printlog("[Content] built-in species %s is not valid JSON", file.first);
				continue;
			}
			for ( const auto& sprite : (*doc)["sprites"].GetArray() )
			{
				result.sprites[sprite.GetInt()] = file.first;
			}
			result.records[file.first] = std::move(doc);
		}
		return result;
	}();
	return loaded;
}

Sint32* field(Stat& stats, const char* name)
{
	Sint32* const fields[] = { &stats.HP, &stats.MAXHP, &stats.OLDHP, &stats.MP, &stats.MAXMP,
		&stats.STR, &stats.DEX, &stats.CON, &stats.INT, &stats.PER, &stats.CHR, &stats.EXP, &stats.LVL,
		&stats.GOLD, &stats.HUNGER, &stats.RANDOM_STR, &stats.RANDOM_DEX, &stats.RANDOM_CON,
		&stats.RANDOM_INT, &stats.RANDOM_PER, &stats.RANDOM_CHR, &stats.RANDOM_LVL, &stats.RANDOM_GOLD,
		&stats.RANDOM_HP, &stats.RANDOM_MAXHP, &stats.RANDOM_MP, &stats.RANDOM_MAXMP };
	static_assert(sizeof(fields) / sizeof(fields[0])
		== sizeof(speciesStatNames) / sizeof(speciesStatNames[0]), "one field per stat name");
	for ( size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i )
	{
		if ( !strcmp(name, speciesStatNames[i]) ) { return fields[i]; }
	}
	return nullptr;
}

template<size_t N>
int indexOf(const char* const (&names)[N], const std::string& name)
{
	for ( size_t i = 0; i < N; ++i )
	{
		if ( name == names[i] ) { return static_cast<int>(i); }
	}
	return -1;
}

void applyRelations(bool (&table)[NUMMONSTERS], const rapidjson::Value& record, const char* key)
{
	if ( !record.HasMember(key) ) { return; }
	std::fill(std::begin(table), std::end(table), false);
	const rapidjson::Value& others = record[key];
	for ( rapidjson::SizeType i = 0; i < others.Size(); ++i )
	{
		for ( int other = 0; other < NUMMONSTERS; ++other )
		{
			if ( !strcmp(monstertypename[other], others[i].GetString()) ) { table[other] = true; }
		}
	}
}

struct Word
{
	int line = -1;
	std::string text;
};
Word words[NUMMONSTERS][2][4]; // [arachnophobia][name, plural, injury, obituary]

void applyNames(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("names") ) { return; }
	const char* const keys[] = { "name", "plural", "injury", "obituary" };
	const auto apply = [&](const rapidjson::Value& names, int set)
	{
		for ( int which = 0; which < 4; ++which )
		{
			if ( !names.HasMember(keys[which]) ) { continue; }
			const rapidjson::Value& value = names[keys[which]];
			words[type][set][which].line = value.IsInt() ? value.GetInt() : -1;
			words[type][set][which].text = value.IsString() ? value.GetString() : "";
		}
	};
	const rapidjson::Value& names = record["names"];
	apply(names, 0);
	apply(names, 1);
	if ( names.HasMember("arachnophobia") ) { apply(names["arachnophobia"], 1); }
}

struct Sleep
{
	int oneIn = 0, turns = 0, extra = 1;
};
Sleep sleeps[NUMMONSTERS];

XpRules experience[NUMMONSTERS];

RankStats ranks[NUMMONSTERS][4];

constexpr int numEffectNames = static_cast<int>(sizeof(speciesEffectNames) / sizeof(speciesEffectNames[0]));
std::bitset<numEffectNames> immunities[NUMMONSTERS];
bool weakToSmite[NUMMONSTERS], bosses[NUMMONSTERS];
unsigned collisions[NUMMONSTERS]; // a bit for each of speciesCollisionNames
std::vector<std::string> passable[2][NUMMONSTERS]; // walks_through, walks_through_unallied
unsigned traits[NUMMONSTERS]; // a bit for each of speciesTraitNames
AllyGear allyGears[NUMMONSTERS];

int femaleModels[NUMMONSTERS];
PlayerHead playerHeads[NUMMONSTERS];
std::set<int> playerHeadSprites;

void applyPlayerHead(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("player_head") ) { return; }
	const rapidjson::Value& head = record["player_head"];
	PlayerHead& out = playerHeads[type];
	out = PlayerHead();
	auto numbers = [](const rapidjson::Value& value, std::vector<int>& list)
	{
		if ( value.IsInt() ) { list.push_back(value.GetInt()); return; }
		for ( const auto& number : value.GetArray() ) { list.push_back(number.GetInt()); }
	};
	numbers(head["male"], out.male);
	numbers(head.HasMember("female") ? head["female"] : head["male"], out.female);
	if ( head.HasMember("filtered") ) { out.filtered = head["filtered"].GetInt(); }
	if ( head.HasMember("also") ) { numbers(head["also"], out.also); }
	if ( head.HasMember("frames") )
	{
		for ( const auto& frame : head["frames"].GetArray() ) { out.frames.push_back({ frame["below"].GetInt(), frame["model"].GetInt() }); }
	}
	if ( head.HasMember("while") )
	{
		for ( const auto& entry : head["while"].GetArray() )
		{
			PlayerHead::While state;
			state.effect = indexOf(speciesEffectNames, entry["effect"].GetString());
			numbers(entry["strength"], state.strengths);
			state.male = entry["male"].GetInt();
			state.female = entry.HasMember("female") ? entry["female"].GetInt() : state.male;
			out.during.push_back(state);
		}
	}
	for ( const std::vector<int>* list : { &out.male, &out.female, &out.also } ) { playerHeadSprites.insert(list->begin(), list->end()); }
	if ( out.filtered ) { playerHeadSprites.insert(out.filtered); }
	for ( const auto& frame : out.frames ) { playerHeadSprites.insert(frame.model); }
	for ( const auto& state : out.during ) { playerHeadSprites.insert(state.male); playerHeadSprites.insert(state.female); }
}

struct Walking
{
	bool always = false;
	std::vector<std::string> skins;
};
Walking walking[2][NUMMONSTERS]; // water, lava
int inventoryDrops[NUMMONSTERS];

struct Spells
{
	unsigned immune = 0; // bits in the order of speciesSpellNames
	int charm = 0;
	bool into = true, equips = true;
};
Spells spells[NUMMONSTERS];

struct Wielding
{
	bool anyClass = false, classItems = false, wieldedItems = false;
	std::vector<std::string> takes, wearsNo;
};
Wielding wielding[NUMMONSTERS];

void applyWielding(int type, const rapidjson::Value& record)
{
	Wielding& hands = wielding[type];
	const std::pair<const char*, std::vector<std::string>*> lists[] = { { "wields", &hands.takes }, { "wears_no", &hands.wearsNo } };
	for ( const auto& list : lists )
	{
		if ( !record.HasMember(list.first) ) { continue; }
		list.second->clear();
		for ( const auto& name : record[list.first].GetArray() ) { list.second->push_back(name.GetString()); }
	}
	if ( record.HasMember("wields_any_class") ) { hands.anyClass = record["wields_any_class"].GetBool(); }
	if ( record.HasMember("wants_wielded_items") ) { hands.wieldedItems = record["wants_wielded_items"].GetBool(); }
	if ( record.HasMember("wants_class_items") ) { hands.classItems = record["wants_class_items"].GetBool(); }
}

struct Allegiance
{
	bool neverHostile = false, hostileToPlayers = false, humansHostile = true;
	std::vector<std::string> masks;
	std::bitset<NUMMONSTERS> spares, attacks, friends, notFriends, friendsIfAllied;
};
Allegiance allegiances[NUMMONSTERS];

void applyAllegiance(int type, const rapidjson::Value& record)
{
	Allegiance& side = allegiances[type];
	if ( record.HasMember("never_hostile") ) { side.neverHostile = record["never_hostile"].GetBool(); }
	if ( record.HasMember("hostile_to_players") ) { side.hostileToPlayers = record["hostile_to_players"].GetBool(); }
	if ( record.HasMember("calmed_by_masks") )
	{
		side.masks.clear();
		for ( const auto& mask : record["calmed_by_masks"].GetArray() ) { side.masks.push_back(mask.GetString()); }
	}
	if ( !record.HasMember("player_race") ) { return; }
	const rapidjson::Value& race = record["player_race"];
	side.humansHostile = !race.HasMember("humans_hostile") || race["humans_hostile"].GetBool();
	const std::pair<const char*, std::bitset<NUMMONSTERS>*> lists[] = { { "spares", &side.spares },
		{ "attacks", &side.attacks }, { "friends", &side.friends },
		{ "not_friends", &side.notFriends }, { "friends_if_allied", &side.friendsIfAllied } };
	for ( const auto& list : lists )
	{
		list.second->reset();
		if ( !race.HasMember(list.first) ) { continue; }
		for ( const auto& name : race[list.first].GetArray() )
		{
			for ( int other = 0; other < NUMMONSTERS; ++other )
			{
				if ( !strcmp(monstertypename[other], name.GetString()) ) { list.second->set(other); }
			}
		}
	}
}

void applySpells(int type, const rapidjson::Value& record)
{
	Spells& spell = spells[type];
	if ( record.HasMember("charm_difficulty") ) { spell.charm = record["charm_difficulty"].GetInt(); }
	if ( record.HasMember("polymorph_into") ) { spell.into = record["polymorph_into"].GetBool(); }
	if ( record.HasMember("equips_items") ) { spell.equips = record["equips_items"].GetBool(); }
	if ( record.HasMember("spell_immune") )
	{
		spell.immune = 0;
		for ( const auto& name : record["spell_immune"].GetArray() )
		{
			int bit = 0;
			for ( const char* known : speciesSpellNames )
			{
				if ( !strcmp(name.GetString(), known) ) { spell.immune |= 1u << bit; }
				++bit;
			}
		}
	}
}

WeaponSwitching switching[NUMMONSTERS];

void applyWeaponSwitching(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("weapon_switching") ) { return; }
	const rapidjson::Value& value = record["weapon_switching"];
	WeaponSwitching& hands = switching[type];
	hands = WeaponSwitching();
	hands.switches = true;
	if ( value.HasMember("ranged") ) { hands.ranged = value["ranged"].GetBool(); }
	if ( value.HasMember("keeps_spellbook") ) { hands.keepsSpellbook = value["keeps_spellbook"].GetBool(); }
	if ( value.HasMember("stows") ) { hands.stows = value["stows"].GetString(); }
	if ( value.HasMember("unless_named") ) { hands.unlessNamed = value["unless_named"].GetString(); }
}

std::vector<Attacks::Rule> attackRules[NUMMONSTERS];

Shooting shootingBy[NUMMONSTERS];
int windupDexBy[NUMMONSTERS][3];

Tactics tacticsBy[NUMMONSTERS];

void applyTactics(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("tactics") ) { return; }
	const rapidjson::Value& value = record["tactics"];
	Tactics& found = tacticsBy[type];
	found = Tactics();
	auto text = [&value](const char* key) { return value.HasMember(key) ? std::string(value[key].GetString()) : std::string(); };
	auto list = [&value](const char* key, std::vector<std::string>& out)
	{
		if ( !value.HasMember(key) ) { return; }
		for ( const auto& name : value[key].GetArray() ) { out.push_back(name.GetString()); }
	};
	found.retreat = text("retreat") == "always" ? Tactics::AlwaysRetreat
		: text("retreat") == "never" ? Tactics::NeverRetreat : Tactics::RetreatWhenHurt;
	found.backAway = text("backs_away") == "never" ? Tactics::NeverBacksAway
		: text("backs_away") == "not_during_special" ? Tactics::StandsDuringSpecial : Tactics::BacksAway;
	found.pressesWebbed = value.HasMember("presses_webbed") && value["presses_webbed"].GetBool();
	found.circles = value.HasMember("circles") && value["circles"].GetBool();
	found.smashes = value.HasMember("smashes") && value["smashes"].GetBool();
	found.sparesObstacles = value.HasMember("spares_obstacles") && value["spares_obstacles"].GetBool();
	found.ignoresFurniture = value.HasMember("ignores_furniture") && value["ignores_furniture"].GetBool();
	found.quiet = value.HasMember("quiet") && value["quiet"].GetBool();
	found.fliesAfterLeader = value.HasMember("flies_after_leader") && value["flies_after_leader"].GetBool();
	found.followsClosely = value.HasMember("follows_closely") && value["follows_closely"].GetBool();
	found.braveWhenLed = text("brave_when_led");
	found.huntsPlayers = text("hunts_players") == "always" ? Tactics::AlwaysHunts
		: text("hunts_players") == "between_specials" ? Tactics::HuntsBetweenSpecials : Tactics::DoesNotHunt;
	if ( value.HasMember("chase_distance") ) { found.chaseDistance = value["chase_distance"].GetInt(); }
	list("any_range_stances", found.anyRangeStances);
	list("no_melee_stances", found.noMeleeStances);
}

Senses sensesBy[NUMMONSTERS];

void applySenses(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("senses") ) { return; }
	const rapidjson::Value& value = record["senses"];
	Senses& found = sensesBy[type];
	found = Senses();
	auto flag = [&value](const char* key) { return value.HasMember(key) && value[key].GetBool(); };
	found.seesInDark = flag("sees_in_dark");
	found.wideView = flag("wide_view");
	found.bodiesBlockSight = flag("bodies_block_sight");
	found.conspicuous = flag("conspicuous");
	found.quarterTurns = flag("quarter_turns");
	found.shortRests = flag("short_rests");
	if ( value.HasMember("light_bonus") ) { found.lightBonus = value["light_bonus"].GetInt(); }
	if ( value.HasMember("wander_radius") ) { found.wanderRadius = value["wander_radius"].GetInt(); }
	if ( value.HasMember("looks") )
	{
		found.looks = !strcmp(value["looks"].GetString(), "never") ? Senses::NeverLooks : Senses::LooksWhenLed;
	}
}

Looting lootingBy[NUMMONSTERS];

void applyLooting(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("looting") ) { return; }
	const rapidjson::Value& value = record["looting"];
	Looting& found = lootingBy[type];
	found = Looting();
	auto flag = [&value](const char* key) { return value.HasMember(key) && value[key].GetBool(); };
	found.recycles = flag("recycles");
	found.devours = flag("devours");
	found.hoards = flag("hoards");
	found.replacesCursed = flag("replaces_cursed");
	found.wantsJewelsUnled = flag("wants_jewels_unled");
	found.takesOffered = flag("takes_offered");
	found.carriesOne = flag("carries_one");
	found.keepsHats = flag("keeps_hats");
}

Follower followerBy[NUMMONSTERS];

void applyFollower(int type, const rapidjson::Value& record)
{
	if ( !record.HasMember("follower") ) { return; }
	const rapidjson::Value& value = record["follower"];
	Follower& found = followerBy[type];
	found = Follower();
	auto flag = [&value](const char* key) { return value.HasMember(key) && value[key].GetBool(); };
	found.takesFood = flag("takes_food");
	found.usesWorld = flag("uses_world");
	found.takesItems = flag("takes_items");
	if ( value.HasMember("tier") ) { found.tier = value["tier"].GetInt(); }
	found.joinsLegends = flag("joins_legends");
	found.joinsFriends = flag("joins_friends");
	found.charmedByRose = flag("charmed_by_rose");
	found.uncounted = flag("uncounted");
	found.leadsAnyFriend = flag("leads_any_friend");
	auto list = [&value](const char* key, std::vector<std::string>& out)
	{
		if ( !value.HasMember(key) ) { return; }
		for ( const auto& name : value[key].GetArray() ) { out.push_back(name.GetString()); }
	};
	list("not_by", found.notBy);
	list("leads", found.leads);
}

void applyMovement(int type, const rapidjson::Value& record)
{
	applyFollower(type, record);
	applyLooting(type, record);
	applySenses(type, record);
	applyTactics(type, record);
	if ( record.HasMember("windup_dex") )
	{
		for ( int i = 0; i < 3; ++i )
		{
			const char* const names[] = { "melee1", "melee2", "melee3" };
			const rapidjson::Value& value = record["windup_dex"];
			windupDexBy[type][i] = value.HasMember(names[i]) ? value[names[i]].GetInt() : 0;
		}
	}
	if ( !record.HasMember("shooting") ) { return; }
	const rapidjson::Value& value = record["shooting"];
	Shooting& found = shootingBy[type];
	found = Shooting();
	if ( value.HasMember("distance") )
	{
		found.distance = value["distance"].IsString() ? -1 : value["distance"].GetInt();
	}
	if ( !value.HasMember("variants") ) { return; }
	for ( auto it = value["variants"].MemberBegin(); it != value["variants"].MemberEnd(); ++it )
	{
		Shooting::Variant variant;
		variant.name = it->name.GetString();
		variant.distance = it->value["distance"].GetInt();
		variant.strafing = it->value.HasMember("strafing_distance") ? it->value["strafing_distance"].GetInt() : variant.distance;
		found.variants.push_back(variant);
	}
}

void applyTables(int type, const rapidjson::Value& record)
{
	applyMovement(type, record);
	if ( record.HasMember("attack_poses") ) { Attacks::parse(record["attack_poses"], &attackRules[type]); }
	applyWeaponSwitching(type, record);
	applySpells(type, record);
	applyWielding(type, record);
	applyAllegiance(type, record);
	if ( record.HasMember("inventory_drop_one_in") )
	{
		inventoryDrops[type] = record["inventory_drop_one_in"].GetInt();
	}
	for ( int ground = 0; ground < 2; ++ground )
	{
		const char* const key = ground ? "lava_walking" : "water_walking";
		if ( !record.HasMember(key) ) { continue; }
		const rapidjson::Value& value = record[key];
		Walking& walks = walking[ground][type];
		walks = Walking();
		walks.always = value.IsBool() && value.GetBool();
		if ( value.IsArray() )
		{
			for ( const auto& skin : value.GetArray() ) { walks.skins.push_back(skin.GetString()); }
		}
	}
	if ( record.HasMember("female_model") ) { femaleModels[type] = record["female_model"].GetInt(); }
	applyPlayerHead(type, record);
	if ( record.HasMember("immune") )
	{
		immunities[type].reset();
		for ( const auto& name : record["immune"].GetArray() )
		{
			const int effect = indexOf(speciesEffectNames, name.GetString());
			if ( effect >= 0 ) { immunities[type].set(effect); }
		}
	}
	if ( record.HasMember("smite_weak") ) { weakToSmite[type] = record["smite_weak"].GetBool(); }
	if ( record.HasMember("boss") ) { bosses[type] = record["boss"].GetBool(); }
	for ( int unallied = 0; unallied < 2; ++unallied )
	{
		const char* const key = unallied ? "walks_through_unallied" : "walks_through";
		if ( !record.HasMember(key) ) { continue; }
		passable[unallied][type].clear();
		for ( const auto& name : record[key].GetArray() ) { passable[unallied][type].push_back(name.GetString()); }
	}
	if ( record.HasMember("traits") )
	{
		traits[type] = 0;
		for ( const auto& name : record["traits"].GetArray() )
		{
			const int trait = indexOf(speciesTraitNames, name.GetString());
			if ( trait >= 0 ) { traits[type] |= 1u << trait; }
		}
	}
	if ( record.HasMember("ally_gear") )
	{
		const rapidjson::Value& value = record["ally_gear"];
		AllyGear& gear = allyGears[type] = AllyGear();
		const std::pair<const char*, bool*> flags[] = { { "hats", &gear.hats }, { "helms", &gear.helms },
			{ "gloves", &gear.gloves }, { "breastplates", &gear.breastplates }, { "hoods", &gear.hoods },
			{ "ranged_throws", &gear.rangedThrows } };
		for ( const auto& flag : flags )
		{
			if ( value.HasMember(flag.first) ) { *flag.second = value[flag.first].GetBool(); }
		}
		if ( value.HasMember("ranged_drinks") )
		{
			for ( const auto& name : value["ranged_drinks"].GetArray() ) { gear.rangedPotions.push_back(name.GetString()); }
		}
	}
	if ( record.HasMember("collision") )
	{
		collisions[type] = 0;
		for ( const auto& name : record["collision"].GetArray() )
		{
			const int what = indexOf(speciesCollisionNames, name.GetString());
			if ( what >= 0 ) { collisions[type] |= 1u << what; }
		}
	}
	if ( record.HasMember("ranks") )
	{
		for ( int rank = 0; rank < 4; ++rank )
		{
			const rapidjson::Value& entry = record["ranks"][rank];
			RankStats& stats = ranks[type][rank];
			stats = RankStats();
			if ( entry.HasMember("level") ) { stats.level = entry["level"].GetInt(); }
			if ( entry.HasMember("hp") ) { stats.hp = entry["hp"].GetInt(); }
			if ( entry.HasMember("con") ) { stats.con = entry["con"].GetInt(); }
			if ( entry.HasMember("per") ) { stats.per = entry["per"].GetInt(); }
		}
	}
	if ( record.HasMember("xp") )
	{
		const rapidjson::Value& xp = record["xp"];
		XpRules& rules = experience[type];
		rules = XpRules();
		if ( xp.HasMember("kill") ) { rules.kill = xp["kill"].GetInt(); }
		if ( xp.HasMember("extra") ) { rules.extra = xp["extra"].GetInt(); }
		if ( xp.HasMember("no_kill_xp") ) { rules.noKillXp = xp["no_kill_xp"].GetBool(); }
		if ( xp.HasMember("no_follower_xp") ) { rules.noFollowerXp = xp["no_follower_xp"].GetBool(); }
		if ( xp.HasMember("no_victor_xp") ) { rules.noVictorXp = xp["no_victor_xp"].GetBool(); }
	}
	if ( record.HasMember("sleep") )
	{
		const rapidjson::Value& sleep = record["sleep"];
		sleeps[type] = { sleep["one_in"].GetInt(), sleep["turns"].GetInt(), sleep["extra"].GetInt() };
	}
	applyNames(type, record);
	if ( record.HasMember("models") )
	{
		monsterSprites[type].clear();
		for ( const auto& model : record["models"].GetArray() ) { monsterSprites[type].push_back(model.GetInt()); }
	}
	applyRelations(swornenemies[type], record, "enemies");
	applyRelations(monsterally[type], record, "allies");
	if ( record.HasMember("sight") ) { sightranges[type] = record["sight"].GetDouble(); }
	if ( record.HasMember("blood") )
	{
		const int kind = indexOf(speciesBloodNames, record["blood"].GetString());
		if ( kind >= 0 ) { gibtype[type] = static_cast<char>(kind); }
	}
	if ( record.HasMember("damage_taken") )
	{
		const rapidjson::Value& taken = record["damage_taken"];
		for ( auto member = taken.MemberBegin(); member != taken.MemberEnd(); ++member )
		{
			const int weapon = indexOf(speciesDamageNames, member->name.GetString());
			if ( weapon >= 0 ) { damagetables[type][weapon] = member->value.GetDouble(); }
		}
	}
}

// Members apply in file order, so random rolls happen in the order they are written.
void applyMembers(Stat& stats, const rapidjson::Value& record)
{
	// MemberBegin, because Windows headers rename GetObject in the editor build.
	for ( auto member = record.MemberBegin(); member != record.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& value = member->value;
		if ( Sint32* const target = field(stats, key.c_str()) )
		{
			// A name instead of a number copies that stat.
			*target = value.IsString() ? *field(stats, value.GetString()) : value.GetInt();
			// hp and mp fill their companions unless the record says otherwise.
			if ( key == "hp" )
			{
				if ( !record.HasMember("oldhp") ) { stats.OLDHP = stats.HP; }
				if ( value.IsInt() && !record.HasMember("maxhp") ) { stats.MAXHP = stats.HP; }
			}
			else if ( key == "mp" && value.IsInt() && !record.HasMember("maxmp") )
			{
				stats.MAXMP = stats.MP;
			}
		}
		else if ( key == "sex" )
		{
			stats.sex = !strcmp(value.GetString(), "male") ? MALE
				: !strcmp(value.GetString(), "female") ? FEMALE
				: static_cast<sex_t>(local_rng.rand() % 2);
		}
		else if ( key == "appearance" )
		{
			stats.stat_appearance = value.IsInt() ? value.GetInt()
				: value.IsString() ? local_rng.rand() : local_rng.rand() % value["below"].GetInt();
		}
		else if ( key == "name" )
		{
			snprintf(stats.name, sizeof(stats.name), "%s", value.GetString());
		}
		else if ( key == "clear_inventory" ) { stats.inventory.first = stats.inventory.last = nullptr; }
		else if ( key == "clear_followers" ) { stats.FOLLOWERS.first = stats.FOLLOWERS.last = nullptr; }
		else if ( key == "levitating" )
		{
			stats.setEffectActive(EFF_LEVITATING, 1);
			stats.EFFECTS_TIMERS[EFF_LEVITATING] = 0;
		}
		else if ( key == "tinkering_status" ) { stats.monsterTinkeringStatus = DECREPIT; }
		else if ( key == "roll" )
		{
			const bool under = static_cast<int>(local_rng.rand() % value["sides"].GetInt()) < value["under"].GetInt();
			applyMembers(stats, value[under ? "then" : "else"]);
		}
		else if ( key.compare(0, 6, "skill_") == 0 )
		{
			const int skill = indexOf(speciesSkillNames, key.substr(6));
			if ( skill >= 0 ) { stats.setProficiency(skill, value.GetInt()); }
		}
		else if ( key.compare(0, 5, "slot_") == 0 )
		{
			std::string slot = key.substr(5);
			int offset = 0;
			if ( slot.size() > 7 && slot.compare(slot.size() - 7, 7, "_chance") == 0 )
			{
				slot.resize(slot.size() - 7);
				offset = ITEM_CHANCE;
			}
			const int index = indexOf(speciesSlotNames, slot);
			if ( index >= 0 ) { stats.EDITOR_ITEMS[index * ITEM_SLOT_NUMPROPERTIES + offset] = value.GetInt(); }
		}
	}
}
}

void loadSpeciesTables()
{
	for ( int type = 0; type < NUMMONSTERS; ++type )
	{
		sightranges[type] = 256.0;
		gibtype[type] = 1;
		std::fill(std::begin(damagetables[type]), std::end(damagetables[type]), 1.0);
	}
	gibtype[NOTHING] = 0; // not a creature, so it has no record
	for ( auto& models : monsterSprites ) { models.clear(); }
	std::fill(std::begin(sleeps), std::end(sleeps), Sleep());
	std::fill(&walking[0][0], &walking[0][0] + 2 * NUMMONSTERS, Walking());
	std::fill(std::begin(inventoryDrops), std::end(inventoryDrops), 0);
	std::fill(std::begin(spells), std::end(spells), Spells());
	std::fill(std::begin(wielding), std::end(wielding), Wielding());
	std::fill(std::begin(switching), std::end(switching), WeaponSwitching());
	std::fill(std::begin(shootingBy), std::end(shootingBy), Shooting()); // (movement)
	std::fill(std::begin(tacticsBy), std::end(tacticsBy), Tactics()); // (movement)
	std::fill(std::begin(sensesBy), std::end(sensesBy), Senses()); // (movement)
	std::fill(std::begin(lootingBy), std::end(lootingBy), Looting()); // (movement)
	std::fill(std::begin(followerBy), std::end(followerBy), Follower()); // (movement)
	std::fill(&windupDexBy[0][0], &windupDexBy[0][0] + 3 * NUMMONSTERS, 0); // (movement)
	std::fill(std::begin(attackRules), std::end(attackRules), std::vector<Attacks::Rule>()); // (attackRules)
	std::fill(std::begin(allegiances), std::end(allegiances), Allegiance());
	std::fill(std::begin(femaleModels), std::end(femaleModels), 0);
	std::fill(std::begin(playerHeads), std::end(playerHeads), PlayerHead()); // (movement)
	playerHeadSprites.clear(); // (movement)
	for ( auto& immunity : immunities ) { immunity.reset(); }
	std::fill(std::begin(weakToSmite), std::end(weakToSmite), false);
	std::fill(std::begin(bosses), std::end(bosses), false);
	std::fill(std::begin(collisions), std::end(collisions), 0u);
	std::fill(std::begin(traits), std::end(traits), 0u);
	std::fill(std::begin(allyGears), std::end(allyGears), AllyGear());
	for ( auto& lists : passable ) { for ( auto& list : lists ) { list.clear(); } }
	std::fill(&ranks[0][0], &ranks[0][0] + NUMMONSTERS * 4, RankStats());
	std::fill(std::begin(experience), std::end(experience), XpRules());
	monsterSprites[NOTHING] = { 0 };
	++monsterSpritesGeneration;
	for ( auto& type : words )
	{
		for ( auto& set : type )
		{
			for ( Word& word : set ) { word = Word(); }
		}
	}
	memset(swornenemies, 0, sizeof(swornenemies));
	memset(monsterally, 0, sizeof(monsterally));

	for ( int type = 0; type < NUMMONSTERS; ++type )
	{
		const std::string id = monstertypename[type];
		const auto builtin = builtins().records.find(id);
		if ( builtin == builtins().records.end() ) { continue; }
		applyTables(type, *builtin->second);
		// A replacement need not repeat these.
		const auto content = package().definitions.find("species/" + id);
		if ( content != package().definitions.end() ) { applyTables(type, *parse(content->second)); }
	}
}

bool speciesWord(int type, int which, bool arachnophobia, const char*& text, int& line)
{
	if ( type < 0 || type >= NUMMONSTERS || which < 0 || which > 3 ) { return false; }
	const Word& word = words[type][arachnophobia ? 1 : 0][which];
	text = word.text.empty() ? nullptr : word.text.c_str();
	line = word.line;
	return text || line >= 0;
}

int inventoryDropOneIn(int type)
{
	return type >= 0 && type < NUMMONSTERS ? inventoryDrops[type] : 0;
}

bool spellImmune(int type, SpellImmunity spell)
{
	return type >= 0 && type < NUMMONSTERS && (spells[type].immune & (1u << static_cast<int>(spell)));
}

int charmDifficulty(int type) { return type >= 0 && type < NUMMONSTERS ? spells[type].charm : 0; }
bool polymorphsInto(int type) { return type >= 0 && type < NUMMONSTERS && spells[type].into; }
bool equipsItems(int type) { return type < 0 || type >= NUMMONSTERS || spells[type].equips; }

bool neverHostile(int type) { return type >= 0 && type < NUMMONSTERS && allegiances[type].neverHostile; }
bool hostileToPlayers(int type) { return type >= 0 && type < NUMMONSTERS && allegiances[type].hostileToPlayers; }

bool calmedByMask(int type, int mask)
{
	if ( type < 0 || type >= NUMMONSTERS ) { return false; }
#ifndef EDITOR // the editor has no item tables, and no monsters to dress
	for ( const auto& name : allegiances[type].masks )
	{
		const auto item = ItemTooltips.itemNameStringToItemID.find(name);
		if ( item != ItemTooltips.itemNameStringToItemID.end() && item->second == mask ) { return true; }
	}
#endif
	return false;
}

bool raceIsEnemy(int race, int other, bool bySwornTable)
{
	const Allegiance& side = allegiances[race];
	if ( (other == HUMAN || other == SHOPKEEPER) && side.humansHostile ) { return true; }
	return side.attacks[other] || (!side.spares[other] && bySwornTable);
}

bool raceIsFriend(int race, int other, bool otherwise)
{
	const Allegiance& side = allegiances[race];
	if ( (other == HUMAN || other == SHOPKEEPER) && side.humansHostile ) { return false; }
	if ( side.friendsIfAllied[other] ) { return monsterally[other][race]; }
	return side.friends[other] || (!side.notFriends[other] && otherwise);
}

const std::vector<Attacks::Rule>& attackPoses(int type)
{
	static const std::vector<Attacks::Rule> none;
	return type >= 0 && type < NUMMONSTERS ? attackRules[type] : none;
}
const Tactics& tactics(int type)
{
	static const Tactics none;
	return type >= 0 && type < NUMMONSTERS ? tacticsBy[type] : none;
}
const Senses& senses(int type)
{
	static const Senses none;
	return type >= 0 && type < NUMMONSTERS ? sensesBy[type] : none;
}
const Looting& looting(int type)
{
	static const Looting none;
	return type >= 0 && type < NUMMONSTERS ? lootingBy[type] : none;
}
const Follower& follower(int type)
{
	static const Follower none;
	return type >= 0 && type < NUMMONSTERS ? followerBy[type] : none;
}
const Shooting& shooting(int type)
{
	static const Shooting none;
	return type >= 0 && type < NUMMONSTERS ? shootingBy[type] : none;
}
int windupDex(int type, int windup)
{
	return type >= 0 && type < NUMMONSTERS && windup >= 1 && windup <= 3 ? windupDexBy[type][windup - 1] : 0;
}
const WeaponSwitching& weaponSwitching(int type)
{
	static const WeaponSwitching none;
	return type >= 0 && type < NUMMONSTERS ? switching[type] : none;
}
bool wieldsItems(int type) { return type >= 0 && type < NUMMONSTERS && !wielding[type].takes.empty(); }
bool wieldsAnyClass(int type) { return type >= 0 && type < NUMMONSTERS && wielding[type].anyClass; }
bool wantsWieldedItems(int type) { return type >= 0 && type < NUMMONSTERS && wielding[type].wieldedItems; }
bool wantsClassItems(int type) { return type >= 0 && type < NUMMONSTERS && wielding[type].classItems; }

bool wields(int type, const Item& item)
{
	if ( type < 0 || type >= NUMMONSTERS ) { return false; }
	const Wielding& hands = wielding[type];
	const auto listed = [](const std::vector<std::string>& list, const char* name)
	{
		return std::find(list.begin(), list.end(), name) != list.end();
	};
	const Category category = itemCategory(&item);
	if ( category == ARMOR )
	{
		const int slot = checkEquipType(&item);
		const char* const part = slot == TYPE_HAT ? "hat" : slot == TYPE_HELM ? "helm" : slot == TYPE_SHIELD ? "shield" : "";
		if ( *part && listed(hands.wearsNo, part) ) { return false; }
		if ( listed(hands.takes, "armor") || (*part && listed(hands.takes, part)) ) { return true; }
	}
	else if ( (category == WEAPON && listed(hands.takes, "weapon")) || (category == MAGICSTAFF && listed(hands.takes, "magicstaff"))
		|| (category == THROWN && listed(hands.takes, "thrown"))
		|| (category == TOOL && itemTypeIsQuiver(item.type) && listed(hands.takes, "quiver")) )
	{
		return true;
	}
#ifndef EDITOR // the editor has no item tables, and no monsters to dress
	for ( const auto& name : hands.takes )
	{
		const auto id = ItemTooltips.itemNameStringToItemID.find(name);
		if ( id != ItemTooltips.itemNameStringToItemID.end() && id->second == item.type ) { return true; }
	}
#endif
	return false;
}

bool rollsAsleep(BaronyRNG& rng, int type)
{
	return sleeps[type].oneIn > 0 && rng.rand() % sleeps[type].oneIn == 0;
}

int sleepTurns(BaronyRNG& rng, int type)
{
	return sleeps[type].turns + rng.rand() % sleeps[type].extra;
}

const XpRules& xpRules(int type)
{
	static const XpRules stock;
	return type >= 0 && type < NUMMONSTERS ? experience[type] : stock;
}

const RankStats& rankStats(int type, int rank)
{
	static const RankStats none;
	return type >= 0 && type < NUMMONSTERS && rank >= 0 && rank < 4 ? ranks[type][rank] : none;
}

bool immuneTo(int type, int effect)
{
	return type >= 0 && type < NUMMONSTERS && effect >= 0 && effect < numEffectNames && immunities[type][effect];
}

bool smiteWeak(int type) { return type >= 0 && type < NUMMONSTERS && weakToSmite[type]; }
bool isBoss(int type) { return type >= 0 && type < NUMMONSTERS && bosses[type]; }

namespace
{
const EnemyDefinition* variantOf(const Stat& stat)
{
#ifndef EDITOR
	return Enemies::of(stat);
#else
	return nullptr;
#endif
}
}

bool immuneTo(const Stat& stat, int effect)
{
	const EnemyDefinition* const variant = variantOf(stat);
	return variant && variant->ownImmunities ? variant->immune.count(effect) != 0 : immuneTo(stat.type, effect);
}
bool smiteWeak(const Stat& stat)
{
	const EnemyDefinition* const variant = variantOf(stat);
	return variant && variant->smiteWeak >= 0 ? variant->smiteWeak != 0 : smiteWeak(stat.type);
}
bool isBoss(const Stat& stat)
{
	const EnemyDefinition* const variant = variantOf(stat);
	return variant && variant->boss >= 0 ? variant->boss != 0 : isBoss(stat.type);
}
double damageTaken(const Stat& stat, int damageType)
{
	if ( const EnemyDefinition* const variant = variantOf(stat) )
	{
		const auto found = variant->damageTaken.find(damageType);
		if ( found != variant->damageTaken.end() ) { return found->second; }
	}
	return damagetables[stat.hobbitForm() ? HUMAN : stat.type][damageType]; // no gnome resistances
}
double sightRange(const Stat& stat)
{
	const EnemyDefinition* const variant = variantOf(stat);
	return variant && variant->sight >= 0 ? variant->sight : sightranges[stat.type];
}
bool spellImmune(const Stat& stat, SpellImmunity spell)
{
	const EnemyDefinition* const variant = variantOf(stat);
	return variant && variant->ownSpellImmunities ? (variant->spellImmune & (1u << static_cast<int>(spell))) != 0
		: spellImmune(stat.type, spell);
}
int charmDifficulty(const Stat& stat)
{
	const EnemyDefinition* const variant = variantOf(stat);
	return variant && variant->charmDifficulty >= 0 ? variant->charmDifficulty : charmDifficulty(stat.type);
}
XpRules xpRules(const Stat& stat)
{
	XpRules rules = xpRules(stat.type);
	const EnemyDefinition* const variant = variantOf(stat);
	if ( !variant ) { return rules; }
	// A variant that takes another species' place pays what that one would.
	for ( int type = 0; type < NUMMONSTERS; ++type )
	{
		if ( variant->replaces == monstertypename[type] ) { rules = xpRules(static_cast<Monster>(type)); }
	}
	for ( const auto& entry : variant->xp )
	{
		if ( entry.first == "kill" ) { rules.kill = entry.second; }
		else if ( entry.first == "extra" ) { rules.extra = entry.second; }
		else if ( entry.first == "no_kill_xp" ) { rules.noKillXp = entry.second != 0; }
		else if ( entry.first == "no_follower_xp" ) { rules.noFollowerXp = entry.second != 0; }
		else { rules.noVictorXp = entry.second != 0; }
	}
	return rules;
}

int editorMonster(int sprite)
{
	const auto found = builtins().sprites.find(sprite);
	if ( found != builtins().sprites.end() )
	{
		for ( int type = 0; type < NUMMONSTERS; ++type )
		{
			if ( found->second == monstertypename[type] ) { return type; }
		}
	}
	return NOTHING;
}

int femaleModel(int type) { return type >= 0 && type < NUMMONSTERS ? femaleModels[type] : 0; }
const PlayerHead& playerHead(int type) { return playerHeads[type >= 0 && type < NUMMONSTERS ? type : 0]; }
bool playerHeadModel(int sprite) { return playerHeadSprites.count(sprite) != 0; }

#ifndef EDITOR
namespace
{
bool walks(const Walking& walk, int type, int sprite)
{
	if ( walk.always ) { return true; }
	if ( walk.skins.empty() ) { return false; }
	const std::string& skin = MonsterData_t::getKeyFromSprite(sprite, type);
	return std::find(walk.skins.begin(), walk.skins.end(), skin) != walk.skins.end();
}
}

bool collides(int type, Collides what)
{
	return type >= 0 && type < NUMMONSTERS && (collisions[type] & (1u << static_cast<int>(what)));
}
bool walksThrough(int type, int other, bool allied)
{
	if ( type < 0 || type >= NUMMONSTERS || other <= 0 || other >= NUMMONSTERS ) { return false; }
	for ( int unallied = 0; unallied < (allied ? 1 : 2); ++unallied )
	{
		for ( const auto& name : passable[unallied][type] )
		{
			if ( name == monstertypename[other] ) { return true; }
		}
	}
	return false;
}
bool hasTrait(int type, Trait trait)
{
	return type >= 0 && type < NUMMONSTERS && (traits[type] & (1u << static_cast<int>(trait)));
}
const AllyGear& allyGear(int type)
{
	static const AllyGear usual;
	return type >= 0 && type < NUMMONSTERS ? allyGears[type] : usual;
}
bool AllyGear::rangedDrinks(int itemType) const
{
	for ( const auto& name : rangedPotions )
	{
		if ( name == itemNameStrings[itemType + 2] ) { return true; }
	}
	return false;
}
bool walksOnWater(int type, int sprite) { return type >= 0 && type < NUMMONSTERS && walks(walking[0][type], type, sprite); }
bool walksOnLava(int type, int sprite) { return type >= 0 && type < NUMMONSTERS && walks(walking[1][type], type, sprite); }

void die(Entity& my, int type)
{
	const std::string id = monstertypename[type];
	const auto builtin = builtins().records.find(id);
	if ( builtin == builtins().records.end() ) { return; }
	Record replaced;
	const auto content = package().definitions.find("species/" + id);
	if ( content != package().definitions.end() ) { replaced = parse(content->second); }
	// A replacement need not repeat these.
	const rapidjson::Value& record = replaced && replaced->HasMember("death") ? *replaced : *builtin->second;
	if ( record.HasMember("death") )
	{
		const rapidjson::Value& death = record["death"];
		const rapidjson::Value* gibs = &death["gibs"];
		const std::string head = std::to_string(my.sprite);
		if ( death.HasMember("variants") && death["variants"].HasMember(head.c_str()) )
		{
			gibs = &death["variants"][head.c_str()];
		}
		const auto model = [&](const rapidjson::Value& value)
		{
			return value.IsInt() ? value.GetInt() : value.IsObject() ? my.sprite + value["offset"].GetInt() : my.sprite;
		};
		for ( const auto& group : gibs->GetArray() )
		{
			const rapidjson::Value* const models = group.HasMember("models") ? &group["models"] : nullptr;
			const int count = models ? static_cast<int>(models->Size()) : group["count"].GetInt();
			for ( int i = 0; i < count; ++i )
			{
				Entity* const gib = spawnGib(&my);
				if ( !gib ) { continue; }
				if ( models ) { gib->sprite = model((*models)[i]); }
				else if ( group.HasMember("model") ) { gib->sprite = model(group["model"]); }
				if ( group.HasMember("poof") && group["poof"].GetBool() ) { gib->skill[5] = 1; }
				if ( group.HasMember("level_pitch") && group["level_pitch"].GetBool() ) { gib->pitch = 0.0; }
				serverSpawnGibForClient(gib);
			}
		}
		if ( death.HasMember("blood") )
		{
			if ( death["blood"].IsInt() ) { my.spawnBlood(death["blood"].GetInt()); }
			else if ( death["blood"].GetBool() ) { my.spawnBlood(); }
		}
		if ( death.HasMember("blood_by_skin") )
		{
			const std::string skin = MonsterData_t::getKeyFromSprite(my.sprite, type);
			const rapidjson::Value& blood = death["blood_by_skin"];
			if ( blood.HasMember(skin.c_str()) ) { my.spawnBlood(blood[skin.c_str()].GetInt()); }
		}
		if ( death.HasMember("leaf_pile") && death["leaf_pile"].GetBool() ) { spawnLeafPile(my.x, my.y, local_rng.rand() % 4); }
		if ( death.HasMember("sound_everyone") )
		{
			const int sound = death["sound_everyone"].GetInt();
			for ( int c = 0; c < MAXPLAYERS; c++ )
			{
				if ( multiplayer == SINGLE && !players[c]->isLocalPlayer() ) { continue; }
				playSoundPlayer(c, sound, 128);
				if ( multiplayer == SINGLE ) { break; }
			}
		}
		if ( death.HasMember("splinters") )
		{
			const rapidjson::Value& splinters = death["splinters"];
			for ( int c = 0; c < splinters["count"].GetInt(); c++ )
			{
				Entity* const entity = spawnGib(&my);
				if ( !entity ) { continue; }
				entity->skill[5] = 1; // poof
				entity->flags[INVISIBLE] = false;
				entity->sprite = splinters["model"].GetInt();
				entity->x = my.x;
				entity->y = my.y;
				entity->z = -7 + local_rng.rand() % 14;
				entity->yaw = (local_rng.rand() % 360) * PI / 180.0;
				entity->pitch = (local_rng.rand() % 360) * PI / 180.0;
				entity->roll = (local_rng.rand() % 360) * PI / 180.0;
				entity->vel_x = cos(entity->yaw) * (0.5 + (local_rng.rand() % 100) / 100.f);
				entity->vel_y = sin(entity->yaw) * (0.5 + (local_rng.rand() % 100) / 100.f);
				entity->vel_z = -.25;
				entity->fskill[3] = 0.04;
				serverSpawnGibForClient(entity);
			}
		}
		const auto play = [&](const rapidjson::Value& sound)
		{
			const int choices = sound[1].GetInt();
			playSoundEntity(&my, sound[0].GetInt() + (choices > 1 ? local_rng.rand() % choices : 0), sound[2].GetInt());
		};
		const char* const which = arachnophobia_filter && death.HasMember("arachnophobia_sound") ? "arachnophobia_sound" : "sound";
		const EnemyDefinition* const variant = Enemies::of(my.getUID());
		{
			const Enemies::SoundCue cue("death");
			if ( variant && variant->deathSounds )
			{
				playSoundEntity(&my, enemySoundBase + variant->deathSound + local_rng.rand() % variant->deathSounds, 128);
			}
			else if ( death.HasMember(which) ) { play(death[which]); }
		}
		if ( death.HasMember("also_sound") ) { play(death["also_sound"]); }
		if ( death.HasMember("smoke") ) { spawnPoof(my.x, my.y, my.z, death["smoke"].GetFloat(), true); }
	}
	my.removeMonsterDeathNodes();
	list_RemoveNode(my.mynode);
}
#endif

void applySounds(Entity& my, Stat* stats, int type, const char* variant)
{
	if ( type < 0 || type >= NUMMONSTERS ) { return; }
	const std::string id = monstertypename[type];
	const auto builtin = builtins().records.find(id);
	if ( builtin == builtins().records.end() ) { return; }
	Record replaced;
	const auto content = package().definitions.find("species/" + id);
	if ( content != package().definitions.end() ) { replaced = parse(content->second); }
	// A replacement need not repeat these.
	const rapidjson::Value& record = replaced && replaced->HasMember("sounds") ? *replaced : *builtin->second;
	if ( !record.HasMember("sounds") ) { return; }
	const auto apply = [&](const rapidjson::Value& sounds)
	{
		if ( sounds.HasMember("spot") ) { my.skill[11] = sounds["spot"].GetInt(); }       // MONSTER_SPOTSND
		if ( sounds.HasMember("spot_count") ) { my.skill[12] = sounds["spot_count"].GetInt(); }
		if ( sounds.HasMember("idle") ) { my.skill[19] = sounds["idle"].GetInt(); }       // MONSTER_IDLESND
		if ( stats && sounds.HasMember("idle_count") ) { stats->monster_idlevar = sounds["idle_count"].GetInt(); }
	};
	apply(record["sounds"]);
	if ( variant && record["sounds"].HasMember(variant) ) { apply(record["sounds"][variant]); }
}

void applySpecies(Stat& stats, int sprite)
{
	std::string id;
	if ( sprite >= 1000 && sprite - 1000 < NUMMONSTERS )
	{
		id = monstertypename[sprite - 1000];
	}
	else
	{
		const auto found = builtins().sprites.find(sprite);
		if ( found == builtins().sprites.end() ) { return; }
		id = found->second;
	}
	const auto builtin = builtins().records.find(id);
	if ( builtin == builtins().records.end() ) { return; }

	Record replaced;
	const auto content = package().definitions.find("species/" + id);
	if ( content != package().definitions.end() ) { replaced = parse(content->second); }
	const rapidjson::Value& record = replaced ? *replaced : *builtin->second;

	if ( !record.HasMember("keep_type") )
	{
		for ( int i = 0; i < NUMMONSTERS; ++i )
		{
			if ( id == monstertypename[i] ) { stats.type = static_cast<Monster>(i); break; }
		}
	}
	applyMembers(stats, record);
}
}
