#include "NodeSpots.hpp"

#include "../main.hpp"
#include "../game.hpp"
#include "../entity.hpp"
#include "../items.hpp"
#include "../prng.hpp"
#include <cmath>
#include <map>

namespace Overhaul {
namespace Nodes {
namespace {
struct Node
{
	std::string id, item; // the item is empty for a share of gold
	int amount = 0;
	int goldPercent = 0;
};
std::map<std::pair<int, int>, Node> nodes;

Entity* loose(int x, int y)
{
	Entity* entity = newEntity(-1, 1, map.entities, nullptr);
	entity->flags[UPDATENEEDED] = true;
	entity->flags[PASSABLE] = true;
	entity->x = x * 16 + 5 + local_rng.rand() % 6;
	entity->y = y * 16 + 5 + local_rng.rand() % 6;
	entity->z = 0;
	entity->sizex = 4;
	entity->sizey = 4;
	entity->yaw = local_rng.rand() % 360 * PI / 180;
	entity->vel_z = -.25 - (local_rng.rand() % 3) / 10.0;
	return entity;
}
}

void clear() { nodes.clear(); }

void add(int x, int y, const std::string& id, const Def& def, const FloorMaze::Pick& pick)
{
	Node node;
	node.id = id;
	node.goldPercent = def.goldPercent;
	if ( !def.table.empty() )
	{
		const Reward& reward = def.table[rollReward(def, pick)];
		node.item = reward.item;
		node.amount = reward.least + pick(reward.most - reward.least + 1);
	}
	nodes[{ x, y }] = node;
}

void shareGold()
{
	int gold = 0;
	for ( node_t* node = map.entities->first; node; node = node->next )
	{
		const auto* entity = static_cast<Entity*>(node->element);
		if ( entity->behavior == &actGoldBag ) { gold += entity->goldAmount; }
	}
	std::map<std::string, std::vector<Node*>> kinds;
	for ( auto& node : nodes ) { if ( node.second.goldPercent ) { kinds[node.second.id].push_back(&node.second); } }
	for ( auto& kind : kinds )
	{
		const int total = static_cast<int>(std::lround(gold * kind.second.front()->goldPercent / 100.));
		const auto parts = split(total, static_cast<int>(kind.second.size()));
		for ( size_t n = 0; n < parts.size(); ++n ) { kind.second[n]->amount = parts[n]; }
		printlog("[Nodes] %d '%s' nodes hold %d beside %d gold.", static_cast<int>(parts.size()), kind.first.c_str(), total, gold);
	}
}

void report(std::map<std::string, int>& counts)
{
	for ( const auto& node : nodes )
	{
		++counts["nodes_" + node.second.id];
		if ( node.second.item.empty() ) { counts["node_gold"] += node.second.amount; }
	}
}

bool open(int x, int y)
{
	const auto it = nodes.find({ x, y });
	if ( it == nodes.end() ) { return false; }
	const Node node = it->second;
	nodes.erase(it);
	if ( multiplayer == CLIENT ) { return true; }
	if ( node.item.empty() )
	{
		if ( node.amount <= 0 ) { return true; }
		Entity* entity = loose(x, y);
		entity->sprite = node.amount < 5 ? 1379 : 130; // coins or a bag
		entity->goldAmount = node.amount;
		entity->goldBouncing = 0;
		entity->behavior = &actGoldBag;
		return true;
	}
	int type = 0;
	while ( type < NUMITEMS && node.item != itemNameStrings[type + 2] ) { ++type; }
	if ( type >= NUMITEMS )
	{
		printlog("error: node '%s' gives an unknown item '%s'.", node.id.c_str(), node.item.c_str());
		return true;
	}
	for ( int n = 0; n < node.amount; ++n )
	{
		Entity* entity = loose(x, y);
		entity->flags[INVISIBLE] = true;
		entity->flags[USERFLAG1] = true; // no collision
		entity->behavior = &actItem;
		entity->skill[10] = type;
		entity->skill[11] = WORN;
		entity->skill[12] = 0; // beatitude
		entity->skill[13] = 1; // count
		entity->skill[14] = local_rng.rand();
		entity->skill[15] = 0; // not yet identified
	}
	return true;
}
}
}
