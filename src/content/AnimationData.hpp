#pragma once
#include <rapidjson/document.h>
#include <map>
#include <string>
#include <vector>

// Attack motions as data: what a humanoid's weapon arm does in each attack pose.
// Kept free of game headers so the loader and its tests can read it.
namespace Overhaul
{
// The poses a definition may describe.
constexpr const char* poseNames[] = { "melee_windup1", "melee1", "melee_windup2", "melee2",
	"melee_windup3", "melee3", "ranged_windup1", "ranged_shoot1", "ranged_windup2", "ranged_shoot2",
	"magic_windup1", "magic_windup2", "flail_windup", "flail_swing", "flail_return" };

enum class Channel { PITCH, YAW, ROLL, WEAPON_YAW }; // WEAPON_YAW turns the held item around the body

// An angle, fixed or taken from the pose's cast style. Fixed angles are stored in radians.
struct Angle
{
	enum Source { FIXED, CAST_PITCH_START, CAST_PITCH_END, CAST_YAW_START, CAST_YAW_END };
	Source source = FIXED;
	double value = 0.0;
};

struct Move
{
	Channel channel = Channel::PITCH;
	double rate = 0.0;      // radians per tick
	bool castRate = false;  // take the rate from the cast style, with this sign
	Angle to;
	double shake = 0.0;     // jitter once there
	bool level = false;     // approach from whichever side the arm is on
	bool orNearLeg = false; // also counts as there when level with the leg
	bool ignore = false;    // does not decide when the phase is over
};

struct Phase
{
	std::vector<Move> moves;
	bool inOrder = true;    // each move waits for the ones before it
	int minTicks = 0;       // the phase also lasts at least this long
	bool resetShake = false;
	// "", "next", "restart", "finish", "cast" (the species' follow-up), or a pose name
	std::string then;
};

struct Cast
{
	double rate = 0.0, pitchStart = 0.0, pitchEnd = 0.0, yaw = 0.0, startYaw = 0.0;
	bool hasStartYaw = false;
};

struct Pose
{
	// When the pose begins, while the attack is at most startWithin ticks old.
	int startWithin = 0;
	std::map<std::string, double> start; // pitch, roll, weapon_yaw in radians; armbent 0 or 1
	bool startArmToBody = false, keepPhase = false, startResetShake = false, particles = false;
	int sound = 0;
	// Each tick.
	bool countTicks = false, spin = false;
	bool hasBendPast = false;
	double bendPast = 0.0;
	std::vector<Phase> phases;
	// Timers, run by the host.
	double windups = 0.0;      // after this many windup durations,
	std::string windupPose;    // switch to this pose
	int repeatTicks = 0;       // attack with this pose again this often
	int endTicks = 0;          // until this long, then
	std::string endPose;       // switch to this one
	// When a phase finishes the attack.
	bool keepPitch = false, resetStep = false;
	int finishSound = 0;
	std::map<std::string, Cast> casts; // by "small_humanoid" or "humanoid"
};

using Poses = std::map<std::string, Pose>;

// Adds or replaces the poses described by an object of name to pose.
bool readPoses(const rapidjson::Value& value, Poses& poses, std::string& error);
}
