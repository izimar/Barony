/*-------------------------------------------------------------------------------

BARONY
File: monster_shadow.cpp
Desc: implements all of the shadow monster's code

Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
See LICENSE for details.

-------------------------------------------------------------------------------*/

#include <string>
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
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "magic/magic.hpp"
#include "prng.hpp"
#include "interface/consolecommand.hpp"
#include "scores.hpp"

static ConsoleVariable<bool> cvar_spawnArtemisia("/spawn_artemisia", false);

void initShadow(Entity* my, Stat* myStats)
{
	node_t* node;
	my->monsterShadowDontChangeName = 0; //By default, it does.
	if ( myStats && strcmp(myStats->name, "") != 0 )
	{
		my->monsterShadowDontChangeName = 1; //User set a name.
	}

	my->flags[BURNABLE] = true;
	my->initMonster(481);
	my->z = -1;

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, SHADOW);
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
			if ( !strncmp(map.name, "Underworld", 10) && currentlevel <= 7 && my->monsterStoreType == 0 )
			{
				my->monsterStoreType = 2;
			}
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			const bool boss =
			    rng.rand() % 50 == 0 &&
			    !my->flags[USERFLAG2] &&
			    !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS];

			// boss variants
			if ( *cvar_spawnArtemisia || (my->monsterStoreType == 1 && !my->flags[USERFLAG2]) )
			{
				myStats->setAttribute("special_npc", "artemisia");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
				myStats->sex = FEMALE;
				my->monsterShadowDontChangeName = 1;
				myStats->weapon = newItem(ARTIFACT_BOW, WORN, 0, 1, rng.rand(), false, nullptr);

				ItemType type = static_cast<ItemType>(QUIVER_SILVER + rng.rand() % 7);
				int amount = 10 + rng.rand() % 11;
				newItem(type, SERVICABLE, 0, amount, ITEM_GENERATED_QUIVER_APPEARANCE, true, &myStats->inventory);

				type = static_cast<ItemType>(QUIVER_SILVER + rng.rand() % 7);
				amount = 10 + rng.rand() % 11;
				newItem(type, SERVICABLE, 0, amount, ITEM_GENERATED_QUIVER_APPEARANCE, true, &myStats->inventory);
			}
			else if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0 )
			{
				myStats->setAttribute("special_npc", "baratheon"); //Long live the king, who commands his grue army.
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
				myStats->sex = MALE;
				my->monsterShadowDontChangeName = 1; //Special monsters don't change their name either.
				myStats->GOLD = 1000;
				myStats->RANDOM_GOLD = 500;
				myStats->LVL = 50; // >:U
				newItem(MASK_PHANTOM, static_cast<Status>(WORN + rng.rand() % 3), -2 + rng.rand() % 5, 1, rng.rand(), false, &myStats->inventory);
			}
			else if ( my->monsterStoreType == 2 )
			{
				myStats->HP = std::min(myStats->HP, 120);
				myStats->MAXHP = myStats->HP;
				myStats->OLDHP = myStats->HP;
			}

			// random effects
			myStats->setEffectActive(EFF_LEVITATING, 1);
			myStats->EFFECTS_TIMERS[EFF_LEVITATING] = 0;

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

														 // count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			// The rolled gear and drops are in lua/builtin/spawn_shadow.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}

	// Which limbs, and their stock models, are in definitions/bodies/shadow.json.
	Overhaul::Bodies::create(*my, myStats, SHADOW, actShadowLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actShadowLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void shadowDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/shadow.json.
	Overhaul::die(*my, SHADOW);
}

#define SHADOWWALKSPEED .05

