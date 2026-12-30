#include "../main.hpp"
#include "../game.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../items.hpp"
#include "../mod_tools.hpp"
#include "Bodies.hpp"
#include "BodyData.hpp"
#include "ContentManager.hpp"
#include "Enemies.hpp"
#include "BuiltinBodies.inc"
#include <cstring>

namespace Overhaul
{
namespace Bodies
{
namespace
{
const std::map<std::string, Mounts>& builtins()
{
	static const std::map<std::string, Mounts> loaded = []
	{
		std::map<std::string, Mounts> result;
		for ( const auto& file : builtinBodies )
		{
			rapidjson::Document doc;
			doc.Parse(file.second);
			std::string error;
			if ( doc.HasParseError() || !doc.IsObject() || !doc.HasMember("mounts")
				|| !readMounts(doc["mounts"], result[file.first], error) )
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
	const auto steps = builtin->second.find(part);
	return steps == builtin->second.end() ? nullptr : &steps->second;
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
