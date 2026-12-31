#include "RigData.hpp"
#include <cmath>
#include <utility>

namespace Overhaul
{
namespace
{
constexpr double pi = 3.14159265358979323846;

struct Reader
{
	const Rig& rig;
	std::string& error;

	bool fail(const std::string& what) { if ( error.empty() ) { error = "rig: bad " + what; } return false; }

	static bool number(const rapidjson::Value& value, double limit, double& out)
	{
		if ( !value.IsNumber() || std::fabs(value.GetDouble()) > limit ) { return false; }
		out = value.GetDouble();
		return true;
	}

	static bool integer(const rapidjson::Value& value, int low, int high, int& out)
	{
		if ( !value.IsInt() || value.GetInt() < low || value.GetInt() > high ) { return false; }
		out = value.GetInt();
		return true;
	}

	bool limb(const rapidjson::Value& value, int& out) const
	{
		if ( !value.IsString() ) { return false; }
		for ( size_t i = 0; i < rig.parts.size(); ++i )
		{
			if ( rig.parts[i].name == value.GetString() ) { out = static_cast<int>(i); return true; }
		}
		return false;
	}

	static bool channel(const std::string& name, RigChannel& out)
	{
		static const std::pair<const char*, RigChannel> names[] = {
			{ "pitch", RigChannel::PITCH }, { "roll", RigChannel::ROLL }, { "yaw", RigChannel::YAW },
			{ "x", RigChannel::X }, { "z", RigChannel::Z }, { "phase", RigChannel::PHASE },
			{ "stage", RigChannel::STAGE }, { "overshoot", RigChannel::OVERSHOOT },
			{ "weapon_yaw", RigChannel::WEAPON_YAW }, { "armbent", RigChannel::ARMBENT },
			{ "attack", RigChannel::ATTACK }, { "body_overshoot", RigChannel::BODY_OVERSHOOT }, { "z_at_most", RigChannel::Z_AT_MOST }, { "focal_x", RigChannel::FOCAL_X },
			{ "focal_y", RigChannel::FOCAL_Y }, { "focal_z", RigChannel::FOCAL_Z },
			{ "attack_time", RigChannel::ATTACK_TIME }, { "tilt", RigChannel::TILT }, { "sprite", RigChannel::MODEL } };
		for ( const auto& entry : names )
		{
			if ( name == entry.first ) { out = entry.second; return true; }
		}
		return false;
	}

	static bool isAngle(RigChannel channel)
	{
		return channel == RigChannel::PITCH || channel == RigChannel::ROLL || channel == RigChannel::YAW
			|| channel == RigChannel::WEAPON_YAW || channel == RigChannel::TILT;
	}

	static int pose(const rapidjson::Value& value)
	{
		if ( !value.IsString() ) { return -2; }
		const std::string name = value.GetString();
		if ( name == "any" ) { return -1; }
		for ( int i = 0; i < static_cast<int>(sizeof(rigPoseNames) / sizeof(rigPoseNames[0])); ++i )
		{
			if ( name == rigPoseNames[i] ) { return i; }
		}
		return -2;
	}

	bool range(const rapidjson::Value& value, double limit, double scale, RigCondition& condition)
	{
		double out = 0.0;
		if ( !value.IsObject() || !value.MemberCount() ) { return false; }
		condition.low = -1e9;
		condition.high = 1e9;
		for ( const auto& member : value.GetObject() )
		{
			std::string key = member.name.GetString();
			if ( key == "of" && limb(member.value, condition.limb) ) { continue; }
			const bool radians = scale != 1.0 && key.size() > 8 && key.compare(key.size() - 8, 8, "_radians") == 0;
			if ( radians ) { key.erase(key.size() - 8); }
			if ( !number(member.value, radians ? 50 : limit, out) ) { return false; }
			const double factor = radians ? 1.0 : scale;
			if ( key == "above" ) { condition.low = out * factor; condition.strict = true; }
			else if ( key == "below" ) { condition.high = out * factor; condition.strict = true; }
			else if ( key == "min" ) { condition.low = out * factor; }
			else if ( key == "max" ) { condition.high = out * factor; }
			else if ( key == "is" ) { condition.low = condition.high = out * scale; }
			else { return false; }
		}
		return true;
	}

