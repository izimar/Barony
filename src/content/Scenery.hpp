#pragma once

#include <string>

namespace Overhaul {
namespace Scenery {
// Maps use symbolic references because the number of native models can change.
// They resolve to appended model indices when the map's entities are created.
constexpr int lit = 30000;     // shaded by the lightmap
constexpr int glowing = 31000; // drawn at full brightness
constexpr int maxModels = 256;
constexpr int maxSize = 256;
// One scenery cell spans two native voxels, or 1/16 of a tile.
constexpr float scale = 2.f;
// Cell values with a meaning beyond their palette color.
constexpr int hidden = 254; // solid, but never drawn
constexpr int empty = 255;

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
