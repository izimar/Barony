/*-------------------------------------------------------------------------------

	BARONY
	File: monster_insectoid.cpp
	Desc: implements all of the insectoid monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Species.hpp"
#include "content/GameScripts.hpp"
#include "content/Motion.hpp"
#include "main.hpp"
#include "content/Bodies.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "items.hpp"
#include "monster.hpp"
#include "engine/audio/sound.hpp"
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "magic/magic.hpp"
#include "prng.hpp"
#include "mod_tools.hpp"

void initInsectoid(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(455); //Sprite 455 = Insectoid head model
	my->z = 0;

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, INSECTOID);
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
		    if (myStats->sex == FEMALE) {
		        my->sprite = Overhaul::femaleModel(INSECTOID);
		    }
			if ( !strncmp(map.name, "Sokoban", 7) || !strncmp(map.name, "The Labyrinth", 13) )
			{
				strcpy(myStats->name, "lesser insectoid");
			}
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			bool lesserMonster = false;
			if ( !strncmp(myStats->name, "lesser insectoid", strlen("lesser insectoid")) )
			{
				lesserMonster = true;
				myStats->HP = 110;
				myStats->MAXHP = myStats->HP;
				myStats->RANDOM_MAXHP = 10;
				myStats->RANDOM_HP = myStats->RANDOM_MAXHP;
				myStats->OLDHP = myStats->HP;
				myStats->STR = 8;
				myStats->RANDOM_STR = 0;
				myStats->DEX = 6;
				myStats->CON = 7;
				myStats->INT = -2;
				myStats->PER = 5;
				myStats->CHR = 5;
				myStats->EXP = 0;
				myStats->LVL = 10;
			}
			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants

			// random effects
			if ( Overhaul::rollsAsleep(rng, INSECTOID) && myStats->getAttribute("spawn_no_sleep") == "" )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = Overhaul::sleepTurns(rng, INSECTOID);
			}

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

														 // count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			// The rolled gear and drops are in lua/builtin/spawn_insectoid.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems, { { "lesserMonster", lesserMonster } });
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/insectoid.json.
	Overhaul::Bodies::create(*my, myStats, INSECTOID, actInsectoidLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actInsectoidLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void insectoidDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/insectoid.json.
	Overhaul::die(*my, INSECTOID);
}

#define INSECTOIDWALKSPEED .13

namespace
{
using Overhaul::Motions::Step;

// The head comes back level after a swing. The host's pitch reaches clients.
void insectoidHead(Entity& body, Stat*, int child)
{
	Entity* my = &body;
	if ( my->monsterAttack != MONSTER_POSE_MAGIC_WINDUP3 && child == 1 && multiplayer != CLIENT )
	{
		limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0, false, 0.0);
	}
}

// The left arm follows the right one while spraying acid.
Step insectoidStep(Entity& body, Entity& limb, int part)
{
	if ( part != LIMB_HUMANOID_LEFTARM || body.monsterSpecialState != INSECTOID_ACID || body.monsterAttack == 0 )
	{
		return Step::WALK;
	}
	node_t* weaponarmNode = list_Node(&body.children, LIMB_HUMANOID_RIGHTARM);
	if ( !weaponarmNode ) { return Step::STOP; }
	const Entity* weaponarm = static_cast<Entity*>(weaponarmNode->element);
	limb.pitch = weaponarm->pitch;
	limb.roll = -weaponarm->roll;
	return Step::SKIP;
}

// The double throw and the acid spray.
bool insectoidArm(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
	Entity* entity = &arm;
	Entity* weaponarm = &arm;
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

	if ( my->monsterAttack == MONSTER_POSE_RANGED_WINDUP3 )
	{
		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0;
			createParticleDot(my);
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 5 * PI / 4, false, 0.0);

		if ( my->monsterAttackTime >= 3 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				my->attack(MONSTER_POSE_INSECTOID_DOUBLETHROW, 0, nullptr);
			}
		}
	}
	// vertical throw
	else if ( my->monsterAttack == MONSTER_POSE_INSECTOID_DOUBLETHROW )
	{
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
		else if ( weaponarm->skill[1] == 1 )
		{
			// return to neutral
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 7 * PI / 4, false, 0.0) )
			{
				weaponarm->skill[0] = rightbody->skill[0];
				my->monsterWeaponYaw = 0;
				weaponarm->pitch = rightbody->pitch;
				weaponarm->roll = 0;
				my->monsterArmbended = 0;

				if ( multiplayer != CLIENT && my->monsterSpecialState == INSECTOID_DOUBLETHROW_FIRST )
				{
					my->monsterSpecialState = INSECTOID_DOUBLETHROW_SECOND;
					my->attack(MONSTER_POSE_RANGED_WINDUP3, 0, nullptr);
				}
				else
				{
					my->monsterAttack = 0;
				}
			}
		}
		++my->monsterAttackTime;
	}
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
	{
		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0;
			createParticleDot(my);
			// play casting sound
			playSoundEntityLocal(my, 170, 64);
			// monster scream
			playSoundEntityLocal(my, MONSTER_SPOTSND + 1, 128);
			if ( multiplayer != CLIENT )
			{
				myStats->setEffectActive(EFF_PARALYZED, 1);
				myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 60;
			}
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 5 * PI / 4, false, 0.0);
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 15 * PI / 8, true, 0.1);
			limbAnimateToLimit(my, ANIMATE_WEAPON_YAW, 0.25, 4 * PI / 8, false, 0.0);
		}

		if ( my->monsterAttackTime >= 6 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				my->attack(MONSTER_POSE_MELEE_WINDUP1, 0, nullptr);
			}
		}
	}
	else
	{
		my->handleWeaponArmAttack(entity);
	}
	return true;
}

// The two wings, which beat faster while walking or attacking.
void insectoidWing(Entity& body, Entity& limb, int part, double dist)
{
	Entity* my = &body;
	Entity* entity = &limb;
	if ( part != 12 && part != 13 ) { return; }
	node_t* torsoNode = list_Node(&my->children, LIMB_HUMANOID_TORSO);
	const Entity* torso = torsoNode ? static_cast<Entity*>(torsoNode->element) : nullptr;
	if ( part == 12 )
	{
		entity->focalx = limbs[INSECTOID][11][0];
		entity->focaly = limbs[INSECTOID][11][1];
		entity->focalz = limbs[INSECTOID][11][2];
		entity->flags[INVISIBLE] = true;

		entity->flags[INVISIBLE] = my->flags[INVISIBLE];
		entity->sprite = my->sprite == 1057 ? 1061 : 750;
		if ( torso && torso->sprite != 727 && torso->sprite != 761 && torso->sprite != 458 && torso->sprite != 1060 )
		{
			// wearing armor, offset more.
			entity->x -= 2.25 * cos(my->yaw);
			entity->y -= 2.25 * sin(my->yaw);
		}
		else
		{
			entity->x -= 1.5 * cos(my->yaw);
			entity->y -= 1.5 * sin(my->yaw);
		}
		bool moving = false;
		if ( fabs(my->vel_x) > 0.1 || fabs(my->vel_y) > 0.1 )
		{
			moving = true;
		}

		if ( entity->skill[0] == 0 )
		{
			if ( moving )
			{
				entity->fskill[0] += std::min(dist * INSECTOIDWALKSPEED, 2.f * INSECTOIDWALKSPEED); // move proportional to move speed
			}
			else if ( my->monsterAttack != 0 )
			{
				entity->fskill[0] += INSECTOIDWALKSPEED; // move fixed speed when attacking if stationary
			}
			else
			{
				entity->fskill[0] += 0.01; // otherwise move slow idle
			}

			if ( entity->fskill[0] > PI / 3 || ((!moving || my->monsterAttack != 0) && entity->fskill[0] > PI / 5) )
			{
				// switch direction if angle too great, angle is shorter if attacking or stationary
				entity->skill[0] = 1;
			}
		}
		else // reverse of the above
		{
			if ( moving )
			{
				entity->fskill[0] -= std::min(dist * INSECTOIDWALKSPEED, 2.f * INSECTOIDWALKSPEED);
			}
			else if ( my->monsterAttack != 0 )
			{
				entity->fskill[0] -= INSECTOIDWALKSPEED;
			}
			else
			{
				entity->fskill[0] -= 0.007;
			}

			if ( entity->fskill[0] < -PI / 32 )
			{
				entity->skill[0] = 0;
			}
		}
		entity->yaw += entity->fskill[0];
		return;
	}
	node_t* leftWing = list_Node(&my->children, 12);
	const Entity* additionalLimb = leftWing ? static_cast<Entity*>(leftWing->element) : nullptr;
	entity->focalx = limbs[INSECTOID][12][0];
	entity->focaly = limbs[INSECTOID][12][1];
	entity->focalz = limbs[INSECTOID][12][2];
	entity->flags[INVISIBLE] = true;
	entity->flags[INVISIBLE] = my->flags[INVISIBLE];
	entity->sprite = my->sprite == 1057 ? 1062 : 751;
	if ( additionalLimb ) // follow the yaw of the previous limb.
	{
		entity->yaw -= additionalLimb->fskill[0];
	}
	if ( torso && torso->sprite != 727 && torso->sprite != 761 && torso->sprite != 458 && torso->sprite != 1060 )
	{
		// wearing armor, offset more.
		entity->x -= 2.25 * cos(my->yaw);
		entity->y -= 2.25 * sin(my->yaw);
	}
	else
	{
		entity->x -= 1.5 * cos(my->yaw);
		entity->y -= 1.5 * sin(my->yaw);
	}
}
}

void insectoidMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// The walk, stance and dressing are "motion" in definitions/bodies/insectoid.json.
	Overhaul::Motions::Hooks hooks;
	hooks.root = insectoidHead;
	hooks.step = insectoidStep;
	hooks.weaponArm = insectoidArm;
	hooks.extra = insectoidWing;
	Overhaul::Motions::humanoid(my, myStats, dist, INSECTOID, hooks);
}

bool Entity::insectoidCanWieldItem(const Item& item) const
{
	Stat* myStats = getStats();
	if ( !myStats )
	{
		return false;
	}

	switch ( itemCategory(&item) )
	{
		case WEAPON:
			return true;
		case POTION:
			return false;
		case THROWN:
			return true;
		case ARMOR:
		{ //Little baby compiler stop whining, wah wah.
			int equipType = checkEquipType(&item);
			if ( equipType == TYPE_HAT || equipType == TYPE_HELM )
			{
				return false; //No can wear hats, because antennae.
			}
			return true; //Can wear all other armor.
		}
		default:
			return false;
	}

	return false;
}

void Entity::insectoidChooseWeapon(const Entity* target, double dist)
{
	if ( monsterSpecialState != 0 )
	{
		//Holding a weapon assigned from the special attack. Don't switch weapons.
		//messagePlayer()
		return;
	}

	Stat *myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	/*if ( myStats->weapon && (itemCategory(myStats->weapon) == MAGICSTAFF || itemCategory(myStats->weapon) == SPELLBOOK) )
	{
		return;
	}*/

	int specialRoll = -1;
	int bonusFromHP = 0;

	// throwing weapons
	// occurs less often against fellow monsters.
	if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 )
	{
		specialRoll = local_rng.rand() % (40 + 40 * (target != nullptr && target->behavior == &actMonster));
		//messagePlayer(0, "rolled: %d", specialRoll);
		if ( myStats->HP <= myStats->MAXHP * 0.6 )
		{
			bonusFromHP += 1; // +5% chance if on low health
		}
		if ( myStats->HP <= myStats->MAXHP * 0.3 )
		{
			bonusFromHP += 1; // +extra 5% chance if on lower health
		}
		if ( specialRoll < (1 + bonusFromHP) ) // +5% base
		{
			node_t* node = itemNodeInInventory(myStats, -1, THROWN);
			if ( node != nullptr )
			{
				bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
				if ( swapped )
				{
					if ( myStats->weapon->count > 1 )
					{
						monsterSpecialState = INSECTOID_DOUBLETHROW_FIRST + local_rng.rand() % 2; // 50% for double throw.
					}
					else
					{
						monsterSpecialState = INSECTOID_DOUBLETHROW_SECOND;
					}
				}
				return;
			}
		}
	}

	bool inMeleeRange = monsterInMeleeRange(target, dist);

	if ( inMeleeRange )
	{
		//Switch to a melee weapon if not already wielding one. Unless monster special state is overriding the AI.
		if ( !myStats->weapon || !isMeleeWeapon(*myStats->weapon) )
		{
			node_t* weaponNode = getMeleeWeaponItemNodeInInventory(myStats);
			if ( !weaponNode )
			{
				return; //Resort to fists.
			}

			bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false);
			if ( !swapped )
			{
				//Don't return so that monsters will at least equip ranged weapons in melee range if they don't have anything else.
			}
			else
			{
				return;
			}
		}
		else
		{
			return;
		}
	}

	//Switch to a thrown weapon or a ranged weapon.
	if ( !myStats->weapon || isMeleeWeapon(*myStats->weapon) )
	{
		node_t *weaponNode = getRangedWeaponItemNodeInInventory(myStats, true);
		if ( !weaponNode )
		{
			return; //Nothing available
		}
		bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false);
		return;
	}
	return;
}