	bool condition(const rapidjson::Value& value, RigCondition& out, int depth)
	{
		if ( depth > 8 || !value.IsObject() || value.MemberCount() != 1 ) { return fail("condition"); }
		const std::string key = value.MemberBegin()->name.GetString();
		const rapidjson::Value& field = value.MemberBegin()->value;
		if ( key == "all" || key == "any" || key == "not" )
		{
			out.kind = key == "all" ? RigCondition::ALL : key == "any" ? RigCondition::ANY : RigCondition::NOT;
			if ( key == "not" )
			{
				out.of.emplace_back();
				return condition(field, out.of.back(), depth + 1);
			}
			if ( !field.IsArray() || field.Empty() || field.Size() > 16 ) { return fail(key); }
			for ( const auto& entry : field.GetArray() )
			{
				out.of.emplace_back();
				if ( !condition(entry, out.of.back(), depth + 1) ) { return false; }
			}
			return true;
		}
		if ( key == "arachnophobia" )
		{
			out.kind = RigCondition::ARACHNOPHOBIA;
			return (field.IsBool() && field.GetBool()) || fail(key);
		}
		if ( key == "lifted" )
		{
			out.kind = RigCondition::LIFTED;
			return (field.IsBool() && field.GetBool()) || fail(key);
		}
		if ( key == "host" || key == "asleep" || key == "overshooting" )
		{
			out.kind = key == "host" ? RigCondition::HOST
				: key == "asleep" ? RigCondition::ASLEEP : RigCondition::OVERSHOOTING;
			return (field.IsBool() && field.GetBool()) || fail(key);
		}
		if ( key == "attack" )
		{
			out.kind = RigCondition::ATTACK;
			if ( field.IsArray() && !field.Empty() && field.Size() <= 16 )
			{
				for ( const auto& entry : field.GetArray() ) { out.values.push_back(pose(entry)); }
			}
			else { out.values.push_back(pose(field)); }
			for ( int entry : out.values ) { if ( entry == -2 ) { return fail(key); } }
			return true;
		}
		bool ok = false;
		if ( key == "attack_time" ) { out.kind = RigCondition::ATTACK_TIME; ok = range(field, 100000, 1.0, out); }
		else if ( key == "body_overshoot" ) { int n = 0; out.kind = RigCondition::BODY_OVERSHOOT; ok = integer(field, 0, 2, n); out.low = n; }
		else if ( key == "attack_from" ) { out.kind = RigCondition::ATTACK_FROM; ok = number(field, 10000, out.low); }
		else if ( key == "age_below" ) { out.kind = RigCondition::AGE; ok = number(field, 1000000, out.low); }
		else if ( key == "roll" && field.IsObject() && field.MemberCount() == 1 )
		{
			out.kind = RigCondition::ROLL;
			out.low = -1000.0;
			out.high = 1000.0;
			const auto bound = field.MemberBegin();
			const std::string name = bound->name.GetString();
			const bool low = name == "min" || name == "min_radians";
			double& limit = low ? out.low : out.high;
			ok = (low || name == "max" || name == "max_radians") && number(bound->value, 50, limit);
			if ( name == "min" || name == "max" ) { limit *= pi; }
		}
		else if ( key == "state" ) { int n = 0; out.kind = RigCondition::STATE; ok = integer(field, 0, 1000, n); out.low = n; }
		else if ( key == "every" ) { int n = 0; out.kind = RigCondition::ON_TICK; ok = integer(field, 1, 1000, n); out.low = n; }
		else if ( key == "age_every" ) { int n = 0; out.kind = RigCondition::AGE_EVERY; ok = integer(field, 1, 1000, n); out.low = n; }
		else if ( key == "dist_from" ) { out.kind = RigCondition::DIST_FROM; ok = number(field, 100, out.low); }
		else if ( key == "sprite" ) { int n = 0; out.kind = RigCondition::HAS_SPRITE; ok = integer(field, 1, 1000000, n); out.low = n; }
		else if ( key == "weapon_yaw_above" ) { out.kind = RigCondition::WEAPON_YAW; ok = number(field, 16, out.low); out.low *= pi; }
		else if ( key == "armbent" && field.IsTrue() ) { out.kind = RigCondition::ARMBENT; ok = true; }
		else if ( key == "windup" ) { out.kind = RigCondition::WINDUP; ok = number(field, 100, out.low); }
		else if ( key == "pitch" ) { out.kind = RigCondition::PITCH; ok = range(field, 16, pi, out); }
		else if ( key == "dist_above" ) { out.kind = RigCondition::DIST; ok = number(field, 100, out.low); }
		else if ( key == "body_z" && field.IsArray() && field.Size() == 2 )
		{
			out.kind = RigCondition::BODY_Z;
			ok = number(field[0], 100, out.low) && number(field[1], 100, out.high);
		}
		else if ( key == "phase" || key == "stage" )
		{
			out.kind = key == "phase" ? RigCondition::PHASE : RigCondition::STAGE;
			int n = 0;
			ok = integer(field, 0, 100, n);
			out.low = n;
		}
		return ok || fail("condition " + key);
	}

