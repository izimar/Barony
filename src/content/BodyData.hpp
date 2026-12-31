#pragma once
#include <rapidjson/document.h>
#include <array>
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

// A limb a creature is built from. Their order is the order the species' motion expects.
struct LimbSpec
{
	struct ByHead { std::vector<int> head; int model = 0; };
	int model = 0;              // stock model, -1 for none until something is held or worn
	std::vector<ByHead> heads;  // other models for particular head models
	int headPlus = -1;          // instead of model: the body's own model plus this
	std::vector<std::pair<int, int>> variants; // other models for a species' numbered looks
	int pivot = 0;              // index into the species' limbs.txt offsets, -1 for none
	double pivotAdd[3] = { 0.0, 0.0, 0.0 };
	bool mirrorPivot = false;   // take the offsets' sideways value the other way
	bool heightPivot = false;   // hang the model from its top: a quarter of its height, plus pivotAdd
	int size = 4, sizeY = 0;    // collision half-width, and depth if different
	double scale[3] = { 1.0, 1.0, 1.0 };
	double pitch = 0.0;
	double z = 0.0;
	bool tint = false;          // recolors with an allied creature
	bool tintIfSpecies = false; // only if the species does
	bool gear = false;          // keeps its own colors
	bool hidden = false;
	bool faceBody = false;      // starts with the body's facing
	bool hiddenWithBody = false;
	bool solidDither = false;   // does not fade in and out with distance
	double light = 0.0;         // extra brightness
	int count = 1;              // this many alike
	std::vector<int> unlessHead; // body models that go without this limb
	std::vector<std::pair<int, double>> values; // starting values of the limb's counters
};

// Where hats that are not armor sit on a head: offsets from the limbs.txt helmet (or, for the
// shaman's mask, mask) entry, by the kind of hat.
struct Headgear
{
	using Offsets = std::map<std::string, std::array<double, 3>>;
	Offsets offsets;
	std::vector<int> sprites; // head models that "alternate" applies to
	Offsets alternate;        // further changes for them; "helm" instead places armor helmets' height
};
// Names in "offsets" and "alternate".
constexpr const char* headgearNames[] = { "phrygian", "hood", "hood_black", "hood_purple", "hood_punisher",
	"wizard", "fez", "shaman", "helm" };
bool readHeadgear(const rapidjson::Value& value, Headgear& headgear, std::string& error);

// How something held is placed, on top of the arm holding it. Which entries apply when is up to
// the code; a species' numbers are "held" in its body record, over those in bodies/default.json.
struct HeldAdjust
{
	double move[3] = { 0.0, 0.0, 0.0 };  // sideways, forward, down
	double focal[3] = { 0.0, 0.0, 0.0 };
	double turn = 0.0, roll = 0.0, tilt = 0.0; // radians
	double scale[3] = { 0.0, 0.0, 0.0 }; // 0 leaves it
	int focalLimb = -1, moveLimb = -1;   // limbs.txt entries to use for the pivot, or to move by
	bool armPitch = false;
	std::vector<int> heads;              // only for these head models, if given
};
using Held = std::map<std::string, HeldAdjust>;
constexpr const char* heldNames[] = {
	"base", "shield_item", "other", "lantern", "torch_flame", "lantern_flame", "quiver", "quiver_monster",
	"spellbook", "spellbook_head", "foci_hand", "foci_hand_other", "defend_shield", "defend_light", "defend_flame", "lower_arm",
	"duck", "duck_ready", "pan", "pan_defend", "silver_shield", "instrument", "horn", "drum",
	"foci", "foci_cast", "foci_spark", "tinkering_kit", "tinkering_kit_defend", "tinkering_kit_ready", "quiver_worn",
	"weapon_chop_limb", "weapon_chop_raised", "weapon_chop_through", "weapon_chop_rest", "weapon_bent_follow", "weapon_windup_roll",
	"weapon_player_pivot", "weapon_potion", "weapon_boomerang", "weapon_whip", "weapon_gyrobot", "weapon_bomb",
	"weapon_crossbow", "weapon_shortbow", "weapon_longbow", "weapon_longbow_long", "weapon_compound", "weapon_default",
	"weapon_head", "weapon_bent", "weapon_bent_player", "weapon_bent_potion", "weapon_bent_boomerang", "weapon_bent_whip",
	"weapon_bent_whip_out", "weapon_bent_gyrobot", "weapon_bent_bomb", "weapon_bent_flail", "weapon_bolas", "weapon_ball",
	"weapon_dart", "weapon_plumbata", "weapon_shillelagh", "weapon_greatsword", "weapon_falshion", "weapon_silver_polearm",
	"weapon_spark" };
bool readHeld(const rapidjson::Value& value, Held& held, std::string& error);

bool readLimbs(const rapidjson::Value& value, std::vector<LimbSpec>& limbs, std::string& error);

// Adds or replaces the parts described by an object of part name to steps.
bool readMounts(const rapidjson::Value& value, Mounts& mounts, std::string& error);
}
