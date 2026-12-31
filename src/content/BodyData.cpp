#include "BodyData.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace Overhaul
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr int maxDepth = 8;

bool numberIn(const rapidjson::Value& value, double limit, double& out)
{
	if ( !value.IsNumber() || std::fabs(value.GetDouble()) > limit ) { return false; }
	out = value.GetDouble();
	return true;
}

// A model number, "item:<name>", "item:<name>:short" or "item:<name>+<n>".
bool readModel(const rapidjson::Value& value, ModelRef& model)
{
	if ( value.IsInt() ) { model.number = value.GetInt(); return model.number > 0; }
	if ( !value.IsString() ) { return false; }
	std::string name = value.GetString();
	if ( name.compare(0, 5, "item:") ) { return false; }
	name.erase(0, 5);
	const auto colon = name.find(':');
	if ( colon != std::string::npos )
	{
		if ( name.substr(colon) != ":short" ) { return false; }
		model.shortModel = true;
		name.resize(colon);
	}
	const auto plus = name.find('+');
	if ( plus != std::string::npos )
	{
		model.plus = std::atoi(name.c_str() + plus + 1);
		if ( model.plus <= 0 ) { return false; }
		name.resize(plus);
	}
	model.item = name;
	return !name.empty();
}

bool readCondition(const rapidjson::Value& value, Condition& condition)
{
	if ( !value.IsObject() || value.MemberCount() != 1 ) { return false; }
	const std::string key = value.MemberBegin()->name.GetString();
	const rapidjson::Value& field = value.MemberBegin()->value;
	if ( key == "not" )
	{
		if ( !readCondition(field, condition) || condition.negate ) { return false; }
		condition.negate = true;
		return true;
	}
	if ( key == "model" || key == "head" || key == "torso" )
	{
		condition.kind = key == "model" ? Condition::MODEL : key == "head" ? Condition::HEAD : Condition::TORSO;
		if ( !field.IsArray() || field.Empty() || field.Size() > 64 ) { return false; }
		for ( rapidjson::SizeType i = 0; i < field.Size(); ++i )
		{
			condition.models.emplace_back();
			if ( !readModel(field[i], condition.models.back()) ) { return false; }
		}
		return true;
	}
	if ( key == "body_z" )
	{
		condition.kind = Condition::BODY_Z;
		return field.IsArray() && field.Size() == 2 && numberIn(field[0], 64, condition.low)
			&& numberIn(field[1], 64, condition.high);
	}
	if ( key == "pitch_below" )
	{
		condition.kind = Condition::PITCH_BELOW;
		if ( !numberIn(field, 2, condition.high) ) { return false; }
		condition.high *= pi;
		return true;
	}
	return false;
}

bool readSteps(const rapidjson::Value& value, std::vector<MountStep>& steps, int depth)
{
	if ( !value.IsArray() || value.Size() > 64 || depth > maxDepth ) { return false; }
	for ( rapidjson::SizeType i = 0; i < value.Size(); ++i )
	{
		const rapidjson::Value& entry = value[i];
		if ( !entry.IsObject() || entry.ObjectEmpty() ) { return false; }
		MountStep step;
		if ( entry.HasMember("if") )
		{
			step.kind = MountStep::IF;
			const bool otherwise = entry.HasMember("else");
			if ( !entry.HasMember("then") || entry.MemberCount() != (otherwise ? 3u : 2u)
				|| !readCondition(entry["if"], step.condition) || !readSteps(entry["then"], step.then, depth + 1)
				|| (otherwise && !readSteps(entry["else"], step.otherwise, depth + 1)) )
			{
				return false;
			}
		}
		else
		{
			if ( entry.MemberCount() != 1 ) { return false; }
			const std::string key = entry.MemberBegin()->name.GetString();
			const rapidjson::Value& field = entry.MemberBegin()->value;
			if ( key == "move" || key == "pivot" || key == "scale" )
			{
				step.kind = key == "move" ? MountStep::MOVE : key == "pivot" ? MountStep::PIVOT : MountStep::SCALE;
				if ( !field.IsArray() || field.Size() != 3 ) { return false; }
				for ( int axis = 0; axis < 3; ++axis )
				{
					if ( !numberIn(field[axis], 64, step.value[axis]) ) { return false; }
				}
			}
			else if ( key == "scale_z" && numberIn(field, 8, step.value[0]) ) { step.kind = MountStep::SCALE_Z; }
			else if ( key == "scale_from_limbs" && field.IsInt() && field.GetInt() >= 0 && field.GetInt() < 20 )
			{
				step.kind = MountStep::SCALE_FROM_LIMBS;
				step.value[0] = field.GetInt();
			}
			else if ( (key == "turn" || key == "pitch") && numberIn(field, 4, step.value[0]) )
			{
				step.kind = key == "turn" ? MountStep::TURN : MountStep::PITCH;
				step.value[0] *= pi;
			}
			else if ( key == "fit_torso" && field.IsTrue() ) { step.kind = MountStep::FIT_TORSO; }
			else { return false; }
		}
		steps.push_back(std::move(step));
	}
	return true;
}
}

