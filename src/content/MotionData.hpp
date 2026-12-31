#pragma once
#include <rapidjson/document.h>
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

// How a humanoid's limbs move and what they show each tick, as data.
// Free of game headers so the loader and its tests can read it.
namespace Overhaul
{
// A limb's own model, which may depend on the head model or on the character's appearance.
struct LimbModel
{
	int number = 0;                              // 0 for none
	std::vector<std::pair<int, int>> byHead;     // head model to limb model
	std::vector<std::pair<int, int>> appearance; // male and female, one pair per group of six
	// Models for a creature whose attribute holds some text. Only the host knows attributes.
	std::string trait;
	std::vector<std::pair<std::string, int>> byTrait;
};

// When an arm with nothing in its hand hangs straight.
enum class Relax
{
	WAITING,       // hand empty and the creature is waiting
	NOT_ATTACKING, // hand empty and the creature is not in its attack state
	NO_ATTACK,     // hand empty and no attack motion is playing
	EMPTY          // hand empty
};

struct MotionPart
{
	LimbModel model;
	LimbModel bent;     // arms: the model while bent. Without one it is the straight model + 2.
	int bentAdds = 0;   // arms: bending adds this to a model in clientDefaults, instead of bent
	bool wears = false; // shows the breastplate (torso), boots (legs) or gloves (arms)
	bool everywhere = false; // clients set the model too, rather than waiting for the host
	double scale = 0.0;      // torso: its size, 0 to leave it
	double armoredWidth = 0.0; // torso: its width and depth under a breastplate, 0 to leave them
	double armoredDepth = 0.0; // torso: just the depth
	// A client keeps the last model the host sent, unless it is one of these.
	std::vector<int> clientDefaults;
	// Arms.
	Relax relax = Relax::WAITING;
	double bend[3] = { 0.0, 0.0, 0.0 };    // added to the pivot while bent
	double relaxed[3] = { 0.0, 0.0, 0.0 }; // and while straight
	bool hasRelaxedBare = false;           // a bare arm, showing one of clientDefaults, rests elsewhere
	double relaxedBare[3] = { 0.0, 0.0, 0.0 };
	bool hasRoll = false, rollOnlyIdle = false;
	double roll = 0.0; // radians, while straight
};

struct Motion
{
	enum Level { LEVEL_IDLE, LEVEL_ALWAYS, LEVEL_NEVER }; // when the body stands level again

	double walkSpeed = 0.0, footstep = 0.4;
	double sleepZ = 0.0, sleepPitch = 0.0, standZ = 0.0, levitate = 0.0;
	Level level = LEVEL_IDLE;
	bool tiltsAsleep = false; // whether sleeping sets the pitch
	bool ringHidesBody = true; // else only the invisibility effect hides the body itself
	bool miscOffsets = true;   // apply the game's per-item pivot corrections to torso and arms
	bool resetsTorso = true;   // set the torso's size and pivot every tick
	bool shieldRaise = true;   // turn the shield arm out while defending
	bool cloakSway = true;     // the cloak's swing carries from tick to tick
	bool cloakMounted = true;  // and takes the body's cloak mount
	double cloakBack = 1.0;    // how far behind the body the cloak hangs
	int cloakPivot = -1;       // index into the species' limbs.txt offsets, -1 to leave it
	bool bodyPivot = false;    // set the body's own pivot every tick
	double bodyPivotAdd[3] = { 0.0, 0.0, 0.0 };
	std::vector<std::pair<int, std::array<double, 3>>> bodyPivotByHead; // further changes for head models
	double limbZ = 0.0;        // the humanoid limbs, down to the cloak, sit this much lower
	double armoredBack = 0.0;  // further back still, for a cloak over an armored torso
	bool legPivots = false;    // and the legs'
	bool steadySpecial = false; // the body's turning leaves the casting arm during a special windup too
	bool shortItems = false;   // the breastplate uses its model for short creatures
	bool glassesFit = true;    // glasses and monocles have their own place
	bool shamanFit = true;     // and the shaman mask is placed like a hat
	bool maskOffsets = true;   // as is a mask the item data places
	bool quiverByHead = false; // the head model picks the quiver's model
	bool quiverModel = true;   // a quiver on the back takes its worn model
	std::vector<std::pair<int, double>> sleepZByHead; // other asleep heights by head model
	std::vector<std::pair<int, double>> standZByHead; // and standing
	std::vector<int> shortItemHeads; // these heads wear the short creature's breastplate model
	double helmetScale = 0.0;  // 0 to leave the helmet the size its placement gives it
	double monocle[2] = { 0.0, 0.0 }; // forward and down, added to the glasses' place
	double maskSide = -2.0, glassesSide = -2.25; // how far the pivot moves for masks and glasses
	MotionPart torso, rightLeg, leftLeg, rightArm, leftArm;
};

bool readMotion(const rapidjson::Value& value, Motion& motion, std::string& error);
// A body record's "models": models its creature's own code asks for by name.
using Models = std::map<std::string, LimbModel>;
bool readModels(const rapidjson::Value& value, Models& models, std::string& error);
}
