#pragma once

#include "Nodes.hpp"
#include <map>
#include <string>

// The reward nodes on the current level. Every peer records them while it makes the level, with
// the same rewards, and the host pays one out when its wall is dug.
namespace Overhaul {
namespace Nodes {
void clear();
// The reward is rolled now, from the map seed, so that a reload gives the same one.
void add(int x, int y, const std::string& id, const Def& def, const FloorMaze::Pick& pick);
// Splits each kind's share of the floor's gold between its nodes. Call once the gold is placed.
void shareGold();
// Call before a wall is removed by digging. True when it held a node, which then gives only this.
bool open(int x, int y);
// For the floor report: how many of each kind are left, and the gold they hold.
void report(std::map<std::string, int>& counts);
}
}