bool readLimbs(const rapidjson::Value& value, std::vector<LimbSpec>& limbs, std::string& error)
{
	error = "invalid limbs";
	if ( !value.IsArray() || value.Empty() || value.Size() > 32 ) { return false; }
	const auto model = [](const rapidjson::Value& field, int& out)
	{
		if ( !field.IsInt() || field.GetInt() < -1 || field.GetInt() > 100000 ) { return false; }
		out = field.GetInt();
		return true;
	};
	for ( rapidjson::SizeType i = 0; i < value.Size(); ++i )
	{
		const rapidjson::Value& entry = value[i];
		if ( !entry.IsObject() || !entry.HasMember("model") || !entry.HasMember("pivot") ) { return false; }
		int repeat = 1;
		LimbSpec limb;
		for ( auto member = entry.MemberBegin(); member != entry.MemberEnd(); ++member )
		{
			const std::string key = member->name.GetString();
			const rapidjson::Value& field = member->value;
			bool ok = false;
			if ( key == "model" && field.IsObject() )
			{
				ok = field.MemberCount() == 1 && field.HasMember("head_plus") && field["head_plus"].IsInt()
					&& field["head_plus"].GetInt() >= 0 && field["head_plus"].GetInt() < 16;
				if ( ok ) { limb.headPlus = field["head_plus"].GetInt(); }
			}
			else if ( key == "model" ) { ok = model(field, limb.model); }
			else if ( key == "variants" && field.IsObject() && field.MemberCount() <= 16 )
			{
				ok = true;
				for ( auto other = field.MemberBegin(); ok && other != field.MemberEnd(); ++other )
				{
					const std::string name = other->name.GetString();
					std::pair<int, int> pair;
					ok = name.size() == 1 && name[0] > '0' && name[0] <= '9' && model(other->value, pair.second);
					if ( ok ) { pair.first = name[0] - '0'; limb.variants.push_back(pair); }
				}
			}
			else if ( key == "heads" && field.IsArray() && field.Size() <= 16 )
			{
				ok = true;
				for ( rapidjson::SizeType h = 0; ok && h < field.Size(); ++h )
				{
					LimbSpec::ByHead other;
					ok = field[h].IsObject() && field[h].MemberCount() == 2 && field[h].HasMember("head")
						&& field[h].HasMember("model") && field[h]["head"].IsArray() && model(field[h]["model"], other.model);
					for ( rapidjson::SizeType n = 0; ok && n < field[h]["head"].Size(); ++n )
					{
						int number = 0;
						ok = model(field[h]["head"][n], number);
						other.head.push_back(number);
					}
					limb.heads.push_back(std::move(other));
				}
			}
			else if ( key == "pivot" ) { ok = field.IsInt() && field.GetInt() >= -1 && field.GetInt() < 30; if ( ok ) { limb.pivot = field.GetInt(); } }
			else if ( key == "size" && field.IsArray() )
			{
				ok = field.Size() == 2 && field[0].IsInt() && field[1].IsInt() && field[0].GetInt() > 0 && field[0].GetInt() <= 16
					&& field[1].GetInt() > 0 && field[1].GetInt() <= 16;
				if ( ok ) { limb.size = field[0].GetInt(); limb.sizeY = field[1].GetInt(); }
			}
			else if ( key == "size" ) { ok = field.IsInt() && field.GetInt() > 0 && field.GetInt() <= 16; if ( ok ) { limb.size = field.GetInt(); } }
			else if ( key == "scale" && field.IsArray() && field.Size() == 3 )
			{
				ok = numberIn(field[0], 8, limb.scale[0]) && numberIn(field[1], 8, limb.scale[1])
					&& numberIn(field[2], 8, limb.scale[2]);
			}
			else if ( key == "pitch" ) { ok = numberIn(field, 7, limb.pitch); }
			else if ( key == "z" ) { ok = numberIn(field, 64, limb.z); }
			else if ( key == "tint" && field.IsTrue() ) { ok = limb.tint = true; }
			else if ( key == "tint" ) { ok = field.IsString() && std::string(field.GetString()) == "if_species_tints"; limb.tintIfSpecies = ok; }
			else if ( key == "gear" ) { ok = field.IsTrue(); limb.gear = ok; }
			else if ( key == "hidden" ) { ok = field.IsTrue(); limb.hidden = ok; }
			else if ( key == "face_body" ) { ok = field.IsTrue(); limb.faceBody = ok; }
			else if ( key == "pivot_add" && field.IsArray() && field.Size() == 3 )
			{
				ok = numberIn(field[0], 64, limb.pivotAdd[0]) && numberIn(field[1], 64, limb.pivotAdd[1])
					&& numberIn(field[2], 64, limb.pivotAdd[2]);
			}
			else if ( key == "mirror_pivot" ) { ok = field.IsTrue(); limb.mirrorPivot = ok; }
			else if ( key == "height_pivot" ) { ok = field.IsTrue(); limb.heightPivot = ok; }
			else if ( key == "hidden_with_body" ) { ok = field.IsTrue(); limb.hiddenWithBody = ok; }
			else if ( key == "solid" ) { ok = field.IsTrue(); limb.solidDither = ok; }
			else if ( key == "light" ) { ok = numberIn(field, 4, limb.light); }
			else if ( key == "count" ) { ok = field.IsInt() && field.GetInt() > 0 && field.GetInt() <= 32; if ( ok ) { repeat = field.GetInt(); } }
			else if ( key == "not_heads" && field.IsArray() && field.Size() <= 16 )
			{
				ok = true;
				for ( rapidjson::SizeType n = 0; ok && n < field.Size(); ++n )
				{
					int number = 0;
					ok = model(field[n], number);
					limb.unlessHead.push_back(number);
				}
			}
			else if ( key == "values" && field.IsObject() && field.MemberCount() <= 16 )
			{
				ok = true;
				for ( auto other = field.MemberBegin(); ok && other != field.MemberEnd(); ++other )
				{
					const std::string name = other->name.GetString();
					std::pair<int, double> pair;
					ok = name.size() == 1 && name[0] >= '0' && name[0] <= '9' && numberIn(other->value, 1000, pair.second);
					if ( ok ) { pair.first = name[0] - '0'; limb.values.push_back(pair); }
				}
			}
			if ( !ok ) { return false; }
		}
		for ( int copy = 0; copy < repeat; ++copy ) { limbs.push_back(limb); }
		if ( limbs.size() > 64 ) { return false; }
	}
	error.clear();
	return true;
}

