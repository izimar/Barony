#include "Nodes.hpp"

#include "FloorReader.hpp"

namespace Overhaul {
namespace Nodes {
namespace {
using FloorKit::Reader;

void readArt(Reader& node, const char* key, Art& art, std::string& error)
{
	const auto* v = node.find(key, true);
	if ( !v ) { return; }
	Reader reader(*v, std::string("node.") + key, error);
	reader.model("model", art.model);
	reader.integer("height", art.height, -400, 1000);
	reader.done();
}

template<typename T> int weighted(const std::vector<T>& list, const FloorMaze::Pick& pick)
{
	int total = 0;
	for ( const auto& one : list ) { total += one.weight; }
	int roll = pick(total);
	int n = 0;
	while ( roll >= list[n].weight ) { roll -= list[n++].weight; }
	return n;
}
}

bool read(const rapidjson::Value& value, Def& def, std::string& error)
{
	error.clear();
	Reader root(value, "node", error);
	readArt(root, "closed", def.closed, error);
	readArt(root, "opened", def.opened, error);
	if ( const auto* list = root.array("counts", true, 16) )
	{
		for ( const auto& item : list->GetArray() )
		{
			Count count;
			Reader reader(item, "node.counts", error);
			reader.integer("count", count.count, 0, 16);
			reader.integer("weight", count.weight, 1, 10000);
			reader.done();
			def.counts.push_back(count);
		}
	}
	root.integer("gold_percent", def.goldPercent, 1, 1000, false);
	if ( const auto* list = root.array("table", false, 64) )
	{
		for ( const auto& item : list->GetArray() )
		{
			Reward reward;
			Reader reader(item, "node.table", error);
			const auto* name = reader.find("item", true);
			if ( name && (!name->IsString() || !name->GetStringLength() || name->GetStringLength() > 64) ) { reader.fail("item must be an item name"); }
			else if ( name ) { reward.item = name->GetString(); }
			reader.integer("weight", reward.weight, 1, 10000);
			reader.integer("least", reward.least, 1, 50, false);
			reward.most = reward.least;
			reader.integer("most", reward.most, reward.least, 50, false);
			reader.done();
			def.table.push_back(reward);
		}
	}
	if ( error.empty() && (def.goldPercent > 0) == !def.table.empty() ) { root.fail("needs either gold_percent or table"); }
	root.done();
	return error.empty();
}

int rollCount(const Def& def, const FloorMaze::Pick& pick) { return def.counts[weighted(def.counts, pick)].count; }

int rollReward(const Def& def, const FloorMaze::Pick& pick) { return weighted(def.table, pick); }

std::vector<int> split(int total, int parts)
{
	std::vector<int> result;
	for ( int n = 0; n < parts; ++n ) { result.push_back(total / parts + (n < total % parts ? 1 : 0)); }
	return result;
}
}
}