namespace
{
double shadowPace = 0.0; // how far it moved this tick, for the hooks

using Overhaul::Motions::Step;

// It never stands: it hovers, and drifts down to its height when still.
bool shadowFloats(Entity&) { return true; }

// The hover, and it stares its target down while it casts.
void shadowHover(Entity& body, Stat* myStats)
{
	Entity* my = &body;
	const double dist = shadowPace;
	if ( multiplayer != CLIENT )
	{
		if ( myStats->getEffectActive(EFF_LIFT) )
		{
			my->z = -1.2;
			my->monsterAnimationLimbOvershoot = ANIMATE_OVERSHOOT_NONE;
			my->creatureHandleLiftZ();
		}
		else
		{
			my->creatureHoverZ = 0.0;
			if ( my->monsterAnimationLimbOvershoot == ANIMATE_OVERSHOOT_NONE )
			{
				my->z = -1.2;
				my->monsterAnimationLimbOvershoot = ANIMATE_OVERSHOOT_TO_SETPOINT;
			}
			if ( dist < 0.1 )
			{
				// not moving, float.
				limbAnimateWithOvershoot(my, ANIMATE_Z, 0.005, -2, 0.005, -1.2, ANIMATE_DIR_NEGATIVE);
			}
		}
	}
	if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
	{
		//Always turn to face the target.
		Entity* target = uidToEntity(my->monsterTarget);
		if ( target )
		{
			my->lookAtEntity(*target);
			my->monsterRotate();
		}
	}
}

void shadowHead(Entity& body, Stat* myStats, int bodypart)
{
	Entity* my = &body;
	if ( multiplayer != CLIENT && bodypart == 1 )
	{
		// sleeping
		if ( myStats->getEffectActive(EFF_ASLEEP) )
		{
			//my->z = 2.5;
			my->pitch = PI / 4;
		}
		if ( my->monsterAttack != MONSTER_POSE_MAGIC_WINDUP3 )
		{
			if ( my->pitch >= 0 && my->pitch < PI )
			{
				limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 0, false, 0.0);
			}
			else
			{
				limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0, false, 0.0);
			}
		}
	}
}

// The left arm follows the right in a mimicked cast; the right leg and left arm otherwise trail.
Step shadowStep(Entity& body, Entity& limb, int bodypart)
{
	Entity* my = &body;
	Entity* entity = &limb;
	const double dist = shadowPace;
	node_t* node = list_Node(&my->children, bodypart);
	const bool casting = (body.monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 || body.monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 || body.monsterAttack == MONSTER_POSE_MAGIC_WINDUP1 || body.monsterAttack == MONSTER_POSE_MAGIC_WINDUP2 || (body.monsterAttack == MONSTER_POSE_MAGIC_CAST1));
	if ( bodypart == LIMB_HUMANOID_LEFTARM )
	{
		if ( casting )
		{
			// leftarm follows the right arm during special mimic attack
			// will not work when shield is visible
			// else animate normally.
			node_t* shieldNode = list_Node(&my->children, 8);
			if ( shieldNode )
			{
				Entity* shield = (Entity*)shieldNode->element;
				if ( shield->flags[INVISIBLE] )
				{
					Entity* weaponarm = nullptr;
					node_t* weaponarmNode = list_Node(&my->children, LIMB_HUMANOID_RIGHTARM);
					if ( weaponarmNode )
					{
						weaponarm = (Entity*)weaponarmNode->element;
					}
					else
					{
						return Step::STOP;
					}
					entity->pitch = weaponarm->pitch;
					entity->roll = -weaponarm->roll;
				}
			}
			return Step::SKIP;
		}
	}
	if ( bodypart == LIMB_HUMANOID_RIGHTLEG )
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
			return Step::STOP;
		}

		node_t* shieldNode = list_Node(&my->children, 8);
		if ( shieldNode )
		{
			Entity* shield = (Entity*)shieldNode->element;
			if ( dist > 0.1 && (bodypart != LIMB_HUMANOID_LEFTARM || shield->sprite == 0) )
			{
				// walking to destination
				if ( !rightbody->skill[0] )
				{
					entity->pitch -= dist * SHADOWWALKSPEED / 2.0;
					if ( entity->pitch < 0 )
					{
						entity->pitch = 0;
						if ( bodypart == LIMB_HUMANOID_RIGHTLEG )
						{
							entity->skill[0] = 1;
						}
					}
				}
				else
				{
					entity->pitch += dist * SHADOWWALKSPEED / 2.0;
					if ( entity->pitch > 3 * PI / 8.0 )
					{
						entity->pitch = 3 * PI / 8.0;
						if ( bodypart == LIMB_HUMANOID_RIGHTLEG )
						{
							entity->skill[0] = 0;
						}
					}
				}
			}
			else
			{
				// coming to a stop
				if ( entity->pitch < PI / 4 )
				{
					entity->pitch += 1 / fmax(dist * .1, 10.0);
					if ( entity->pitch > PI / 4 )
					{
						entity->pitch = PI / 4;
					}
				}
				else if ( entity->pitch > PI / 4 )
				{
					entity->pitch -= 1 / fmax(dist * .1, 10.0);
					if ( entity->pitch < PI / 4 )
					{
						entity->pitch = PI / 4;
					}
				}
			}
		}
	}
	else
	{
		my->humanoidAnimateWalk(entity, node, bodypart, SHADOWWALKSPEED, dist, 0.4);
	}

	return Step::SKIP;
}

