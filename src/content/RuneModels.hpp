#pragma once

#include <map>
#include <string>

// Each rune's own dropped model, game/models/items/runes/<id>.vox, by item type.
// Indices are assigned at startup and differ with the active package.
namespace Overhaul { namespace RuneModels {
inline std::map<int, int>& indices()
{
	static std::map<int, int> value;
	return value;
}
inline std::string path(const std::string& id) { return "game/models/items/runes/" + id + ".vox"; }
} }
