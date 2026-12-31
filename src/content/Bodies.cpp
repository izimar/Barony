#include "../main.hpp"
#include "../game.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../items.hpp"
#include "../mod_tools.hpp"
#include "Bodies.hpp"
#include "BodyData.hpp"
#include "MotionData.hpp"
#include "RigData.hpp"
#include "ContentManager.hpp"
#include "Enemies.hpp"
#include "BuiltinBodies.inc"
#include <algorithm>
#include <cstring>

namespace Overhaul
{
namespace Bodies
{
namespace
{
struct Body
{
	Mounts mounts;
	std::vector<LimbSpec> limbs;
	Motion motion;
	Rig rig;
	Headgear headgear;
	Held held;
	Models models;
	bool moves = false, rigged = false, dressed = false;
};

const std::map<std::string, Body>& builtins()
{
	static const std::map<std::string, Body> loaded = []
	{
		std::map<std::string, Body> result;
		for ( const auto& file : builtinBodies )
		{
			rapidjson::Document doc;
			doc.Parse(file.second);
			std::string error;
			Body& body = result[file.first];
			if ( doc.HasParseError() || !doc.IsObject()
				|| (doc.HasMember("mounts") && !readMounts(doc["mounts"], body.mounts, error))
				|| (doc.HasMember("limbs") && !readLimbs(doc["limbs"], body.limbs, error))
				|| (doc.HasMember("motion") && !(body.moves = readMotion(doc["motion"], body.motion, error)))
				|| (doc.HasMember("rig") && !(body.rigged = readRig(doc["rig"], body.rig, error)))
				|| (doc.HasMember("headgear") && !(body.dressed = readHeadgear(doc["headgear"], body.headgear, error)))
				|| (doc.HasMember("held") && !readHeld(doc["held"], body.held, error))
				|| (doc.HasMember("models") && !readModels(doc["models"], body.models, error)) )
			{
				printlog("[Content] built-in body %s is invalid: %s", file.first, error.c_str());
			}
		}
		return result;
	}();
	return loaded;
}

const std::vector<MountStep>* find(const Entity& body, const std::string& species, const char* part)
{
	if ( body.behavior == &actMonster )
	{
		if ( const EnemyDefinition* enemy = Enemies::of(body.getUID()) )
		{
			const auto steps = enemy->mounts.find(part);
			if ( steps != enemy->mounts.end() ) { return &steps->second; }
		}
	}
	const auto content = package().mounts.find(species);
	if ( content != package().mounts.end() )
	{
		const auto steps = content->second.find(part);
		if ( steps != content->second.end() ) { return &steps->second; }
	}
	const auto builtin = builtins().find(species);
	if ( builtin == builtins().end() ) { return nullptr; }
	const auto steps = builtin->second.mounts.find(part);
	return steps == builtin->second.mounts.end() ? nullptr : &steps->second;
}

int modelNumber(const ModelRef& model)
{
	if ( model.item.empty() ) { return model.number; }
	for ( int i = 0; i < NUMITEMS; ++i )
	{
		if ( model.item == itemNameStrings[i + 2] )
		{
			return (model.shortModel ? items[i].indexShort : items[i].index) + model.plus;
		}
	}
	return -1;
}

struct Mounting
{
	Entity& body;
	Entity& limb;
	int species;

	// The torso limb of a monster or a player, if it has one yet.
	const Entity* torso() const
	{
		const int index = body.behavior == &actMonster ? 2 : body.behavior == &actPlayer ? 1 : -1;
		node_t* node = index < 0 ? nullptr : list_Node(&body.children, index);
		return node ? static_cast<Entity*>(node->element) : nullptr;
	}

	bool holds(const Condition& condition) const
	{
		bool result = false;
		if ( condition.kind == Condition::BODY_Z )
		{
			result = body.z >= condition.low && body.z <= condition.high;
		}
		else if ( condition.kind == Condition::PITCH_BELOW )
		{
			result = limb.pitch <= condition.high;
		}
		else
		{
			const Entity* const worn = condition.kind == Condition::TORSO ? torso() : nullptr;
			const int sprite = condition.kind == Condition::MODEL ? limb.sprite
				: condition.kind == Condition::HEAD ? body.sprite : worn ? worn->sprite : -1;
			for ( const ModelRef& model : condition.models )
			{
				if ( sprite == modelNumber(model) ) { result = true; break; }
			}
		}
		return result != condition.negate;
	}

