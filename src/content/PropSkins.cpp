#include "../main.hpp"
#include "../game.hpp"
#include "../entity.hpp"
#include "../files.hpp"
#include "ContentManager.hpp"
#include "ExtraModels.hpp"
#include "PropSkins.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace Overhaul {
namespace PropSkins {
namespace {
std::vector<Zone> zones;

// Prop name to its stock model numbers, from the model list. Some names are listed twice.
std::multimap<std::string, int> stockModels()
{
	std::multimap<std::string, int> result;
	const char* directory = PHYSFS_getRealDir("models/models.txt");
	if ( !directory ) { return result; }
	const std::string list = std::string(directory) + PHYSFS_getDirSeparator() + "models/models.txt";
	File* fp = openDataFile(list.c_str(), "rb");
	if ( !fp ) { return result; }
	char name[128];
	for ( int c = 0; !fp->eof(); ++c )
	{
		name[0] = '\0';
		fp->gets2(name, sizeof(name));
		result.emplace(name, c);
	}
	FileIO::close(fp);
	return result;
}

bool inside(const std::set<std::string>& pieces, int x, int y)
{
	return std::any_of(zones.begin(), zones.end(), [&](const Zone& zone) {
		return x >= zone.x && y >= zone.y && x < zone.x + zone.width && y < zone.y + zone.height
			&& (pieces.count(zone.piece) || pieces.count(zone.role));
	});
}

// Depends only on the map and the place, never on the order entities are visited.
Uint32 roll(int x, int y, int model)
{
	Uint32 h = mapseed ^ (static_cast<Uint32>(x) * 73856093u) ^ (static_cast<Uint32>(y) * 19349663u)
		^ (static_cast<Uint32>(model) * 83492791u);
	h ^= h >> 16;
	h *= 0x7feb352du;
	h ^= h >> 15;
	h *= 0x846ca68bu;
	return h ^ (h >> 16);
}
}

void addZone(const Zone& zone) { zones.push_back(zone); }
void clearZones() { zones.clear(); }

void apply()
{
	const PropSkinRules& rules = package().propSkins;
	if ( rules.skins.empty() || secretlevel || !rules.floors.count(currentlevel) || !map.entities )
	{
		clearZones();
		return;
	}
	const auto stock = stockModels();
	std::map<int, const PropSkinRules::Skin*> skins;
	std::set<int> anchors;
	for ( const auto& skin : rules.skins )
	{
		const auto range = stock.equal_range(skin.prop);
		for ( auto it = range.first; it != range.second; ++it ) { skins.emplace(it->second, &skin); }
		if ( range.first == range.second ) { printlog("[Content] Prop skin names no stock model: %s", skin.prop.c_str()); }
	}
	for ( const auto& name : rules.campAnchors )
	{
		const auto range = stock.equal_range(name);
		for ( auto it = range.first; it != range.second; ++it ) { anchors.insert(it->second); }
	}
	const auto kept = [&](int x, int y) {
		const bool shop = shoparea && x >= 0 && y >= 0 && x < static_cast<int>(map.width)
			&& y < static_cast<int>(map.height) && shoparea[y + x * map.height];
		return shop || inside(rules.keepPieces, x, y);
	};

	std::vector<std::pair<int, int>> fires;
	for ( node_t* node = map.entities->first; node; node = node->next )
	{
		const Entity* entity = static_cast<Entity*>(node->element);
		const int x = static_cast<int>(entity->x) >> 4, y = static_cast<int>(entity->y) >> 4;
		if ( anchors.count(entity->sprite) && !kept(x, y) ) { fires.emplace_back(x, y); }
	}

	int count = 0, camp = 0, left = 0;
	Uint32 layout = 0; // the same on every peer that drew the same picks
	for ( node_t* node = map.entities->first; node; node = node->next )
	{
		Entity* entity = static_cast<Entity*>(node->element);
		const auto found = skins.find(entity->sprite);
		if ( found == skins.end() ) { continue; }
		const PropSkinRules::Skin& skin = *found->second;
		const int x = static_cast<int>(entity->x) >> 4, y = static_cast<int>(entity->y) >> 4;
		if ( kept(x, y) ) { ++left; continue; }
		const bool inCamp = inside(rules.campPieces, x, y)
			|| std::any_of(fires.begin(), fires.end(), [&](const std::pair<int, int>& fire) {
				return std::max(std::abs(fire.first - x), std::abs(fire.second - y)) <= rules.campRadius;
			});
		if ( skin.camp && !inCamp ) { continue; }
		int total = 0;
		for ( const auto& variant : skin.variants ) { total += variant.weight; }
		int pick = static_cast<int>(roll(x, y, entity->sprite) % static_cast<Uint32>(total));
		for ( const auto& variant : skin.variants )
		{
			if ( (pick -= variant.weight) >= 0 ) { continue; }
			const int model = variant.model.empty() ? -1 : ExtraModels::find(variant.model);
			if ( model >= 0 )
			{
				entity->skinModel = model;
				entity->skinOf = entity->sprite;
				++count;
				camp += skin.camp;
				layout += roll(x, y, model);
			}
			break;
		}
	}
	printlog("[Content] Skinned %d props on floor %d, %d of them camp gear, %d left as they are in homes and shops, layout %08x", count, currentlevel, camp, left, layout);
	clearZones();
}
}
}