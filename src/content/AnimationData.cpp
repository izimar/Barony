#include "AnimationData.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace Overhaul
{
namespace
{
constexpr double pi = 3.14159265358979323846;

// Angles are written in half turns: 1 is 180 degrees.
bool angle(const rapidjson::Value& value, double& out)
{
	if ( !value.IsNumber() || std::fabs(value.GetDouble()) > 4.0 ) { return false; }
	out = value.GetDouble() * pi;
	return true;
}

bool number(const rapidjson::Value& value, double low, double high, double& out)
{
	if ( !value.IsNumber() || value.GetDouble() < low || value.GetDouble() > high ) { return false; }
	out = value.GetDouble();
	return true;
}

bool count(const rapidjson::Value& value, int& out)
{
	if ( !value.IsInt() || value.GetInt() < 0 || value.GetInt() > 100000 ) { return false; }
	out = value.GetInt();
	return true;
}

bool flag(const rapidjson::Value& value, bool& out)
{
	if ( !value.IsBool() ) { return false; }
	out = value.GetBool();
	return true;
}

bool poseName(const std::string& name)
{
	return std::find(std::begin(poseNames), std::end(poseNames), name) != std::end(poseNames);
}

bool pose(const rapidjson::Value& value, std::string& out)
{
	if ( !value.IsString() || !poseName(value.GetString()) ) { return false; }
	out = value.GetString();
	return true;
}

bool readMove(const rapidjson::Value& value, Move& move)
{
	if ( !value.IsObject() || !value.HasMember("channel") || !value.HasMember("rate") || !value.HasMember("to") )
	{
		return false;
	}
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& field = member->value;
		bool ok = false;
		if ( key == "channel" && field.IsString() )
		{
			const std::string name = field.GetString();
			ok = name == "pitch" || name == "yaw" || name == "roll" || name == "weapon_yaw";
			move.channel = name == "pitch" ? Channel::PITCH : name == "yaw" ? Channel::YAW
				: name == "roll" ? Channel::ROLL : Channel::WEAPON_YAW;
		}
		else if ( key == "rate" && field.IsString() )
		{
			move.castRate = true;
			const std::string name = field.GetString();
			ok = name == "cast" || name == "-cast";
			move.rate = name == "-cast" ? -1.0 : 1.0;
		}
		else if ( key == "rate" ) { ok = number(field, -3.0, 3.0, move.rate); }
		else if ( key == "to" && field.IsString() )
		{
			const std::string name = field.GetString();
			move.to.source = name == "cast_pitch_start" ? Angle::CAST_PITCH_START
				: name == "cast_pitch_end" ? Angle::CAST_PITCH_END
				: name == "cast_yaw_start" ? Angle::CAST_YAW_START
				: name == "cast_yaw_end" ? Angle::CAST_YAW_END : Angle::FIXED;
			ok = move.to.source != Angle::FIXED;
		}
		else if ( key == "to" ) { ok = angle(field, move.to.value); }
		else if ( key == "shake" ) { ok = number(field, 0.0, 1.0, move.shake); }
		else if ( key == "level" ) { ok = flag(field, move.level); }
		else if ( key == "or_near_leg" ) { ok = flag(field, move.orNearLeg); }
		else if ( key == "ignore" ) { ok = flag(field, move.ignore); }
		if ( !ok ) { return false; }
	}
	return true;
}

bool readPhase(const rapidjson::Value& value, Phase& phase)
{
	if ( !value.IsObject() ) { return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& field = member->value;
		bool ok = false;
		if ( key == "moves" && field.IsArray() && field.Size() <= 8 )
		{
			ok = true;
			for ( rapidjson::SizeType i = 0; ok && i < field.Size(); ++i )
			{
				phase.moves.emplace_back();
				ok = readMove(field[i], phase.moves.back());
			}
		}
		else if ( key == "in_order" ) { ok = flag(field, phase.inOrder); }
		else if ( key == "min_ticks" ) { ok = count(field, phase.minTicks); }
		else if ( key == "reset_shake" ) { ok = flag(field, phase.resetShake); }
		else if ( key == "then" && field.IsString() )
		{
			phase.then = field.GetString();
			ok = phase.then == "next" || phase.then == "restart" || phase.then == "finish"
				|| phase.then == "cast" || poseName(phase.then);
		}
		if ( !ok ) { return false; }
	}
	return true;
}

bool readStart(const rapidjson::Value& value, Pose& out)
{
	if ( !value.IsObject() ) { return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& field = member->value;
		bool ok = false;
		if ( key == "pitch" || key == "roll" || key == "weapon_yaw" ) { ok = angle(field, out.start[key]); }
		else if ( key == "armbent" )
		{
			bool bent = false;
			ok = flag(field, bent);
			out.start[key] = bent ? 1.0 : 0.0;
		}
		else if ( key == "arm_to_body" ) { ok = flag(field, out.startArmToBody); }
		else if ( key == "keep_phase" ) { ok = flag(field, out.keepPhase); }
		else if ( key == "reset_shake" ) { ok = flag(field, out.startResetShake); }
		else if ( key == "particles" ) { ok = flag(field, out.particles); }
		else if ( key == "sound" ) { ok = count(field, out.sound); }
		else if ( key == "within" ) { ok = count(field, out.startWithin); }
		if ( !ok ) { return false; }
	}
	return true;
}

bool readCast(const rapidjson::Value& value, Cast& cast)
{
	if ( !value.IsObject() ) { return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& field = member->value;
		bool ok = false;
		if ( key == "rate" ) { ok = number(field, 0.0, 3.0, cast.rate); }
		else if ( key == "pitch_start" ) { ok = angle(field, cast.pitchStart); }
		else if ( key == "pitch_end" ) { ok = angle(field, cast.pitchEnd); }
		else if ( key == "yaw" ) { ok = angle(field, cast.yaw); }
		else if ( key == "start_yaw" ) { ok = angle(field, cast.startYaw); cast.hasStartYaw = true; }
		if ( !ok ) { return false; }
	}
	return true;
}

bool readPose(const rapidjson::Value& value, Pose& out)
{
	if ( !value.IsObject() ) { return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& field = member->value;
		bool ok = false;
		if ( key == "start" ) { ok = readStart(field, out); }
		else if ( key == "count_ticks" ) { ok = flag(field, out.countTicks); }
		else if ( key == "spin" ) { ok = flag(field, out.spin); }
		else if ( key == "bend_past" ) { ok = angle(field, out.bendPast); out.hasBendPast = true; }
		else if ( key == "phases" && field.IsArray() && field.Size() <= 8 )
		{
			ok = true;
			for ( rapidjson::SizeType i = 0; ok && i < field.Size(); ++i )
			{
				out.phases.emplace_back();
				ok = readPhase(field[i], out.phases.back());
			}
		}
		else if ( key == "windup" && field.IsObject() && field.MemberCount() == 2 && field.HasMember("durations")
			&& field.HasMember("pose") )
		{
			ok = number(field["durations"], 0.0, 100.0, out.windups) && pose(field["pose"], out.windupPose);
		}
		else if ( key == "repeat_ticks" ) { ok = count(field, out.repeatTicks); }
		else if ( key == "end" && field.IsObject() && field.MemberCount() == 2 && field.HasMember("ticks")
			&& field.HasMember("pose") )
		{
			ok = count(field["ticks"], out.endTicks) && pose(field["pose"], out.endPose);
		}
		else if ( key == "keep_pitch" ) { ok = flag(field, out.keepPitch); }
		else if ( key == "reset_step" ) { ok = flag(field, out.resetStep); }
		else if ( key == "finish_sound" ) { ok = count(field, out.finishSound); }
		else if ( key == "casts" && field.IsObject() )
		{
			ok = true;
			for ( auto cast = field.MemberBegin(); ok && cast != field.MemberEnd(); ++cast )
			{
				const std::string name = cast->name.GetString();
				ok = (name == "small_humanoid" || name == "humanoid") && readCast(cast->value, out.casts[name]);
			}
		}
		if ( !ok ) { return false; }
	}
	return true;
}
}

bool readPoses(const rapidjson::Value& value, Poses& poses, std::string& error)
{
	if ( !value.IsObject() ) { error = "poses must be an object"; return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string name = member->name.GetString();
		Pose result;
		if ( !poseName(name) || !readPose(member->value, result) ) { error = "invalid pose " + name; return false; }
		poses[name] = std::move(result);
	}
	return true;
}
}