	void apply(const std::vector<MountStep>& steps)
	{
		for ( const MountStep& step : steps )
		{
			const double* const v = step.value;
			switch ( step.kind )
			{
				case MountStep::MOVE: // forward, to the right, down
					limb.x += v[1] * cos(body.yaw + PI / 2) + v[0] * cos(body.yaw);
					limb.y += v[1] * sin(body.yaw + PI / 2) + v[0] * sin(body.yaw);
					limb.z += v[2];
					break;
				case MountStep::PIVOT:
					limb.focalx += v[0];
					limb.focaly += v[1];
					limb.focalz += v[2];
					break;
				case MountStep::SCALE:
					limb.scalex = v[0];
					limb.scaley = v[1];
					limb.scalez = v[2];
					break;
				case MountStep::SCALE_Z: limb.scalez = v[0]; break;
				case MountStep::SCALE_FROM_LIMBS:
				{
					const int index = static_cast<int>(v[0]);
					limb.scalex = limbs[species][index][0];
					limb.scaley = limbs[species][index][1];
					limb.scalez = limbs[species][index][2];
					break;
				}
				case MountStep::TURN: limb.yaw += v[0]; break;
				case MountStep::PITCH: limb.pitch = v[0]; break;
				case MountStep::FIT_TORSO: body.setTorsoLimbOffset(&limb); break;
				case MountStep::IF: apply(holds(step.condition) ? step.then : step.otherwise); break;
			}
		}
	}
};
}

void create(Entity& body, Stat* stats, int species, void (*behavior)(Entity*), int variant)
{
	if ( species < 0 || species >= NUMMONSTERS ) { return; }
	const auto builtin = builtins().find(monstertypename[species]);
	if ( builtin == builtins().end() ) { return; }
	const std::vector<LimbSpec>* specs = &builtin->second.limbs;
	const auto content = package().limbs.find(monstertypename[species]);
	if ( content != package().limbs.end() )
	{
		// The species' motion code finds limbs by position, so a replacement keeps their number.
		if ( content->second.size() == specs->size() ) { specs = &content->second; }
		else { printlog("[Content] bodies/%s must list %d limbs", monstertypename[species], static_cast<int>(specs->size())); }
	}
	for ( const LimbSpec& spec : *specs )
	{
		if ( std::find(spec.unlessHead.begin(), spec.unlessHead.end(), body.sprite) != spec.unlessHead.end() ) { continue; }
		int model = spec.model;
		for ( const auto& other : spec.heads )
		{
			if ( std::find(other.head.begin(), other.head.end(), body.sprite) != other.head.end() )
			{
				model = other.model;
				break;
			}
		}
		for ( const auto& other : spec.variants )
		{
			if ( other.first == variant ) { model = other.second; }
		}
		if ( spec.headPlus >= 0 ) { model = body.sprite + spec.headPlus; }
		Entity* limb = newEntity(model, 1, map.entities, nullptr);
		limb->sizex = spec.size;
		limb->sizey = spec.sizeY ? spec.sizeY : spec.size;
		limb->skill[2] = body.getUID();
		limb->scalex = spec.scale[0];
		limb->scaley = spec.scale[1];
		limb->scalez = spec.scale[2];
		limb->pitch = spec.pitch;
		limb->z = spec.z;
		limb->flags[PASSABLE] = true;
		limb->flags[NOUPDATE] = true;
		limb->flags[INVISIBLE] = spec.hiddenWithBody ? body.flags[INVISIBLE] : spec.hidden;
		if ( spec.solidDither ) { limb->flags[INVISIBLE_DITHER] = false; }
		if ( spec.light != 0.0 ) { limb->lightBonus = vec4_t{ static_cast<GLfloat>(spec.light), static_cast<GLfloat>(spec.light), static_cast<GLfloat>(spec.light), 0.f }; }
		for ( const auto& value : spec.values ) { limb->fskill[value.first] = value.second; }
		if ( spec.tint || spec.tintIfSpecies )
		{
			limb->flags[USERFLAG2] = !spec.tintIfSpecies || monsterChangesColorWhenAlly(stats, &body)
				? body.flags[USERFLAG2] : false;
		}
		if ( spec.gear ) { limb->noColorChangeAllyLimb = 1.0; }
		if ( spec.faceBody ) { limb->yaw = body.yaw; }
		if ( spec.pivot >= 0 )
		{
			limb->focalx = limbs[species][spec.pivot][0];
			limb->focaly = spec.mirrorPivot ? -limbs[species][spec.pivot][1] : limbs[species][spec.pivot][1];
			limb->focalz = limbs[species][spec.pivot][2];
		}
		limb->focalx += spec.pivotAdd[0];
		limb->focaly += spec.pivotAdd[1];
		limb->focalz += spec.pivotAdd[2];
#ifndef EDITOR
		if ( spec.heightPivot && model >= 0 ) { limb->focalz += -(models[model]->sizez / 4); }
#endif
		limb->behavior = behavior;
		limb->parent = body.getUID();
		node_t* node = list_AddNodeLast(&body.children);
		node->element = limb;
		node->deconstructor = &emptyDeconstructor;
		node->size = sizeof(Entity*);
		body.bodyparts.push_back(limb);
	}
}

const Motion* motion(int species)
{
	if ( species < 0 || species >= NUMMONSTERS ) { return nullptr; }
	const auto content = package().motions.find(monstertypename[species]);
	if ( content != package().motions.end() ) { return &content->second; }
	const auto builtin = builtins().find(monstertypename[species]);
	return builtin == builtins().end() || !builtin->second.moves ? nullptr : &builtin->second.motion;
}

const HeldAdjust* held(int species, const char* name)
{
	const char* const race = species > NOTHING && species < NUMMONSTERS ? monstertypename[species] : "default";
	const auto content = package().held.find(race);
	if ( content != package().held.end() )
	{
		const auto found = content->second.find(name);
		if ( found != content->second.end() ) { return &found->second; }
	}
	for ( const char* const record : { race, "default" } )
	{
		const auto builtin = builtins().find(record);
		if ( builtin == builtins().end() ) { continue; }
		const auto found = builtin->second.held.find(name);
		if ( found != builtin->second.held.end() ) { return &found->second; }
	}
	return nullptr;
}

int model(int species, const char* name, int head)
{
	if ( species <= NOTHING || species >= NUMMONSTERS ) { return 0; }
	const LimbModel* found = nullptr;
	const auto content = package().models.find(monstertypename[species]);
	if ( content != package().models.end() )
	{
		const auto entry = content->second.find(name);
		if ( entry != content->second.end() ) { found = &entry->second; }
	}
	if ( !found )
	{
		const auto builtin = builtins().find(monstertypename[species]);
		if ( builtin == builtins().end() ) { return 0; }
		const auto entry = builtin->second.models.find(name);
		if ( entry == builtin->second.models.end() ) { return 0; }
		found = &entry->second;
	}
	for ( const auto& entry : found->byHead )
	{
		if ( entry.first == head ) { return entry.second; }
	}
	return found->number;
}

const Headgear* headgear(int species)
{
	if ( species <= NOTHING || species >= NUMMONSTERS ) { return nullptr; }
	const auto content = package().headgear.find(monstertypename[species]);
	if ( content != package().headgear.end() ) { return &content->second; }
	const auto builtin = builtins().find(monstertypename[species]);
	return builtin != builtins().end() && builtin->second.dressed ? &builtin->second.headgear : nullptr;
}

const Rig* rig(int species)
{
	if ( species < 0 || species >= NUMMONSTERS ) { return nullptr; }
	const auto content = package().rigs.find(monstertypename[species]);
	if ( content != package().rigs.end() ) { return &content->second; }
	const auto builtin = builtins().find(monstertypename[species]);
	return builtin == builtins().end() || !builtin->second.rigged ? nullptr : &builtin->second.rig;
}

void mount(Entity& body, Entity& limb, int species, int part)
{
	const char* const name = part == LIMB_HUMANOID_TORSO ? "torso"
		: part == LIMB_HUMANOID_RIGHTLEG ? "right_leg" : part == LIMB_HUMANOID_LEFTLEG ? "left_leg"
		: part == LIMB_HUMANOID_RIGHTARM ? "right_arm" : part == LIMB_HUMANOID_LEFTARM ? "left_arm"
		: part == LIMB_HUMANOID_CLOAK ? "cloak" : nullptr;
	if ( !name || species < 0 || species >= NUMMONSTERS ) { return; }
	if ( const auto* steps = find(body, monstertypename[species], name) )
	{
		Mounting{ body, limb, species }.apply(*steps);
	}
}
}
}
