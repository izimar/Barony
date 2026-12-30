#pragma once
#include <rapidjson/document.h>
#include <map>
#include <string>
#include <vector>

// Where each humanoid limb attaches, as data: per part, an ordered list of adjustments, some
// conditional on the models worn. Free of game headers so the loader and its tests can read it.
namespace Overhaul
{
// Parts that can be mounted.
constexpr const char* mountNames[] = { "torso", "right_leg", "left_leg", "right_arm", "left_arm", "cloak" };

// A model number, or an item whose model is meant.
struct ModelRef
{
	int number = 0;
	std::string item;        // if set, the item's name
	bool shortModel = false; // its model on short creatures
	int plus = 0;
};

struct Condition
{
	enum Kind { MODEL, HEAD, TORSO, BODY_Z, PITCH_BELOW };
	Kind kind = MODEL;
	bool negate = false;
	std::vector<ModelRef> models;
	double low = 0.0, high = 0.0;
};

struct MountStep
{
	enum Kind { MOVE, PIVOT, SCALE, SCALE_Z, SCALE_FROM_LIMBS, TURN, PITCH, FIT_TORSO, IF };
	Kind kind = MOVE;
	double value[3] = { 0.0, 0.0, 0.0 }; // angles in radians
	Condition condition;
	std::vector<MountStep> then, otherwise;
};

using Mounts = std::map<std::string, std::vector<MountStep>>; // by part name

// Adds or replaces the parts described by an object of part name to steps.
bool readMounts(const rapidjson::Value& value, Mounts& mounts, std::string& error);
}
