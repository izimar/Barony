#pragma once
#include "ExtraModels.hpp"

// The Tuckborough Hobbit: a male player race on the gnome body with its own models.
// Stat::isHobbit() and Stat::hobbitTraits() say who is one.
namespace Hobbit {
constexpr int invisibilityCost = 10;
constexpr int maxHPPercentLost = 15;
constexpr int startingStealth = 80;

inline int part(const char* name)
{
	return Overhaul::ExtraModels::find(std::string("game/models/player_races/tuckborough_hobbit/") + name + ".vox");
}
inline bool available()
{
	for ( const char* name : { "head", "head_capped", "torso", "legright", "legleft", "armright", "armleft",
		"armright_bent", "armleft_bent", "hud_right", "hud_left" } )
	{
		if ( part(name) < 0 ) { return false; }
	}
	return true;
}
// Either of its heads: with all its curls, or cropped to go under headgear.
inline bool isHead(int sprite)
{
	return sprite >= 0 && (sprite == part("head") || sprite == part("head_capped"));
}
// The model to draw instead of a stock gnome one, for a player who is a hobbit.
inline int model(bool hobbit, const char* name, int stock)
{
	const int own = hobbit ? part(name) : -1;
	return own >= 0 ? own : stock;
}
// A bent arm for a straight one of ours, or -1.
inline int bent(int sprite)
{
	if ( sprite < 0 ) { return -1; }
	if ( sprite == part("armright") ) { return part("armright_bent"); }
	if ( sprite == part("armleft") ) { return part("armleft_bent"); }
	return -1;
}
}