	bool values(const rapidjson::Value& value, RigStep& step)
	{
		if ( !value.IsObject() || !value.MemberCount() ) { return false; }
		for ( const auto& member : value.GetObject() )
		{
			// Angles are in half turns unless the name ends in "_radians", for values like 0.1
			// that a fraction of pi cannot give exactly.
			RigValue entry;
			std::string name = member.name.GetString();
			const bool radians = name.size() > 8 && name.compare(name.size() - 8, 8, "_radians") == 0;
			if ( radians ) { name.erase(name.size() - 8); }
			if ( !channel(name.c_str(), entry.channel) || (radians && !isAngle(entry.channel))
				|| !number(member.value, 10000, entry.value) )
			{
				return false;
			}
			if ( isAngle(entry.channel) && !radians ) { entry.value *= pi; }
			step.values.push_back(entry);
		}
		return true;
	}

	bool swing(const rapidjson::Value& value, RigSwing& swing)
	{
		if ( !value.IsObject() ) { return false; }
		for ( const auto& member : value.GetObject() )
		{
			const std::string key = member.name.GetString();
			const rapidjson::Value& field = member.value;
			bool ok = false;
			if ( key == "limit" ) { ok = number(field, 2, swing.limit); swing.limit *= pi; }
			else if ( key == "speed" ) { ok = number(field, 10, swing.speed); }
			else if ( key == "scale" ) { ok = number(field, 10, swing.scale); }
			else if ( key == "lead" ) { ok = limb(field, swing.lead); }
			else if ( key == "mark" && field.IsBool() ) { ok = true; swing.mark = field.GetBool(); }
			else if ( key == "sound" ) { ok = integer(field, 1, 100000, swing.sound); }
			else if ( key == "volume" ) { ok = integer(field, 1, 255, swing.volume); }
			else if ( key == "sound_every_tick" && field.IsBool() ) { ok = true; swing.soundEveryTick = field.GetBool(); }
			else if ( key == "sound_speed" ) { ok = number(field, 10, swing.soundSpeed); }
			else if ( key == "steady" && field.IsBool() ) { ok = true; swing.steady = field.GetBool(); }
			if ( !ok ) { return false; }
		}
		return swing.limit > 0.0 && swing.speed > 0.0;
	}

	bool animate(const rapidjson::Value& value, RigAnimate& animate)
	{
		if ( !value.IsObject() ) { return false; }
		bool hasTo = false;
		for ( const auto& member : value.GetObject() )
		{
			const std::string key = member.name.GetString();
			const rapidjson::Value& field = member.value;
			bool ok = false;
			if ( key == "channel" && field.IsString() )
			{
				ok = channel(field.GetString(), animate.channel)
					&& (isAngle(animate.channel) || animate.channel == RigChannel::Z);
			}
			else if ( key == "rate" ) { ok = number(field, 10, animate.rate); }
			else if ( key == "to" ) { ok = hasTo = number(field, 16, animate.to); animate.to *= pi; }
			else if ( key == "to_radians" ) { ok = hasTo = number(field, 50, animate.to); }
			else if ( key == "shake" ) { ok = number(field, 10, animate.shake); }
			else if ( key == "back_rate" ) { ok = number(field, 10, animate.backRate); animate.overshoot = true; }
			else if ( key == "back_to" ) { ok = number(field, 16, animate.backTo); animate.backTo *= pi; }
			else if ( key == "back_to_radians" ) { ok = number(field, 50, animate.backTo); }
			else if ( key == "body" && field.IsBool() ) { ok = true; animate.body = field.GetBool(); }
			if ( !ok ) { return false; }
		}
		return hasTo && animate.rate != 0.0;
	}

