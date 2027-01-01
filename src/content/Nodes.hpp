#pragma once

#include "FloorMaze.hpp"
#include <rapidjson/document.h>
#include <string>
#include <vector>

// Reward nodes: a spot in a wall that pays out once when it is dug. A package defines what one
// looks like, how many a floor gets and what it gives. This file has no engine dependencies.
namespace Overhaul {
namespace Nodes {
struct Art { int model = 0; int height = 0; };
struct Reward { std::string item; int weight = 1; int least = 1, most = 1; };
struct Count { int count = 0; int weight = 1; };

struct Def
{
	Art closed; // covers the wall and vanishes when it is dug
	Art opened; // stands inside the wall, and shows once it is gone
	std::vector<Count> counts; // how many a floor gets
	int goldPercent = 0;       // all of a floor's nodes share this much of its other gold
	std::vector<Reward> table; // or each node gives one roll on this
};

bool read(const rapidjson::Value& value, Def& def, std::string& error);
int rollCount(const Def& def, const FloorMaze::Pick& pick);
// The index of the reward in the table.
int rollReward(const Def& def, const FloorMaze::Pick& pick);
// Splits an amount evenly, giving the first ones what is left over.
std::vector<int> split(int total, int parts);
}
}
