#pragma once

#include <algorithm>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace Overhaul {
namespace Scenery {
// Maps use symbolic references because the number of native models can change.
// They resolve to appended model indices when the map's entities are created.
constexpr int lit = 30000;     // shaded by the lightmap
constexpr int glowing = 31000; // drawn at full brightness
constexpr int maxModels = glowing - lit; // every slot a map can name
constexpr int maxSize = 256;
// One scenery cell spans two native voxels, or 1/16 of a tile.
constexpr float scale = 2.f;
// Cell values with a meaning beyond their palette color.
constexpr int hidden = 254; // solid, but never drawn
constexpr int empty = 255;
// Spare skills of an iron door in a map, for a leaf of scenery instead of the native one. Zero for none.
constexpr int doorLeafSkill = 17;
constexpr int doorLeafHeightSkill = 18;

struct Models
{
	int first = -1;
	int count = 0;
};

inline Models& models()
{
	static Models range;
	return range;
}

// What moving from the loaded models to the wanted ones takes. The rest stay.
struct Changes
{
	std::vector<int> release;
	std::vector<int> load;
};

inline Changes changes(const std::set<int>& loaded, const std::set<int>& wanted)
{
	Changes result;
	std::set_difference(loaded.begin(), loaded.end(), wanted.begin(), wanted.end(), std::back_inserter(result.release));
	std::set_difference(wanted.begin(), wanted.end(), loaded.begin(), loaded.end(), std::back_inserter(result.load));
	return result;
}

// A file is three sizes, one byte per cell and a 256 color palette.
inline bool validFile(unsigned x, unsigned y, unsigned z, long long length)
{
	const unsigned limit = maxSize;
	return x && y && z && x <= limit && y <= limit && z <= limit
		&& length == 780LL + static_cast<long long>(x) * y * z;
}

inline std::string path(int slot)
{
	return "game/models/scenery/" + std::to_string(slot) + ".vox";
}

inline bool isReference(int model)
{
	return model >= lit && model < glowing + maxModels;
}

inline bool isGlowing(int model)
{
	return isReference(model) && model >= glowing;
}

// Unavailable scenery falls back to model 0, which is never drawn.
inline int resolve(int model)
{
	const int slot = model - (model >= glowing ? glowing : lit);
	return isReference(model) && slot < models().count ? models().first + slot : 0;
}

inline bool isModel(int index)
{
	return models().first >= 0 && index >= models().first && index < models().first + models().count;
}
}
}
