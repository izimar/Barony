// A species record's "attack_poses": which attack a monster winds up for, by what it holds.
// Rules are tried in order; where none applies the engine's defaults stand.
#pragma once

#include <cstring>
#include <string>
#include <vector>
#include "rapidjson/document.h"

namespace Overhaul
{
namespace Attacks
{
// The names a rule's "pose" takes. The engine maps them to its MONSTER_POSE values in this order.
constexpr const char* poseNames[] = { "none", "swing_vertical", "swing_horizontal", "jab",
	"melee1", "melee2", "melee3", "magic1", "magic2", "magic3", "ranged1", "ranged2", "ranged3",
	"special1", "flail", "vampire_drain", "vampire_aura", "mimic_magic", "moth_magic", "moth_melee" };

// What is in hand. A rule's "weapon" also takes "held" (anything), "ranged" (with crossbows and
// thrown things), "axe_mace_whip" (with flails) and "melee" (any of those and other hand weapons).
enum class Held { Bare, Magicstaff, Spellbook, Potion, Crossbow, Thrown, Bow, Flail, AxeMaceWhip, Blade };
constexpr const char* weaponNames[] = { "any", "bare", "held", "magicstaff", "spellbook", "potion",
	"crossbow", "thrown", "ranged", "flail", "axe_mace_whip", "melee" };

struct Rule
{
	int weapon = 0;       // index into weaponNames
	int cooldown = -1;    // the special cooldown it wants, or any
	std::string state;    // a stance name, or any
	std::vector<int> sprites;
	std::vector<int> poses; // one, or a random pick
};

inline bool matches(int weapon, Held held)
{
	switch ( weapon )
	{
		case 0: return true;
		case 1: return held == Held::Bare;
		case 2: return held != Held::Bare;
		case 3: return held == Held::Magicstaff;
		case 4: return held == Held::Spellbook;
		case 5: return held == Held::Potion;
		case 6: return held == Held::Crossbow;
		case 7: return held == Held::Thrown;
		case 8: return held == Held::Crossbow || held == Held::Thrown || held == Held::Bow;
		case 9: return held == Held::Flail;
		case 10: return held == Held::Flail || held == Held::AxeMaceWhip;
		default: return held == Held::Flail || held == Held::AxeMaceWhip || held == Held::Blade;
	}
}

// The index into poseNames, or -1 when no rule applies. random(n) returns 0 to n-1.
template <class InState, class Random>
int choose(const std::vector<Rule>& rules, Held held, int cooldown, int sprite, InState inState, Random random)
{
	for ( const Rule& rule : rules )
	{
		if ( !matches(rule.weapon, held) || (rule.cooldown >= 0 && rule.cooldown != cooldown) ) { continue; }
		if ( !rule.state.empty() && !inState(rule.state.c_str()) ) { continue; }
		if ( !rule.sprites.empty() )
		{
			bool found = false;
			for ( const int wanted : rule.sprites ) { found = found || wanted == sprite; }
			if ( !found ) { continue; }
		}
		return rule.poses[rule.poses.size() > 1 ? random(static_cast<int>(rule.poses.size())) : 0];
	}
	return -1;
}

inline bool parse(const rapidjson::Value& value, std::vector<Rule>* out)
{
	auto indexOf = [](const auto& names, const rapidjson::Value& name)
	{
		int index = 0;
		for ( const char* const known : names )
		{
			if ( name.IsString() && !std::strcmp(known, name.GetString()) ) { return index; }
			++index;
		}
		return -1;
	};
	if ( !value.IsArray() || value.Size() > 64 ) { return false; }
	std::vector<Rule> rules;
	for ( const auto& entry : value.GetArray() )
	{
		if ( !entry.IsObject() || !entry.HasMember("pose") ) { return false; }
		Rule rule;
		for ( const auto& member : entry.GetObject() )
		{
			const char* const key = member.name.GetString();
			const rapidjson::Value& field = member.value;
			if ( !std::strcmp(key, "weapon") )
			{
				rule.weapon = indexOf(weaponNames, field);
				if ( rule.weapon < 0 ) { return false; }
			}
			else if ( !std::strcmp(key, "cooldown") && field.IsInt() && field.GetInt() >= 0 && field.GetInt() <= 100000 )
			{
				rule.cooldown = field.GetInt();
			}
			else if ( !std::strcmp(key, "state") && field.IsString() && field.GetStringLength() < 64 )
			{
				rule.state = field.GetString();
			}
			else if ( !std::strcmp(key, "sprites") && field.IsArray() && field.Size() <= 64 )
			{
				for ( const auto& sprite : field.GetArray() )
				{
					if ( !sprite.IsInt() ) { return false; }
					rule.sprites.push_back(sprite.GetInt());
				}
			}
			else if ( !std::strcmp(key, "pose") )
			{
				const bool list = field.IsArray();
				if ( list && (field.Empty() || field.Size() > 16) ) { return false; }
				for ( rapidjson::SizeType i = 0; i < (list ? field.Size() : 1); ++i )
				{
					const int pose = indexOf(poseNames, list ? field[i] : field);
					if ( pose < 0 ) { return false; }
					rule.poses.push_back(pose);
				}
			}
			else
			{
				return false;
			}
		}
		rules.push_back(rule);
	}
	if ( out ) { *out = rules; }
	return true;
}
}
}