// Holding a shield out, its left arm also turns as it casts.
void shadowHolds(Entity& body, Entity& limb, int bodypart)
{
	if ( bodypart != LIMB_HUMANOID_LEFTARM ) { return; }
	Entity* my = &body;
	Entity* entity = &limb;
	// The arm's own turn while it casts.
	if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 || my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
	{
		entity->yaw -= MONSTER_WEAPONYAW;
	}
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP1 )
	{
		node_t* arm = list_Node(&my->children, LIMB_HUMANOID_RIGHTARM);
		if ( arm ) { entity->yaw += (my->yaw - static_cast<Entity*>(arm->element)->yaw); }
	}
}

Step shadowLeftLeg(Entity& body, Entity& limb, int bodypart)
{
	if ( bodypart != LIMB_HUMANOID_LEFTLEG ) { return Step::WALK; }
	Entity* my = &body;
	Entity* entity = &limb;
	const double dist = shadowPace;
	if ( bodypart != LIMB_HUMANOID_RIGHTARM || (my->monsterAttack == 0 && my->monsterAttackTime == 0) )
	{
		if ( dist > 0.1 )
		{
			if ( entity->skill[0] )
			{
				entity->pitch -= dist * SHADOWWALKSPEED / 2.0;
				if ( entity->pitch < 0 )
				{
					entity->skill[0] = 0;
					entity->pitch = 0;
				}
			}
			else
			{
				entity->pitch += dist * SHADOWWALKSPEED / 2.0;
				if ( entity->pitch > 3 * PI / 8.0 )
				{
					entity->skill[0] = 1;
					entity->pitch = 3 * PI / 8.0;
				}
			}
		}
		else
		{
			if ( entity->pitch < PI / 4 )
			{
				entity->pitch += 1 / fmax(dist * .1, 10.0);
				if ( entity->pitch > PI / 4 )
				{
					entity->pitch = PI / 4;
				}
			}
			else if ( entity->pitch > PI / 4 )
			{
				entity->pitch -= 1 / fmax(dist * .1, 10.0);
				if ( entity->pitch < PI / 4 )
				{
					entity->pitch = PI / 4;
				}
			}
		}
	}

	return Step::SKIP;
}