bool readHeld(const rapidjson::Value& value, Held& held, std::string& error)
{
	auto number = [](const rapidjson::Value& field, double& out)
	{
		if ( !field.IsNumber() || std::abs(field.GetDouble()) > 64.0 ) { return false; }
		out = field.GetDouble();
		return true;
	};
	auto triple = [&number](const rapidjson::Value& field, double (&out)[3])
	{
		return field.IsArray() && field.Size() == 3 && number(field[0], out[0]) && number(field[1], out[1]) && number(field[2], out[2]);
	};
	auto limb = [](const rapidjson::Value& field, int& out)
	{
		if ( !field.IsInt() || field.GetInt() < 0 || field.GetInt() >= 20 ) { return false; }
		out = field.GetInt();
		return true;
	};
	held.clear();
	if ( !value.IsObject() ) { error = "held needs an object"; return false; }
	for ( auto entry = value.MemberBegin(); entry != value.MemberEnd(); ++entry )
	{
		const std::string name = entry->name.GetString();
		HeldAdjust adjust;
		bool ok = entry->value.IsObject()
			&& std::any_of(std::begin(heldNames), std::end(heldNames), [&name](const char* known) { return name == known; });
		for ( auto member = ok ? entry->value.MemberBegin() : rapidjson::Value::ConstMemberIterator(); ok && member != entry->value.MemberEnd(); ++member )
		{
			const std::string key = member->name.GetString();
			const rapidjson::Value& field = member->value;
			// "turn", "roll" and "tilt" are in half turns; with "_rad", in radians.
			double angle = 0.0;
			if ( key == "move" ) { ok = triple(field, adjust.move); }
			else if ( key == "focal" ) { ok = triple(field, adjust.focal); }
			else if ( key == "scale" ) { ok = triple(field, adjust.scale); }
			else if ( key == "turn" ) { ok = number(field, angle); adjust.turn += angle * pi; }
			else if ( key == "roll" ) { ok = number(field, angle); adjust.roll += angle * pi; }
			else if ( key == "tilt" ) { ok = number(field, angle); adjust.tilt += angle * pi; }
			else if ( key == "turn_rad" ) { ok = number(field, angle); adjust.turn += angle; }
			else if ( key == "roll_rad" ) { ok = number(field, angle); adjust.roll += angle; }
			else if ( key == "tilt_rad" ) { ok = number(field, angle); adjust.tilt += angle; }
			else if ( key == "focal_limb" ) { ok = limb(field, adjust.focalLimb); }
			else if ( key == "move_limb" ) { ok = limb(field, adjust.moveLimb); }
			else if ( key == "arm_pitch" ) { ok = field.IsTrue(); adjust.armPitch = ok; }
			else if ( key == "heads" && field.IsArray() && field.Size() <= 32 )
			{
				for ( const auto& head : field.GetArray() )
				{
					ok = ok && head.IsInt() && head.GetInt() >= 0;
					if ( ok ) { adjust.heads.push_back(head.GetInt()); }
				}
			}
			else { ok = false; }
		}
		if ( !ok ) { error = "held entry " + name + " is invalid"; return false; }
		held[name] = std::move(adjust);
	}
	return true;
}

