#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace Overhaul
{
struct StartingItem
{
	std::string item;                   // internal item name
	std::string status = "serviceable"; // see itemStatusNames
	int count = 1;
	int appearance = 0;
	int hotbar = -1;    // hotbar slot from 0, -1 for none
	bool equip = false; // worn or wielded at the start
};

// Index order matches the engine's PRO_ numbers, STATUS values and attributes.
constexpr const char* skillNames[] = { "lockpicking", "stealth", "trading", "appraisal", "thaumaturgy",
	"leadership", "mysticism", "sorcery", "ranged", "sword", "mace", "axe", "polearm", "shield",
	"unarmed", "alchemy" };
constexpr const char* attributeNames[] = { "str", "dex", "con", "int", "per", "chr" };
constexpr const char* itemStatusNames[] = { "broken", "decrepit", "worn", "serviceable", "excellent" };

struct ClassDefinition
{
	int hp = 30;
	int mp = 20;
	int attributes[6] = {};
	std::map<std::string, int> skills;
	std::vector<StartingItem> items; // given in this order
	int rationCost = 4;              // cooking costs, checked by the client that cooks
	int torchCost = 4;
};

// Read natively because clients show these or the engine draws with them.
// Lua reads the same files for the behavior.
struct RallySettings
{
	int cost = 20;
	int seconds = 10;
	int ac = 3;
	int mp_interval = 2;
};

// The compiled captain and cook, used when no package is mounted.
std::map<std::string, ClassDefinition> defaultClasses();

struct Package
{
	// All paths are package-relative with forward slashes. Lookups never open arbitrary paths.
	std::set<std::string> files;
	std::map<std::string, std::string> definitionKeys;
	std::map<std::string, std::string> patches;
	std::set<std::string> nativeAbilities;
	const std::string* findData(const std::string& reference) const;

	// A definition is indexed by category/id, independent of organizational subfolders.
	std::map<std::string, std::string> definitions;
	std::map<std::string, std::string> scripts;
	std::string root;
	std::string digest = std::string(64, '0');
	std::map<std::string, ClassDefinition> classes = defaultClasses(); // by class id
	RallySettings rally;
	int presenceDivisor = 8;
	int doublePercent = 5;
	int mappingBase = 16;
	int mappingBonus = 8;
};

// Published only after the entire package validates. No disk reads during class selection.
const Package& package();
// Without knownItem, item names in class definitions are not checked.
using ItemCheck = bool (*)(const std::string&);
bool mount(const std::string& root, std::string& error, ItemCheck knownItem = nullptr);
// Null for a class whose loadout is compiled.
const ClassDefinition* classDefinition(int classId);
bool isPackagePath(const std::string& path);
}
