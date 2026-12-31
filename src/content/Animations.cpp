#include "../main.hpp"
#include "../game.hpp"
#include "../net.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../magic/magic.hpp"
#include "../player.hpp"
#include "Animations.hpp"
#include "AnimationData.hpp"
#include "ContentManager.hpp"
#include "Enemies.hpp"
#include "BuiltinAnimations.inc"

namespace Overhaul
{
namespace Animations
{
namespace
{
const Poses& builtins()
{
	static const Poses loaded = []
	{
		Poses result;
		for ( const auto& file : builtinAnimations )
		{
			rapidjson::Document doc;
			doc.Parse(file.second);
			std::string error;
			if ( doc.HasParseError() || !doc.IsObject() || !doc.HasMember("poses")
				|| !readPoses(doc["poses"], result, error) )
			{
				printlog("[Content] built-in animation %s is invalid: %s", file.first, error.c_str());
			}
		}
		return result;
	}();
	return loaded;
}

int poseNumber(const std::string& name)
{
	// In the order of poseNames.
	static const int numbers[] = { MONSTER_POSE_MELEE_WINDUP1, 1, MONSTER_POSE_MELEE_WINDUP2, 2,
		MONSTER_POSE_MELEE_WINDUP3, 3, MONSTER_POSE_RANGED_WINDUP1, MONSTER_POSE_RANGED_SHOOT1,
		MONSTER_POSE_RANGED_WINDUP2, MONSTER_POSE_RANGED_SHOOT2, MONSTER_POSE_MAGIC_WINDUP1,
		MONSTER_POSE_MAGIC_WINDUP2, MONSTER_POSE_FLAIL_SWING_WINDUP, MONSTER_POSE_FLAIL_SWING,
		MONSTER_POSE_FLAIL_SWING_RETURN };
	static_assert(sizeof(numbers) / sizeof(numbers[0]) == sizeof(poseNames) / sizeof(poseNames[0]),
		"one number per pose name");
	for ( size_t i = 0; i < sizeof(numbers) / sizeof(numbers[0]); ++i )
	{
		if ( name == poseNames[i] ) { return numbers[i]; }
	}
	return 0;
}

// The most specific description of the pose this monster is in.
const Pose* find(const Entity& monster, int number)
{
	const char* name = nullptr;
	for ( const char* candidate : poseNames )
	{
		if ( poseNumber(candidate) == number ) { name = candidate; break; }
	}
	if ( !name ) { return nullptr; }
	if ( const EnemyDefinition* enemy = Enemies::of(monster.getUID()) )
	{
		const auto pose = enemy->poses.find(name);
		if ( pose != enemy->poses.end() ) { return &pose->second; }
	}
	const auto content = package().poses.find(name);
	if ( content != package().poses.end() ) { return &content->second; }
	const auto pose = builtins().find(name);
	return pose == builtins().end() ? nullptr : &pose->second;
}

// What follows the gesture that starts a spell depends on who is casting it.
void castFollowup(Entity& monster)
{
	const Stat* stats = monster.getStats();
	const int state = monster.monsterSpecialState;
	int pose = 1;
	if ( stats && stats->type == SHADOW )
	{
		pose = MONSTER_POSE_MAGIC_CAST1;
	}
	else if ( stats && ((stats->type == DRYAD && state >= MONSTER_D_SPECIAL_CAST1 && state <= MONSTER_D_SPECIAL_CAST3)
		|| (stats->type == MYCONID && state >= MONSTER_M_SPECIAL_CAST1 && state <= MONSTER_M_SPECIAL_CAST3)
		|| (stats->type == GREMLIN && state == MONSTER_G_SPECIAL_CAST1)) )
	{
		pose = MONSTER_POSE_MAGIC_WINDUP3;
	}
	monster.attack(pose, 0, nullptr);
}

bool move(Entity& monster, Entity& arm, const Entity& leg, const Move& move, const Cast& cast)
{
	const double rate = move.castRate ? move.rate * cast.rate
		: move.level ? (arm.pitch > PI || arm.pitch < 0 ? move.rate : -move.rate) : move.rate;
	double to = move.to.value;
	switch ( move.to.source )
	{
		case Angle::FIXED: break;
		case Angle::CAST_PITCH_START: to = cast.pitchStart; break;
		case Angle::CAST_PITCH_END: to = cast.pitchEnd; break;
		case Angle::CAST_YAW_START: to = cast.rate ? normaliseAngle2PI(monster.yaw + cast.yaw) : 0.0; break;
		case Angle::CAST_YAW_END: to = cast.rate ? normaliseAngle2PI(monster.yaw - cast.yaw) : 0.0; break;
	}
	if ( move.channel == Channel::WEAPON_YAW )
	{
		return limbAnimateToLimit(&monster, ANIMATE_WEAPON_YAW, rate, to, move.shake > 0, move.shake) != 0;
	}
	const int axis = move.channel == Channel::PITCH ? ANIMATE_PITCH
		: move.channel == Channel::YAW ? ANIMATE_YAW : ANIMATE_ROLL;
	if ( limbAnimateToLimit(&arm, axis, rate, to, move.shake > 0, move.shake) ) { return true; }
	return move.orNearLeg && limbAngleWithinRange(arm.pitch, rate, leg.pitch);
}

// The attack is over: the arm falls back into step.
void finish(Entity& monster, Entity& arm, const Entity& leg, const Pose& pose)
{
	arm.skill[0] = leg.skill[0];
	if ( pose.resetStep ) { arm.skill[1] = 0; }
	monster.monsterWeaponYaw = 0;
	if ( !pose.keepPitch ) { arm.pitch = leg.pitch; }
	arm.roll = 0;
	monster.monsterArmbended = 0;
	monster.monsterAttack = 0;
	if ( pose.finishSound ) { playSoundEntityLocal(&monster, pose.finishSound, 16); }
}
}

void weaponArm(Entity& monster, Entity& arm, const Entity& leg)
{
	const int number = monster.monsterAttack;
	const Pose* const found = find(monster, number);
	if ( !found ) { return; }
	const Pose& pose = *found;

	const Cast* style = nullptr;
	const int animation = monster.monsterSpellAnimation;
	const auto cast = pose.casts.find(animation == MONSTER_SPELLCAST_SMALL_HUMANOID ? "small_humanoid"
		: animation == MONSTER_SPELLCAST_HUMANOID ? "humanoid" : "");
	if ( cast != pose.casts.end() ) { style = &cast->second; }

	if ( monster.monsterAttackTime <= pose.startWithin )
	{
		for ( const auto& value : pose.start )
		{
			if ( value.first == "pitch" ) { arm.pitch = value.second; }
			else if ( value.first == "roll" ) { arm.roll = value.second; }
			else if ( value.first == "weapon_yaw" ) { monster.monsterWeaponYaw = value.second; }
			else if ( value.first == "armbent" ) { monster.monsterArmbended = value.second != 0; }
		}
		if ( pose.startArmToBody ) { arm.yaw = monster.yaw; }
		if ( !pose.keepPhase ) { arm.skill[1] = 0; }
		if ( pose.startResetShake ) { arm.monsterAnimationLimbDirection = ANIMATE_DIR_NONE; }
		if ( pose.particles ) { createParticleDot(&monster); }
		if ( pose.sound ) { playSoundEntityLocal(&monster, pose.sound, 32); }
		if ( style && style->hasStartYaw ) { arm.yaw = monster.yaw + style->startYaw; }
	}
	if ( pose.countTicks ) { ++monster.monsterAttackTime; }
	if ( pose.spin ) { ++arm.skill[1]; }
	if ( pose.hasBendPast && arm.pitch >= pose.bendPast ) { monster.monsterArmbended = 1; }

	const bool host = multiplayer != CLIENT;
	if ( !pose.phases.empty() )
	{
		const int last = static_cast<int>(pose.phases.size()) - 1;
		const int index = std::max(0, std::min<int>(arm.skill[1], last));
		const Phase& phase = pose.phases[index];
		const Cast none;
		bool there = true;
		for ( const Move& step : phase.moves )
		{
			if ( phase.inOrder && !there && !step.ignore ) { continue; }
			const bool reached = move(monster, arm, leg, step, style ? *style : none);
			if ( !step.ignore ) { there = there && reached; }
		}
		if ( there && !phase.then.empty() && monster.monsterAttackTime >= phase.minTicks )
		{
			if ( phase.resetShake ) { arm.monsterAnimationLimbDirection = ANIMATE_DIR_NONE; }
			if ( phase.then == "next" ) { arm.skill[1] = index + 1; }
			else if ( phase.then == "restart" ) { arm.skill[1] = 0; }
			else if ( phase.then == "finish" ) { finish(monster, arm, leg, pose); }
			else if ( host && phase.then == "cast" ) { castFollowup(monster); }
			else if ( host )
			{
				monster.monsterAttackTime = 0;
				monster.attack(poseNumber(phase.then), 0, nullptr);
			}
		}
	}
	if ( !host ) { return; }

	if ( !pose.windupPose.empty()
		&& monster.monsterAttackTime >= pose.windups * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
	{
		monster.attack(poseNumber(pose.windupPose), 0, nullptr);
	}
	else if ( !pose.endPose.empty() && monster.monsterAttackTime >= pose.endTicks )
	{
		monster.attack(poseNumber(pose.endPose), 0, nullptr);
	}
	else if ( pose.repeatTicks && monster.monsterAttackTime % pose.repeatTicks == 0 )
	{
		monster.attack(number, 0, nullptr);
	}
}
}
}
