#pragma once
#include <rapidjson/document.h>
#include <string>
#include <utility>
#include <vector>

// The limbs of a creature that is not dressed like a humanoid, as data: per limb, in order, the
// steps that move and place it each tick. Free of game headers so the loader and its tests can
// read it.
namespace Overhaul
{
enum class RigChannel { PITCH, ROLL, YAW, X, Z, PHASE, STAGE, OVERSHOOT, WEAPON_YAW, ARMBENT, ATTACK, BODY_OVERSHOOT, Z_AT_MOST, FOCAL_X, FOCAL_Y, FOCAL_Z, ATTACK_TIME, TILT, MODEL };

struct RigCondition
{
	enum Kind { ALL, ANY, NOT, HOST, ASLEEP, ATTACK, ATTACK_TIME, WINDUP, BODY_Z, PITCH, DIST, PHASE, STAGE, OVERSHOOTING, BODY_OVERSHOOT, LIFTED, ATTACK_FROM, AGE, ON_TICK, HAS_SPRITE, ROLL, STATE, WEAPON_YAW, ARMBENT, ARACHNOPHOBIA, AGE_EVERY, DIST_FROM };
	Kind kind = ALL;
	std::vector<RigCondition> of; // ALL, ANY, NOT
	std::vector<int> values;      // ATTACK: poses as positions in rigPoseNames, -1 for any attack, 0 for none
	double low = 0.0, high = 0.0; // inclusive, except DIST which is above low
	bool strict = false;          // PITCH: excluding the ends
	int limb = -1;                // PITCH: of this limb instead
};

// The attack poses a rig may name; position 0 is "none".
constexpr const char* rigPoseNames[] = { "none", "melee_windup1", "melee1", "melee_windup2", "melee2",
	"melee_windup3", "melee3", "golem_smash",
	"magic_windup2", "cockatrice_double", "attack4", "attack5", "attack6", "magic_windup1" };

struct RigValue
{
	RigChannel channel = RigChannel::PITCH;
	double value = 0.0; // angles in radians
};

// The legs' and arms' walk cycle: swing between two angles while moving, settle when still.
struct RigSwing
{
	double limit = 0.0;     // radians either way
	double speed = 0.0;     // radians per unit of distance walked
	bool steady = false;    // swings at speed radians a tick, moving or not
	double scale = 1.0;     // slows both the swing and the settling
	int lead = -1;          // limb whose phase this one opposes, -1 to keep its own
	bool mark = false;      // with a lead: record the phase on this limb as it turns
	int sound = 0, volume = 128;
	bool soundEveryTick = false; // at the ends of the swing, not just as it turns; heard everywhere
	double soundSpeed = 0.0;     // only when walking faster than this
};

// Approaches an angle, then optionally springs back to another.
struct RigAnimate
{
	RigChannel channel = RigChannel::PITCH;
	double rate = 0.0, to = 0.0;     // radians
	double shake = 0.0;
	bool overshoot = false;
	double backRate = 0.0, backTo = 0.0;
	bool body = false; // moves the body rather than the limb
};

struct RigStep
{
	enum Kind { IF, SET, ADD, MOVE, MOVE_BY_PIVOT, PIVOT, TWIST, SHARE_YAW, SWING, ANIMATE, FOLLOW, MATCH,
		ATTACK, BODY_FRAMES, FACE_BODY, APPROACH, WATCH_PLAYER, DO, COPY_PITCH, LIFT_Z, SETTLE_HOVER, STUN, WEAPON_TURN, CYCLE, FLAP, PLAY_SOUND, PARTICLES, PARALYZE, UNPARALYZE, TICK,
		BOB, ADD_BOB, ATTACH, TILT_BY_LIFT, PITCH_BODY, ROLL_WITH_BODY, KEEP_Z };
	Kind kind = IF;
	RigCondition condition;
	std::vector<RigStep> then, otherwise; // ANIMATE: then runs once it arrives
	std::vector<RigValue> values;         // SET, ADD
	std::vector<int> limbs;               // SHARE_YAW, FOLLOW, MATCH: limb positions
	double value[3] = { 0.0, 0.0, 0.0 };  // MOVE, FOLLOW (pitch and roll factors), TWIST, BOB (rate, top), TILT_BY_LIFT
	int number = 0, extra = 0;            // PIVOT, ATTACK, SOUND (0 is the spotting sound), PARALYZE, STUN
	RigSwing swing;
	bool keepsClock = false;   // ATTACK: the attack clock is as it was afterwards
	bool fromBody = false;     // APPROACH: the target is relative to the body's facing
	bool everywhere = false;   // SOUND: heard wherever the listener is
	RigAnimate animate;
};

struct Rig
{
	double standZ = 0.0, asleepZ = 0.0, minZ = 0.0, shift = 0.0;
	double asleepPitch = 0.0;  // with hasAsleepPitch: the body's tilt asleep, level otherwise
	bool hasAsleepPitch = false;
	bool flies = false;        // is always levitating
	bool hasStandZ = false, hasAsleepZ = false, hasMinZ = false;
	int hidden = 0;            // how many limbs vanish with an invisible body
	bool clockRuns = false;    // the attack clock runs during every attack
	struct Part { std::string name; std::vector<RigStep> steps; bool keepsYaw = false; };
	std::vector<Part> parts;   // in the order the limbs were created; none for a body of one model,
	                           // whose "body" steps are then all there is
	std::vector<RigStep> body; // run before the first limb
	bool syncLimbs = false;    // the server resends each limb's model and visibility now and then
	bool noClock = false;      // the attack clock is only moved by steps
	std::vector<std::pair<std::string, std::vector<RigStep>>> groups; // steps several limbs share, run by "do"
};

bool readRig(const rapidjson::Value& value, Rig& rig, std::string& error);
}