// Its shield hangs from the arm's turn, with its own flame.
void shadowShield(Entity& body, Entity& shield, Entity* shieldarm)
{
	Entity* my = &body;
	Entity* entity = &shield;
	Entity* entity2 = nullptr;
	if ( !shieldarm ) { return; }
				entity->x -= 2.5 * cos(my->yaw + PI / 2) + .20 * cos(my->yaw);
				entity->y -= 2.5 * sin(my->yaw + PI / 2) + .20 * sin(my->yaw);
				entity->z += 2.5;
				entity->yaw = shieldarm->yaw;
				entity->roll = 0;
				entity->pitch = 0;
				if ( entity->sprite == items[TOOL_LANTERN].index )
				{
				    entity->z += 2;
				}
	            if ( flickerLights || my->ticks % TICKS_PER_SECOND == 1 )
	            {
				    if ( entity->sprite == items[TOOL_TORCH].index )
				    {
					    entity2 = spawnFlame(entity, SPRITE_FLAME);
					    entity2->x += 2 * cos(entity->yaw);
					    entity2->y += 2 * sin(entity->yaw);
					    entity2->z -= 2;
				    }
				    else if ( entity->sprite == items[TOOL_CRYSTALSHARD].index )
				    {
					    /*entity2 = spawnFlame(entity, SPRITE_CRYSTALFLAME);
					    entity2->x += 2 * cos(entity->yaw);
					    entity2->y += 2 * sin(entity->yaw);
					    entity2->z -= 2;*/
				    }
				    else if ( entity->sprite == items[TOOL_LANTERN].index )
				    {
					    entity2 = spawnFlame(entity, SPRITE_FLAME);
					    entity2->x += 2 * cos(entity->yaw);
					    entity2->y += 2 * sin(entity->yaw);
					    entity2->z += 1;
				    }
				}
				if ( MONSTER_SHIELDYAW > PI / 32 )
				{
					if ( entity->sprite != items[TOOL_TORCH].index && entity->sprite != items[TOOL_LANTERN].index && entity->sprite != items[TOOL_CRYSTALSHARD].index )
					{
						// shield, so rotate a little.
						entity->roll += PI / 64;
					}
					else
					{
						entity->x += 0.25 * cos(my->yaw);
						entity->y += 0.25 * sin(my->yaw);
						entity->pitch += PI / 16;
						if ( entity2 )
						{
							entity2->x += 0.75 * cos(shieldarm->yaw);
							entity2->y += 0.75 * sin(shieldarm->yaw);
						}
					}
				}
}

// Teleporting, striking from the shadows and mimicked casts, else the usual attacks.
bool shadowArm(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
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

	if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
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
			playSoundEntityLocal(my, MONSTER_SPOTSND, 128);
			if ( multiplayer != CLIENT )
			{
				// freeze in place.
				myStats->setEffectActive(EFF_PARALYZED, 1);
				myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 100;
			}
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 5 * PI / 4, false, 0.0);
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 14 * PI / 8, true, 0.1);
			limbAnimateToLimit(my, ANIMATE_WEAPON_YAW, 0.25, 1 * PI / 8, false, 0.0);
		}

		if ( my->monsterAttackTime >= 3 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				// cast spell on target.
				Entity* target = uidToEntity(my->monsterTarget);
				if ( target )
				{
					Entity* spellEntity = createParticleSapCenter(my, target, SHADOW_SPELLCAST, 624, 624);
					if ( spellEntity )
					{
						playSoundEntity(target, 251, 128); // play sound on hit target.
					}
					my->attack(MONSTER_POSE_SPECIAL_WINDUP1, 0, nullptr);
					my->shadowTeleportToTarget(target, 7);
					my->setEffect(EFF_INVISIBLE, true, TICKS_PER_SECOND * 10, true);
				}
			}
		}
	}
	else if ( my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
	{
		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->skill[1] = 0;
		}

		if ( weaponarm->skill[1] == 0 && my->monsterAttackTime > 2 * ANIMATE_DURATION_WINDUP )
		{
			// swing and flare out arm.
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, 0.25, 1 * PI / 4, false, 0.0) && limbAnimateToLimit(weaponarm, ANIMATE_ROLL, -0.1, 30 * PI / 16, false, 0.0) )
			{
				weaponarm->skill[1] = 1;
			}
		}
		else if ( weaponarm->skill[1] == 1 )
		{
			// return to neutral pitch.
			limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 0, false, 0.0);
		}
		if ( my->monsterAttackTime >= 4 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			weaponarm->skill[0] = rightbody->skill[0];
			weaponarm->pitch = rightbody->pitch;
			weaponarm->roll = 0;
			my->monsterWeaponYaw = 0;
			my->monsterArmbended = 0;
			my->monsterAttack = 0;
			Entity* leftarm = nullptr;
			node_t* leftarmNode = list_Node(&my->children, LIMB_HUMANOID_LEFTARM);
			if ( leftarmNode )
			{
				leftarm = (Entity*)leftarmNode->element;
				leftarm->roll = 0;
			}
		}
	}
	// vertical chop attack
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_CAST1 )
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
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 7 * PI / 4, false, 0.0) )
			{
				weaponarm->skill[0] = rightbody->skill[0];
				my->monsterWeaponYaw = 0;
				weaponarm->pitch = rightbody->pitch;
				weaponarm->roll = 0;
				my->monsterArmbended = 0;
				my->monsterAttack = 0;
				Entity* leftarm = nullptr;
				// set leftbody to right leg.
				node_t* leftarmNode = list_Node(&my->children, LIMB_HUMANOID_RIGHTLEG);
				if ( leftarmNode )
				{
					leftarm = (Entity*)leftarmNode->element;
					leftarm->pitch = PI / 16;
					leftarm->roll = 0;
				}
				else
				{
					return false;
				}
			}
		}
	}
	else
	{
		my->handleWeaponArmAttack(weaponarm);
	}

	return true;
}
}

void shadowMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// The models and stride are "motion" in definitions/bodies/shadow.json, the limbs' places its "mounts".
	shadowPace = dist;
	Overhaul::Motions::Hooks hooks;
	hooks.frozen = shadowFloats;
	hooks.before = shadowHover;
	hooks.root = shadowHead;
	hooks.step = shadowStep;
	hooks.sideStep = shadowLeftLeg;
	hooks.weaponArm = shadowArm;
	hooks.bentArm = shadowHolds;
	hooks.shield = shadowShield;
	Overhaul::Motions::humanoid(my, myStats, dist, SHADOW, hooks);
}

void Entity::shadowSpecialAbility(bool initialMimic)
{
	//1. Turn invisible.
	//2. Mimic target's weapon & shield (only on initial cast).
	//3. Random chance to mimic other things.
	//4. Teleport to target.

	Stat *myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	Entity *target = uidToEntity(monsterTarget);
	if ( !target )
	{
		//messagePlayer(clientnum, "Shadow's target deaded!");
		monsterReleaseAttackTarget();
		return;
	}

	Stat* targetStats = target->getStats();
	if ( !targetStats )
	{
		monsterReleaseAttackTarget(true); //Force get rid of the target since it has no stats -- it's useless to us!
		return;
	}

	//1. Turn invisible.
	//myStats->setEffectActive(EFF_INVISIBLE, 1);
	//myStats->EFFECTS_TIMERS[EFF_INVISIBLE] = 0; //Does not deactivate until it attacks.
	//messagePlayer(clientnum, "Turned invisible!");

	int numSpellsToMimic = 2;
	int numSkillsToMimic = 3;

	//2. Copy target's weapon & shield on initial activation of this ability only.
	if ( initialMimic )
	{
		if ( !monsterShadowDontChangeName )
		{
			std::string newName = "Shadow of ";
			if ( strcmp(targetStats->name, "") != 0 )
			{
				newName += targetStats->name;
			}
			else
			{
				newName += monstertypename[targetStats->type];
			}
			strcpy(myStats->name, newName.c_str());
		}

		monsterShadowInitialMimic = 0;
		//messagePlayer(clientnum, "[DEBUG: Entity::shadowSpecialAbility() ] Initial mimic.");
		//TODO: On initial mimic, need to reset some the tracking info on what's already been mimic'ed.
		//Such as dropping already equipped items.
		bool shadowAlreadyStartedWithWeapon = (myStats->weapon != nullptr);
		if ( !shadowAlreadyStartedWithWeapon )
		{
			if ( itemCategory(myStats->weapon) == SPELLBOOK )
			{
				//Don't want to drop spellbooks, though. Then the shadow would lose the spell.
				addItemToMonsterInventory(myStats->weapon);
				myStats->weapon = nullptr;
			}
			else
			{
				dropItemMonster(myStats->weapon, this, myStats);
			}
		}
		dropItemMonster(myStats->shield, this, myStats);

		//Skills do not get reset.
		//Attributes do not get reset.
		//Spells do not get reset.

		//On initial mimic, copy best melee weapon and shield from target's hands or inventory.
		Item *bestMeleeWeapon = target->getBestMeleeWeaponIHave();
		Item *bestShield = target->getBestShieldIHave();

		if ( bestMeleeWeapon && !shadowAlreadyStartedWithWeapon )
		{
			Item* wieldedCopy = new Item();
			copyItem(wieldedCopy, bestMeleeWeapon);
			wieldedCopy->appearance = MONSTER_ITEM_UNDROPPABLE_APPEARANCE;
			monsterEquipItem(*wieldedCopy, &myStats->weapon);
		}

		if ( bestShield )
		{
			Item* wieldedCopy = new Item();
			copyItem(wieldedCopy, bestShield);
			wieldedCopy->appearance = MONSTER_ITEM_UNDROPPABLE_APPEARANCE;
			monsterEquipItem(*wieldedCopy, &myStats->shield);
		}

		//On initial mimic, copy more spells & skills.
		numSkillsToMimic += local_rng.rand()%3 + 1;
		numSpellsToMimic += local_rng.rand()%3 + 1;

		if ( target->behavior == actPlayer )
		{
			messagePlayer(target->skill[2], MESSAGE_HINT, Language::get(2516));
		}
	}
	else
	{
		if ( target->behavior == actPlayer )
		{
			messagePlayer(target->skill[2], MESSAGE_HINT, Language::get(2517));
		}
	}

	{
		Sint32 targetSTR = statGetSTR(targetStats, target);
		Sint32 mySTR = myStats->STR;
		if ( targetSTR > mySTR )
		{
			int diff = targetSTR - mySTR;
			myStats->STR += diff / 5;
		}
	}

	{
		Sint32 targetDEX = statGetDEX(targetStats, target);
		Sint32 myDEX = myStats->DEX;
		if ( targetDEX > myDEX )
		{
			int diff = targetDEX - myDEX;
			myStats->DEX += diff / 5;
		}
	}

	//3. Random chance to mimic other things.
	//Mimic target's skills (proficiencies).
	//First, get proficiencies to mimic:
	std::vector<int> skillsCanMimic;
	for ( int i = 0; i < NUMPROFICIENCIES; ++i )
	{
		if ( targetStats->getModifiedProficiency(i) > myStats->getProficiency(i) )
		{
			//Target is better, can mimic this proficiency.
			skillsCanMimic.push_back(i);
		}
	}
	//Now choose a random skill and copy it over.
	for ( int skillsMimicked = 0; skillsCanMimic.size() && skillsMimicked < numSkillsToMimic; ++skillsMimicked )
	{
		int choosen = local_rng.rand()%skillsCanMimic.size();
		myStats->setProficiency(skillsCanMimic[choosen], targetStats->getModifiedProficiency(skillsCanMimic[choosen]));

		//messagePlayer(clientnum, "DEBUG: Shadow mimicked skill %d.", skillsCanMimic[choosen]);
		skillsCanMimic.erase(skillsCanMimic.begin() + choosen); //No longer an eligible skill.
	}

	//Mimick spells.
	//First, search the target's inventory for spells the shadow likes.
	//For a player, it searches for the spell item.
	//For a monster, it searches for spellbooks (since monsters don't learn spells the normal way.
	std::vector<int> spellsCanMimic; //Array of spell IDs.
	if ( target->behavior == actMonster && itemCategory(targetStats->weapon) == SPELLBOOK )
	{
		int spellID = getSpellIDFromSpellbook(targetStats->weapon->type);
		if ( spellID != SPELL_NONE && shadowCanMimickSpell(spellID) && !monsterHasSpellbook(getSpellIDFromSpellbook(targetStats->weapon->type)) )
		{
			spellsCanMimic.push_back(spellID);
		}
	}
	for ( node_t* node = targetStats->inventory.first; node; node = node->next)
	{
		Item* item = static_cast<Item*>(node->element);
		if ( !item )
		{
			continue;
		}

		if ( target->behavior == actPlayer )
		{
			//Search player's inventory for the special spell item.
			if ( itemCategory(item) != SPELL_CAT )
			{
				continue;
			}

			spell_t *spell = getSpellFromItem(target->skill[2], item, false); //Do not free or delete this.
			if ( !spell )
			{
				continue;
			}

			int spellbookType = getSpellbookFromSpellID(spell->ID);
			if ( spellbookType == WOODEN_SHIELD )
			{
				continue;
			}
			Item* spellbook = newItem(static_cast<ItemType>(spellbookType), static_cast<Status>(DECREPIT), 0, 1, local_rng.rand(), true, nullptr);
			if ( !spellbook )
			{
				continue;
			}

			if ( shadowCanMimickSpell(spell->ID) && !monsterHasSpellbook(getSpellIDFromSpellbook(spellbook->type)) )
			{
				spellsCanMimic.push_back(spell->ID);
			}

			free(spellbook);
		}
		else
		{
			//Search monster's inventory for spellbooks.
			if ( itemCategory(item) != SPELLBOOK )
			{
				continue;
			}

			spell_t *spell = getSpellFromID(getSpellIDFromSpellbook(item->type));

			if ( shadowCanMimickSpell(spell->ID) && !monsterHasSpellbook(getSpellIDFromSpellbook(item->type)) )
			{
				spellsCanMimic.push_back(spell->ID);
			}
		}
	}
	//Now randomly choose & copy over a spell.
	for ( int spellsMimicked = 0; spellsCanMimic.size() && spellsMimicked < numSkillsToMimic; ++spellsMimicked )
	{
		int choosen = local_rng.rand()%spellsCanMimic.size();

		int spellbookType = getSpellbookFromSpellID(spellsCanMimic[choosen]);
		if ( spellbookType == WOODEN_SHIELD )
		{
			continue;
		}
		Item* spellbook = newItem(static_cast<ItemType>(spellbookType), static_cast<Status>(DECREPIT), 0, 1, local_rng.rand(), true, nullptr);
		if ( !spellbook )
		{
			continue;
		}

		if ( spellbook )
		{
			spellbook->appearance = MONSTER_ITEM_UNDROPPABLE_APPEARANCE;
			addItemToMonsterInventory(spellbook);

			//TODO: Delete debug.
			spell_t* spell = getSpellFromID(getSpellIDFromSpellbook(spellbook->type));
			//messagePlayer(clientnum, "DEBUG: Shadow mimicked spell %s.", spell->getSpellName());
		}

		spellsCanMimic.erase(spellsCanMimic.begin() + choosen); //No longer an eligible spell.
	}

	//shadowTeleportToTarget(target);
}

