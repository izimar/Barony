#pragma once
#include "ExtraModels.hpp"
#include "ContentManager.hpp"

namespace IronHills {
inline int part(const char* name)
{
	return Overhaul::ExtraModels::find(std::string("game/models/player_races/iron_hills_dwarf/") + name + ".vox");
}
inline int keg()
{
	const auto* spell = Overhaul::spellDefinition("spell_keg");
	return spell && spell->base == "spell_rally" ? spell->number : -1;
}
inline bool available() { return keg() >= 0 && part("head") >= 0; }
constexpr int treeRadius = 24;
constexpr int cooldownSeconds = 300;
}