	bool steps(const rapidjson::Value& value, std::vector<RigStep>& out, int depth)
	{
		if ( depth > 16 || !value.IsArray() || value.Size() > 64 ) { return fail("steps"); }
		for ( const auto& entry : value.GetArray() )
		{
			if ( !entry.IsObject() || !entry.MemberCount() ) { return fail("step"); }
			out.emplace_back();
			RigStep& step = out.back();
			const std::string key = entry.MemberBegin()->name.GetString();
			const rapidjson::Value& field = entry.MemberBegin()->value;
			unsigned members = 1;
			bool ok = false;
			if ( key == "if" )
			{
				step.kind = RigStep::IF;
				if ( !condition(field, step.condition, 0) ) { return false; }
				ok = entry.HasMember("then") || entry.HasMember("else");
			}
			else if ( key == "set" ) { step.kind = RigStep::SET; ok = values(field, step); }
			else if ( key == "add" ) { step.kind = RigStep::ADD; ok = values(field, step); }
			else if ( key == "move" && field.IsArray() && field.Size() == 3 )
			{
				step.kind = RigStep::MOVE;
				ok = number(field[0], 1000, step.value[0]) && number(field[1], 1000, step.value[1])
					&& number(field[2], 1000, step.value[2]);
			}
			else if ( key == "move_by_pivot" && field.IsObject() && field.MemberCount() == 3
				&& field.HasMember("pivot") && field.HasMember("side") && field.HasMember("down") )
			{
				step.kind = RigStep::MOVE_BY_PIVOT;
				ok = integer(field["pivot"], 0, 29, step.number) && number(field["side"], 10, step.value[1])
					&& number(field["down"], 1000, step.value[2]);
			}
			else if ( key == "pivot" ) { step.kind = RigStep::PIVOT; ok = integer(field, 0, 29, step.number); }
			else if ( key == "twist" ) { step.kind = RigStep::TWIST; ok = number(field, 10, step.value[0]); }
			else if ( key == "share_yaw" && field.IsArray() )
			{
				step.kind = RigStep::SHARE_YAW;
				ok = true;
				for ( const auto& name : field.GetArray() )
				{
					int index = 0;
					ok = ok && limb(name, index);
					step.limbs.push_back(index);
				}
			}
			else if ( key == "swing" ) { step.kind = RigStep::SWING; ok = swing(field, step.swing); }
			else if ( key == "animate" ) { step.kind = RigStep::ANIMATE; ok = animate(field, step.animate); }
			else if ( key == "follow" && field.IsObject() && field.HasMember("limb") )
			{
				step.kind = RigStep::FOLLOW;
				int index = 0;
				ok = field.MemberCount() == 3 && limb(field["limb"], index) && field.HasMember("pitch")
					&& field.HasMember("roll") && number(field["pitch"], 10, step.value[0])
					&& number(field["roll"], 10, step.value[1]);
				step.limbs.push_back(index);
			}
			else if ( key == "match" )
			{
				step.kind = RigStep::MATCH;
				int index = 0;
				ok = limb(field, index);
				step.limbs.push_back(index);
			}
			else if ( key == "attack" && field.IsObject() && field.HasMember("pose") )
			{
				step.kind = RigStep::ATTACK;
				step.number = pose(field["pose"]);
				step.keepsClock = field.HasMember("keeps_clock") && field["keeps_clock"].IsTrue();
				ok = step.number > 0 && (!field.HasMember("charge") || integer(field["charge"], 0, 1000, step.extra));
			}
			else if ( key == "sound" && field.IsObject() && field.HasMember("id") && field.HasMember("volume")
				&& (field.MemberCount() == 2 || (field.MemberCount() == 3 && field.HasMember("everywhere"))) )
			{
				step.kind = RigStep::PLAY_SOUND;
				step.everywhere = field.HasMember("everywhere") && field["everywhere"].IsTrue();
				const bool spot = field["id"].IsString() && std::string(field["id"].GetString()) == "spot";
				ok = (spot || integer(field["id"], 1, 100000, step.number)) && integer(field["volume"], 1, 255, step.extra);
			}
			else if ( key == "approach" && field.IsObject() && field.HasMember("channel") && field["channel"].IsString()
				&& field.HasMember("by") && field.HasMember("to") )
			{
				step.kind = RigStep::APPROACH;
				RigValue target;
				ok = channel(field["channel"].GetString(), target.channel) && isAngle(target.channel)
					&& number(field["by"], 10, step.value[0]) && number(field["to"], 16, target.value)
					&& (field.MemberCount() == 3 || (field.MemberCount() == 4 && field.HasMember("from_body")));
				target.value *= pi;
				step.values.push_back(target);
				step.fromBody = field.HasMember("from_body") && field["from_body"].IsTrue();
			}
			else if ( key == "watch_player" && field.IsObject() && field.MemberCount() == 2 && field.HasMember("ease")
				&& field.HasMember("range") )
			{
				step.kind = RigStep::WATCH_PLAYER;
				ok = number(field["ease"], 1000, step.value[0]) && step.value[0] >= 1 && number(field["range"], 1, step.value[1]);
				step.value[1] *= pi;
			}
			else if ( key == "do" && field.IsString() )
			{
				step.kind = RigStep::DO;
				for ( size_t i = 0; i < rig.groups.size(); ++i )
				{
					if ( rig.groups[i].first == field.GetString() ) { step.number = static_cast<int>(i); ok = true; }
				}
			}
			else if ( key == "body_frames" && field.IsArray() && field.Size() == 2 )
			{
				step.kind = RigStep::BODY_FRAMES;
				ok = integer(field[0], 1, 1000000, step.number) && integer(field[1], 1, 1000000, step.extra);
			}
			else if ( key == "face_body" && field.IsBool() ) { step.kind = RigStep::FACE_BODY; ok = true; }
			else if ( key == "copy_pitch" )
			{
				step.kind = RigStep::COPY_PITCH;
				int index = 0;
				ok = limb(field, index);
				step.limbs.push_back(index);
			}
			else if ( key == "lift_z" && field.IsBool() ) { step.kind = RigStep::LIFT_Z; ok = true; }
			else if ( key == "settle_hover" ) { step.kind = RigStep::SETTLE_HOVER; ok = number(field, 100, step.value[0]); }
			else if ( key == "stun" ) { step.kind = RigStep::STUN; ok = integer(field, 1, 1000, step.number); }
			else if ( key == "cycle" ) { step.kind = RigStep::CYCLE; ok = number(field, 6, step.value[0]); }
			else if ( key == "flap" ) { step.kind = RigStep::FLAP; ok = number(field, 2, step.value[0]); step.value[0] *= pi; }
			else if ( key == "weapon_turn" ) { step.kind = RigStep::WEAPON_TURN; ok = number(field, 10, step.value[0]); }
			else if ( key == "particles" && field.IsBool() ) { step.kind = RigStep::PARTICLES; ok = true; }
			else if ( key == "paralyze" ) { step.kind = RigStep::PARALYZE; ok = integer(field, 1, 1000, step.number); }
			else if ( key == "unparalyze" && field.IsBool() ) { step.kind = RigStep::UNPARALYZE; ok = true; }
			else if ( key == "tick" && field.IsBool() ) { step.kind = RigStep::TICK; ok = true; }
			else if ( key == "bob" && field.IsObject() && field.MemberCount() == 2 && field.HasMember("by") && field.HasMember("to") )
			{
				step.kind = RigStep::BOB;
				ok = number(field["by"], 10, step.value[0]) && step.value[0] > 0
					&& number(field["to"], 100, step.value[1]) && step.value[1] > 0;
			}
			else if ( key == "add_bob" && field.IsBool() ) { step.kind = RigStep::ADD_BOB; ok = true; }
			else if ( key == "attach" )
			{
				step.kind = RigStep::ATTACH;
				int index = 0;
				ok = limb(field, index);
				step.limbs.push_back(index);
			}
			else if ( key == "tilt_by_lift" && field.IsObject() && field.MemberCount() == 2 && field.HasMember("limb")
				&& field.HasMember("factor") )
			{
				step.kind = RigStep::TILT_BY_LIFT;
				int index = 0;
				ok = limb(field["limb"], index) && number(field["factor"], 10, step.value[0]);
				step.value[0] *= pi;
				step.limbs.push_back(index);
			}
			else if ( key == "keep_z" && field.IsBool() ) { step.kind = RigStep::KEEP_Z; ok = true; }
			else if ( key == "pitch_body" && field.IsBool() ) { step.kind = RigStep::PITCH_BODY; ok = true; }
			else if ( key == "roll_with_body" && field.IsBool() ) { step.kind = RigStep::ROLL_WITH_BODY; ok = true; }
			if ( entry.HasMember("then") && (key == "if" || key == "animate" || key == "approach") )
			{
				++members;
				if ( !steps(entry["then"], step.then, depth + 1) ) { return false; }
			}
			if ( entry.HasMember("else") && (key == "if" || key == "watch_player") )
			{
				++members;
				if ( !steps(entry["else"], step.otherwise, depth + 1) ) { return false; }
			}
			if ( !ok || entry.MemberCount() != members ) { return fail("step " + key); }
		}
		return true;
	}
};
}

bool readRig(const rapidjson::Value& value, Rig& rig, std::string& error)
{
	rig = Rig();
	Reader reader{ rig, error };
	if ( !value.IsObject() || !value.HasMember("parts") || !value["parts"].IsArray()
		|| (value["parts"].Empty() && !value.HasMember("body")) || value["parts"].Size() > 32 )
	{
		return reader.fail("parts");
	}
	// Names first: steps refer to limbs by them.
	for ( const auto& part : value["parts"].GetArray() )
	{
		const bool keepsYaw = part.IsObject() && part.HasMember("keeps_yaw") && part["keeps_yaw"].IsTrue();
		if ( !part.IsObject() || part.MemberCount() != 2u + keepsYaw || !part.HasMember("name") || !part["name"].IsString()
			|| !part.HasMember("steps") )
		{
			return reader.fail("part");
		}
		rig.parts.push_back({ part["name"].GetString(), {}, keepsYaw });
	}
	// Shared groups before the parts that run them. A group may run only those named before it.
	if ( value.HasMember("groups") )
	{
		const rapidjson::Value& groups = value["groups"];
		if ( !groups.IsObject() || groups.MemberCount() > 16 ) { return reader.fail("groups"); }
		for ( const auto& group : groups.GetObject() )
		{
			std::vector<RigStep> steps;
			if ( !reader.steps(group.value, steps, 0) ) { return false; }
			rig.groups.emplace_back(group.name.GetString(), std::move(steps));
		}
	}
	for ( rapidjson::SizeType i = 0; i < value["parts"].Size(); ++i )
	{
		if ( !reader.steps(value["parts"][i]["steps"], rig.parts[i].steps, 0) ) { return false; }
	}
	for ( const auto& member : value.GetObject() )
	{
		const std::string key = member.name.GetString();
		const rapidjson::Value& field = member.value;
		bool ok = false;
		if ( key == "parts" || key == "groups" ) { ok = true; }
		else if ( key == "sync_limbs" ) { ok = field.IsBool(); if ( ok ) { rig.syncLimbs = field.GetBool(); } }
		else if ( key == "no_clock" ) { ok = field.IsBool(); if ( ok ) { rig.noClock = field.GetBool(); } }
		else if ( key == "body" ) { ok = reader.steps(field, rig.body, 0); }
		else if ( key == "stand_z" ) { ok = rig.hasStandZ = Reader::number(field, 100, rig.standZ); }
		else if ( key == "asleep_z" ) { ok = rig.hasAsleepZ = Reader::number(field, 100, rig.asleepZ); }
		else if ( key == "min_z" ) { ok = rig.hasMinZ = Reader::number(field, 100, rig.minZ); }
		else if ( key == "asleep_pitch" ) { ok = rig.hasAsleepPitch = Reader::number(field, 2, rig.asleepPitch); rig.asleepPitch *= pi; }
		else if ( key == "flies" && field.IsBool() ) { ok = true; rig.flies = field.GetBool(); }
		else if ( key == "shift" ) { ok = Reader::number(field, 100, rig.shift); }
		else if ( key == "hidden" ) { ok = Reader::integer(field, 0, 32, rig.hidden); }
		else if ( key == "clock_runs" && field.IsBool() ) { ok = true; rig.clockRuns = field.GetBool(); }
		if ( !ok ) { return reader.fail(key); }
	}
	return true;
}
}