bool Entity::shadowCanMimickSpell(int spellID)
{
	switch ( spellID )
	{
		case SPELL_FORCEBOLT:
		case SPELL_MAGICMISSILE:
		case SPELL_COLD:
		case SPELL_FIREBALL:
		case SPELL_LIGHTNING:
		case SPELL_SLEEP:
		case SPELL_CONFUSE:
		case SPELL_SLOW:
		case SPELL_STONEBLOOD:
		case SPELL_BLEED:
		case SPELL_ACID_SPRAY:
			return true;
		default:
			return false;
	}
}

void Entity::shadowTeleportToTarget(const Entity* target, int range)
{
	Entity* spellTimer = createParticleTimer(this, 60, 625);
	spellTimer->particleTimerPreDelay = 20; // wait 20 ticks before animation.
	spellTimer->particleTimerEndAction = PARTICLE_EFFECT_SHADOW_TELEPORT; // teleport behavior of timer.
	spellTimer->particleTimerEndSprite = 625; // sprite to use for end of timer function.
	spellTimer->particleTimerCountdownAction = 1;
	spellTimer->particleTimerCountdownSprite = 625;
	if ( target != nullptr )
	{
		spellTimer->particleTimerTarget = static_cast<Sint32>(target->getUID()); // get the target to teleport around.
	}
	spellTimer->particleTimerVariable1 = range; // distance of teleport in tiles
	if ( multiplayer == SERVER )
	{
		serverSpawnMiscParticles(this, PARTICLE_EFFECT_SHADOW_TELEPORT, 625);
	}
}

void Entity::shadowChooseWeapon(const Entity* target, double dist)
{
	if ( monsterSpecialState != 0 )
	{
		//Holding a weapon assigned from the special attack. Don't switch weapons.
		//messagePlayer(clientnum, "Shadow not choosing.");
		// handle idle teleporting to target
		if ( monsterSpecialState == SHADOW_TELEPORT_ONLY && monsterSpecialTimer == 0 )
		{
			monsterSpecialState = 0;
			serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
		}
		return;
	}
}