bool readHeadgear(const rapidjson::Value& value, Headgear& headgear, std::string& error)
{
	auto offsets = [](const rapidjson::Value& list, Headgear::Offsets& out)
	{
		if ( !list.IsObject() ) { return false; }
		for ( auto entry = list.MemberBegin(); entry != list.MemberEnd(); ++entry )
		{
			const std::string name = entry->name.GetString();
			if ( std::none_of(std::begin(headgearNames), std::end(headgearNames), [&name](const char* known) { return name == known; })
				|| !entry->value.IsArray() || entry->value.Size() != 3 )
			{
				return false;
			}
			for ( rapidjson::SizeType axis = 0; axis < 3; ++axis )
			{
				const rapidjson::Value& number = entry->value[axis];
				if ( !number.IsNumber() || std::abs(number.GetDouble()) > 64.0 ) { return false; }
				out[name][axis] = number.GetDouble();
			}
		}
		return true;
	};
	headgear = Headgear();
	bool ok = value.IsObject() && value.HasMember("offsets") && offsets(value["offsets"], headgear.offsets);
	unsigned known = 1;
	if ( ok && value.HasMember("alternate") )
	{
		++known;
		const rapidjson::Value& other = value["alternate"];
		ok = other.IsObject() && other.MemberCount() == 2 && other.HasMember("sprites") && other["sprites"].IsArray()
			&& other["sprites"].Size() <= 32 && other.HasMember("offsets") && offsets(other["offsets"], headgear.alternate);
		for ( rapidjson::SizeType n = 0; ok && n < other["sprites"].Size(); ++n )
		{
			ok = other["sprites"][n].IsInt() && other["sprites"][n].GetInt() >= 0;
			if ( ok ) { headgear.sprites.push_back(other["sprites"][n].GetInt()); }
		}
	}
	if ( !ok || value.MemberCount() != known )
	{
		error = "headgear needs offsets (and may have alternate sprites and offsets)";
		return false;
	}
	return true;
}

bool readMounts(const rapidjson::Value& value, Mounts& mounts, std::string& error)
{
	if ( !value.IsObject() ) { error = "mounts must be an object"; return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string name = member->name.GetString();
		std::vector<MountStep> steps;
		if ( std::find(std::begin(mountNames), std::end(mountNames), name) == std::end(mountNames)
			|| !readSteps(member->value, steps, 0) )
		{
			error = "invalid mount " + name;
			return false;
		}
		mounts[name] = std::move(steps);
	}
	return true;
}
}
