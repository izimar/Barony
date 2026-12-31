#include "MotionData.hpp"
#include <algorithm>
#include <cmath>

namespace Overhaul
{
namespace
{
constexpr double pi = 3.14159265358979323846;

bool number(const rapidjson::Value& value, double limit, double& out)
{
	if ( !value.IsNumber() || std::fabs(value.GetDouble()) > limit ) { return false; }
	out = value.GetDouble();
	return true;
}

bool numbers(const rapidjson::Value& value, double limit, double* out, unsigned count)
{
	if ( !value.IsArray() || value.Size() != count ) { return false; }
	for ( unsigned i = 0; i < count; ++i )
	{
		if ( !number(value[i], limit, out[i]) ) { return false; }
	}
	return true;
}

bool modelNumber(const rapidjson::Value& value, int& out)
{
	if ( !value.IsInt() || value.GetInt() <= 0 || value.GetInt() > 100000 ) { return false; }
	out = value.GetInt();
	return true;
}

// A model number, {"default": n, "by_head": {"<head>": n}} or {"by_appearance": [[male, female], ...]}.
bool readModel(const rapidjson::Value& value, LimbModel& model)
{
	if ( value.IsInt() ) { return modelNumber(value, model.number); }
	if ( !value.IsObject() ) { return false; }
	if ( value.HasMember("by_appearance") )
	{
		const rapidjson::Value& groups = value["by_appearance"];
		if ( value.MemberCount() != 1 || !groups.IsArray() || groups.Empty() || groups.Size() > 8 ) { return false; }
		for ( const auto& group : groups.GetArray() )
		{
			std::pair<int, int> pair;
			if ( !group.IsArray() || group.Size() != 2 || !modelNumber(group[0], pair.first)
				|| !modelNumber(group[1], pair.second) )
			{
				return false;
			}
			model.appearance.push_back(pair);
		}
		return true;
	}
	const bool heads = value.HasMember("by_head"), traits = value.HasMember("by_trait");
	if ( !(heads || traits) || value.MemberCount() != 1u + heads + traits || !value.HasMember("default")
		|| !modelNumber(value["default"], model.number) )
	{
		return false;
	}
	if ( heads )
	{
		if ( !value["by_head"].IsObject() ) { return false; }
		for ( const auto& entry : value["by_head"].GetObject() )
		{
			std::pair<int, int> pair;
			try { pair.first = std::stoi(entry.name.GetString()); }
			catch ( ... ) { return false; }
			if ( pair.first <= 0 || !modelNumber(entry.value, pair.second) ) { return false; }
			model.byHead.push_back(pair);
		}
	}
	if ( traits )
	{
		// {"attribute": name, "<text it holds>": model, ...}
		const rapidjson::Value& list = value["by_trait"];
		if ( !list.IsObject() || !list.HasMember("attribute") || !list["attribute"].IsString() || list.MemberCount() > 9 )
		{
			return false;
		}
		model.trait = list["attribute"].GetString();
		for ( const auto& entry : list.GetObject() )
		{
			if ( std::string(entry.name.GetString()) == "attribute" ) { continue; }
			std::pair<std::string, int> pair(entry.name.GetString(), 0);
			if ( pair.first.empty() || !modelNumber(entry.value, pair.second) ) { return false; }
			model.byTrait.push_back(pair);
		}
		return !model.trait.empty() && !model.byTrait.empty();
	}
	return true;
}

bool readPart(const rapidjson::Value& value, MotionPart& part, bool arm)
{
	if ( !value.IsObject() ) { return false; }
	for ( const auto& member : value.GetObject() )
	{
		const std::string key = member.name.GetString();
		const rapidjson::Value& field = member.value;
		bool ok = false;
		if ( key == "model" ) { ok = readModel(field, part.model); }
		else if ( key == "wears" && field.IsBool() ) { ok = true; part.wears = field.GetBool(); }
		else if ( key == "everywhere" && field.IsBool() ) { ok = true; part.everywhere = field.GetBool(); }
		else if ( key == "scale" ) { ok = number(field, 8, part.scale) && part.scale > 0.0; }
		else if ( key == "armored_width" ) { ok = number(field, 8, part.armoredWidth) && part.armoredWidth > 0.0; }
		else if ( key == "armored_depth" ) { ok = number(field, 8, part.armoredDepth) && part.armoredDepth > 0.0; }
		else if ( key == "client_defaults" && field.IsArray() && field.Size() <= 16 )
		{
			ok = true;
			for ( const auto& entry : field.GetArray() )
			{
				int model = 0;
				ok = ok && modelNumber(entry, model);
				part.clientDefaults.push_back(model);
			}
		}
		else if ( arm && key == "bent" ) { ok = readModel(field, part.bent); }
		else if ( arm && key == "bent_adds" && field.IsInt() && field.GetInt() > 0 && field.GetInt() < 100 )
		{
			ok = true;
			part.bentAdds = field.GetInt();
		}
		else if ( arm && key == "bend" ) { ok = numbers(field, 16, part.bend, 3); }
		else if ( arm && key == "relaxed" ) { ok = numbers(field, 16, part.relaxed, 3); }
		else if ( arm && key == "relaxed_bare" ) { ok = part.hasRelaxedBare = numbers(field, 16, part.relaxedBare, 3); }
		else if ( arm && key == "relaxed_roll" && number(field, 2, part.roll) )
		{
			ok = part.hasRoll = true;
			part.roll *= pi;
		}
		else if ( arm && key == "relaxed_roll_only_idle" && field.IsBool() ) { ok = true; part.rollOnlyIdle = field.GetBool(); }
		else if ( arm && key == "relax_when" && field.IsString() )
		{
			const std::string when = field.GetString();
			ok = true;
			if ( when == "waiting" ) { part.relax = Relax::WAITING; }
			else if ( when == "not_attacking" ) { part.relax = Relax::NOT_ATTACKING; }
			else if ( when == "no_attack" ) { part.relax = Relax::NO_ATTACK; }
			else if ( when == "empty" ) { part.relax = Relax::EMPTY; }
			else { ok = false; }
		}
		if ( !ok ) { return false; }
	}
	return true;
}
}

bool readModels(const rapidjson::Value& value, Models& models, std::string& error)
{
	error = "models must map names to model numbers";
	if ( !value.IsObject() || value.ObjectEmpty() || value.MemberCount() > 64 ) { return false; }
	for ( const auto& entry : value.GetObject() )
	{
		LimbModel model;
		if ( !readModel(entry.value, model) || !model.appearance.empty() || !model.byTrait.empty() ) { return false; }
		models[entry.name.GetString()] = std::move(model);
	}
	error.clear();
	return true;
}

bool readMotion(const rapidjson::Value& value, Motion& motion, std::string& error)
{
	error = "motion must be an object";
	if ( !value.IsObject() ) { return false; }
	for ( const char* required : { "walk", "stance", "parts" } )
	{
		if ( !value.HasMember(required) || !value[required].IsObject() )
		{
			error = std::string("motion needs ") + required;
			return false;
		}
	}
	for ( const auto& member : value.GetObject() )
	{
		const std::string key = member.name.GetString();
		const rapidjson::Value& field = member.value;
		error = "invalid motion " + key;
		if ( key == "walk" )
		{
			for ( const auto& entry : field.GetObject() )
			{
				const std::string name = entry.name.GetString();
				if ( !(name == "speed" ? number(entry.value, 4, motion.walkSpeed)
					: name == "footstep" && number(entry.value, 4, motion.footstep)) )
				{
					return false;
				}
			}
		}
		else if ( key == "stance" )
		{
			for ( const auto& entry : field.GetObject() )
			{
				const std::string name = entry.name.GetString();
				const rapidjson::Value& setting = entry.value;
				bool ok = false;
				if ( name == "asleep_z" ) { ok = number(setting, 16, motion.sleepZ); }
				else if ( (name == "asleep_z_by_head" || name == "z_by_head") && setting.IsObject() )
				{
					ok = true;
					for ( const auto& head : setting.GetObject() )
					{
						std::pair<int, double> pair;
						try { pair.first = std::stoi(head.name.GetString()); }
						catch ( ... ) { return false; }
						ok = ok && pair.first > 0 && number(head.value, 16, pair.second);
						(name == "z_by_head" ? motion.standZByHead : motion.sleepZByHead).push_back(pair);
					}
				}
				else if ( name == "asleep_pitch" && number(setting, 2, motion.sleepPitch) )
				{
					ok = motion.tiltsAsleep = true;
					motion.sleepPitch *= pi;
				}
				else if ( name == "z" ) { ok = number(setting, 16, motion.standZ); }
				else if ( name == "levitate" ) { ok = number(setting, 16, motion.levitate); }
				else if ( name == "level" && setting.IsString() )
				{
					const std::string level = setting.GetString();
					ok = true;
					if ( level == "idle" ) { motion.level = Motion::LEVEL_IDLE; }
					else if ( level == "always" ) { motion.level = Motion::LEVEL_ALWAYS; }
					else if ( level == "never" ) { motion.level = Motion::LEVEL_NEVER; }
					else { ok = false; }
				}
				if ( !ok ) { return false; }
			}
		}
		else if ( key == "ring_hides_body" && field.IsBool() ) { motion.ringHidesBody = field.GetBool(); }
		else if ( key == "misc_offsets" && field.IsBool() ) { motion.miscOffsets = field.GetBool(); }
		else if ( key == "resets_torso" && field.IsBool() ) { motion.resetsTorso = field.GetBool(); }
		else if ( key == "shield_raise" && field.IsBool() ) { motion.shieldRaise = field.GetBool(); }
		else if ( key == "cloak" && field.IsObject() )
		{
			for ( const auto& entry : field.GetObject() )
			{
				const std::string name = entry.name.GetString();
				if ( name == "sway" && entry.value.IsBool() ) { motion.cloakSway = entry.value.GetBool(); }
				else if ( name == "mounted" && entry.value.IsBool() ) { motion.cloakMounted = entry.value.GetBool(); }
				else if ( name == "pivot" && entry.value.IsInt() && entry.value.GetInt() >= 0 && entry.value.GetInt() < 20 )
				{
					motion.cloakPivot = entry.value.GetInt();
				}
				else if ( !((name == "back" && number(entry.value, 16, motion.cloakBack))
					|| (name == "armored_back" && number(entry.value, 16, motion.armoredBack))) )
				{
					return false;
				}
			}
		}
		else if ( key == "helmet_scale" )
		{
			if ( !number(field, 8, motion.helmetScale) || motion.helmetScale <= 0.0 ) { return false; }
		}
		else if ( key == "body_pivot" && field.IsBool() ) { motion.bodyPivot = field.GetBool(); }
		else if ( key == "body_pivot" && field.IsObject() )
		{
			// {"add": [x, y, z], "by_head": {"<head>": [x, y, z]}}
			motion.bodyPivot = true;
			for ( const auto& entry : field.GetObject() )
			{
				const std::string name = entry.name.GetString();
				if ( name == "add" )
				{
					if ( !numbers(entry.value, 16, motion.bodyPivotAdd, 3) ) { return false; }
					continue;
				}
				if ( name != "by_head" || !entry.value.IsObject() ) { return false; }
				for ( const auto& head : entry.value.GetObject() )
				{
					std::pair<int, std::array<double, 3>> pair{};
					double add[3] = { 0.0, 0.0, 0.0 };
					try { pair.first = std::stoi(head.name.GetString()); }
					catch ( ... ) { return false; }
					if ( pair.first <= 0 || !numbers(head.value, 16, add, 3) ) { return false; }
					std::copy(add, add + 3, pair.second.begin());
					motion.bodyPivotByHead.push_back(pair);
				}
			}
		}
		else if ( key == "quiver_model" && field.IsBool() ) { motion.quiverModel = field.GetBool(); }
		else if ( key == "quiver_by_head" && field.IsBool() ) { motion.quiverByHead = field.GetBool(); }
		else if ( key == "mask_offsets" && field.IsBool() ) { motion.maskOffsets = field.GetBool(); }
		else if ( key == "shaman_fit" && field.IsBool() ) { motion.shamanFit = field.GetBool(); }
		else if ( key == "steady_special" && field.IsBool() ) { motion.steadySpecial = field.GetBool(); }
		else if ( key == "limb_z" )
		{
			if ( !number(field, 16, motion.limbZ) ) { return false; }
		}
		else if ( key == "leg_pivots" && field.IsBool() ) { motion.legPivots = field.GetBool(); }
		else if ( key == "short_items_heads" && field.IsArray() )
		{
			for ( const auto& head : field.GetArray() )
			{
				if ( !head.IsInt() || head.GetInt() <= 0 ) { return false; }
				motion.shortItemHeads.push_back(head.GetInt());
			}
		}
		else if ( key == "short_items" && field.IsBool() ) { motion.shortItems = field.GetBool(); }
		else if ( key == "glasses_fit" && field.IsBool() ) { motion.glassesFit = field.GetBool(); }
		else if ( key == "monocle" )
		{
			if ( !numbers(field, 16, motion.monocle, 2) ) { return false; }
		}
		else if ( key == "mask" && field.IsObject() )
		{
			for ( const auto& entry : field.GetObject() )
			{
				const std::string name = entry.name.GetString();
				if ( !(name == "side" ? number(entry.value, 16, motion.maskSide)
					: name == "glasses_side" && number(entry.value, 16, motion.glassesSide)) )
				{
					return false;
				}
			}
		}
		else if ( key == "parts" )
		{
			for ( const auto& entry : field.GetObject() )
			{
				const std::string name = entry.name.GetString();
				MotionPart* const part = name == "torso" ? &motion.torso : name == "right_leg" ? &motion.rightLeg
					: name == "left_leg" ? &motion.leftLeg : name == "right_arm" ? &motion.rightArm
					: name == "left_arm" ? &motion.leftArm : nullptr;
				const bool arm = part == &motion.rightArm || part == &motion.leftArm;
				if ( !part || !readPart(entry.value, *part, arm) )
				{
					error = "invalid motion part " + name;
					return false;
				}
			}
		}
		else { return false; }
	}
	error.clear();
	return true;
}
}
