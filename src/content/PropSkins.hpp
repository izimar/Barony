#pragma once

#include <set>
#include <string>
#include <vector>

class Entity;

// Prop skins: content data that draws a map prop with another model depending on where it stands.
// Only the drawing changes. The entity keeps its sprite, size, collision and behavior.
namespace Overhaul {
struct PropSkinRules
{
	struct Variant { std::string model; int weight = 1; }; // an empty model keeps the prop's own
	struct Skin { std::string prop; bool camp = false; std::vector<Variant> variants; };
	std::set<int> floors;                // main dungeon floors
	std::set<std::string> campPieces;    // floor kit pieces, by id or role, that are camps
	std::set<std::string> keepPieces;    // and those that are never reskinned
	std::set<std::string> campAnchors;   // props that make a camp around them
	int campRadius = 0;                  // in tiles
	std::vector<Skin> skins;
};

namespace PropSkins {
// A floor kit piece on the map, in tiles.
struct Zone { int x, y, width, height; std::string piece, role; };

void addZone(const Zone& zone);
void clearZones();
// Picks a skin for every prop on the current map. Every peer builds the same map from the same seed,
// so each reaches the same picks without being told. Forgets the zones.
void apply();
}
}