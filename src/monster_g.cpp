/*-------------------------------------------------------------------------------

	BARONY
	File: monster_gnome.cpp
	Desc: implements all of the gnome monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Species.hpp"
#include "content/GameScripts.hpp"
#include "main.hpp"
#include "content/Bodies.hpp"
#include "content/Motion.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "items.hpp"
#include "monster.hpp"
#include "engine/audio/sound.hpp"
#include "book.hpp"
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "prng.hpp"
#include "mod_tools.hpp"

real_t getNormalHeightMonsterG(Entity& my)
{
	return 1.5;
}

enum MonsterGVariant
{
	NONE,
	SAPPER,
	SKIRMISHER,
	BERSERKER
};

void initMonsterG(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(1569);
	my->z = getNormalHeightMonsterG(*my);

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, GREMLIN);
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
			if ( myStats->sex == FEMALE )
			{
				my->sprite = Overhaul::femaleModel(GREMLIN);
			}
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants

			// random effects
			/*if ( rng.rand() % 8 == 0 )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = 1800 + rng.rand() % 1800;
			}*/

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

			// count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			// The rolled gear and drops are in lua/builtin/spawn_gremlin.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/gremlin.json.
	Overhaul::Bodies::create(*my, myStats, GREMLIN, actGnomeLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actMonsterGLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void monsterGDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/gremlin.json.
	Overhaul::die(*my, GREMLIN);
}

#define MONSTER_GWALKSPEED .13

namespace
{
// Set while the debug command that poses monsters is on.
bool posing = false;

void recover(Entity& body, Stat*, int child)
{
	Entity* my = &body;
	if ( my->monsterAttack != MONSTER_POSE_RANGED_WINDUP3 && my->monsterAttack != MONSTER_POSE_SPECIAL_WINDUP1
		&& child == 1 && multiplayer != CLIENT )
	{
		limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0, false, 0.0);
	}
}

bool throwOrCast(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
	Entity* weaponarm = &arm;
	if ( my->monsterAttack == MONSTER_POSE_RANGED_WINDUP3
		|| my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
	{
		Entity* rightbody = nullptr;
		// set rightbody to left leg.
		node_t* rightbodyNode = list_Node(&my->children, LIMB_HUMANOID_LEFTLEG);
		if ( rightbodyNode )
		{
			rightbody = (Entity*)rightbodyNode->element;
		}
		else
		{
			return false;
		}

		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0;
			playSoundEntityLocal(my, 736 + local_rng.rand() % 3, 128);
			createParticleDot(my);
			if ( multiplayer != CLIENT )
			{
				my->setEffect(EFF_STUNNED, true, 40, false);
			}
		}
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 11 * PI / 6, false, 0.0);
			limbAnimateToLimit(my, ANIMATE_WEAPON_YAW, 0.05, 2 * PI / 8, false, 0.0);
		}
		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 7 * PI / 4, true, 0.0);
		//limbAnimateToLimit(weaponarm, ANIMATE_ROLL, -0.25, 7 * PI / 4, false, 0.0);

		if ( my->monsterAttackTime >= 4 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				if ( my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
				{
					my->attack(MONSTER_POSE_MAGIC_WINDUP3, 0, nullptr);
				}
				else
				{
					my->attack(MONSTER_POSE_MELEE_WINDUP1, 0, nullptr);
				}
			}
		}
	}
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
	{
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterAttackTime == 1 )
			{
				int spellID = SPELL_SPEED;
				if ( my->monsterSpecialState == MONSTER_G_SPECIAL_CAST1 )
				{
					castSpell(my->getUID(), getSpellFromID(spellID), true, false);
				}
			}
		}
		if ( weaponarm->pitch >= 3 * PI / 2 )
		{
			my->monsterArmbended = 1;
		}

		if ( weaponarm->skill[1] == 0 )
		{
			// chop forwards
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, 0.4, PI / 3, false, 0.0) )
			{
				weaponarm->skill[1] = 1;
			}
		}
		else if ( weaponarm->skill[1] >= 1 )
		{
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 7 * PI / 4, false, 0.0) )
			{
				Entity* rightbody = nullptr;
				// set rightbody to left leg.
				node_t* rightbodyNode = list_Node(&my->children, LIMB_HUMANOID_LEFTLEG);
				if ( rightbodyNode )
				{
					rightbody = (Entity*)rightbodyNode->element;
				}
				if ( rightbody )
				{
					weaponarm->skill[0] = rightbody->skill[0];
					weaponarm->pitch = rightbody->pitch;
				}
				my->monsterWeaponYaw = 0;
				weaponarm->roll = 0;
				my->monsterArmbended = 0;
				my->monsterAttack = 0;
			}
		}
	}
	else
	{
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP1 &&
			my->monsterSpecialState == MONSTER_G_SPECIAL_CAST1
				&& my->monsterAttackTime == 0 )
			{
				my->setEffect(EFF_STUNNED, true, 50, false);
			}
		}
		my->handleWeaponArmAttack(weaponarm);
	}
	return true;
}

void pose(Entity& body, Stat*)
{
	Entity* my = &body;
	if ( posing && my->monsterAttack == 0 && !my->getStats()->getEffectActive(EFF_ASLEEP) )
	{
		my->pitch = my->fskill[0];
		if ( my->fskill[1] > 0.0 )
		{
			my->fskill[1] = std::max(0.0, my->fskill[1] - 0.05);
			my->z += -3.0 * sqrt(sin(PI * my->fskill[1]));
		}
	}
}
}

void monsterGMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	posing = monsterDebugModels(my, &dist);

	Overhaul::Motions::Hooks hooks;
	hooks.root = recover;
	hooks.weaponArm = throwOrCast;
	hooks.beforeLift = pose;
	Overhaul::Motions::humanoid(my, myStats, dist, GREMLIN, hooks);
}
