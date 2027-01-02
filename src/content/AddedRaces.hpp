#pragma once
#include "../main.hpp"
#include "../game.hpp"
#include "ExtraModels.hpp"
#include "IronHills.hpp"
#include "LonelyMountain.hpp"
#include "Hobbit.hpp"

// Player races the package adds. One row each.
namespace AddedRaces {
struct Race
{
	int race;           // PlayerRaces, also what clients and saves are given
	const char* key;    // folder under game/models/player_races/ and the name scripts see
	int nameLine;       // line in lang/en.txt
	bool maleOnly;
	bool humanBody;     // false where the race borrows another body, as the hobbit does the gnome's
};
constexpr Race list[] = {
	{ RACE_IRON_HILLS_DWARF, "iron_hills_dwarf", 9500, false, true },
	{ RACE_LONELY_MOUNTAIN_DWARF, "lonely_mountain_dwarf", 9501, true, true },
	{ RACE_SINDAR_ELF, "sindar_elf", 9502, true, true },
	{ RACE_TUCKBOROUGH_HOBBIT, "tuckborough_hobbit", 9503, true, false },
};
inline const Race* find(int race)
{
	for ( const auto& entry : list ) { if ( entry.race == race ) { return &entry; } }
	return nullptr;
}
inline int part(const Race& entry, const char* name)
{
	return Overhaul::ExtraModels::find(std::string("game/models/player_races/") + entry.key + "/" + name + ".vox");
}
inline int part(int race, const char* name)
{
	const Race* entry = find(race);
	return entry ? part(*entry, name) : -1;
}
// Whether the package has what the race needs.
inline bool available(int race)
{
	const Race* entry = find(race);
	return entry && part(*entry, "head") >= 0 && (race != RACE_IRON_HILLS_DWARF || IronHills::available())
		&& (race != RACE_TUCKBOROUGH_HOBBIT || Hobbit::available());
}
inline bool maleOnly(int race) { const Race* entry = find(race); return entry && entry->maleOnly; }
// Whether the race is drawn on the human body.
inline bool humanBody(int race) { const Race* entry = find(race); return entry && entry->humanBody; }
inline const Race* ofHead(int sprite)
{
	if ( sprite < 0 ) { return nullptr; }
	for ( const auto& entry : list ) { if ( part(entry, "head") == sprite || part(entry, "head_helmet") == sprite ) { return &entry; } }
	return nullptr;
}
// Whether the sprite is this added race's default model for a part.
inline bool isPart(int sprite, const char* name)
{
	if ( sprite < 0 ) { return false; }
	for ( const auto& entry : list ) { if ( part(entry, name) == sprite ) { return true; } }
	return false;
}
// The available added races, in the order the race list shows them.
inline int count()
{
	int result = 0;
	for ( const auto& entry : list ) { result += available(entry.race) ? 1 : 0; }
	return result;
}
inline int at(int index)
{
	for ( const auto& entry : list )
	{
		if ( available(entry.race) && index-- == 0 ) { return entry.race; }
	}
	return RACE_HUMAN;
}
}
