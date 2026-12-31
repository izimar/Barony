/*-------------------------------------------------------------------------------

	BARONY
	File: monster_goatman.cpp
	Desc: implements all of the goatman monster's code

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
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "prng.hpp"
#include "scores.hpp"
#include "mod_tools.hpp"

real_t getNormalHeightMonsterD(Entity& my)
{
	if ( my.sprite == 1514 || my.sprite == 1515 )
	{
		return 2.5;
	}
	return -0.0;
}

void initMonsterD(Entity* my, Stat* myStats)
{
	if ( !my )
	{
		return;
	}
	node_t* node;
	bool spawnedBoss = false;

	my->flags[BURNABLE] = true;
	//my->initMonster(1485);
	my->initMonster(1514);
	my->z = getNormalHeightMonsterD(*my);

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, DRYAD);
	}

	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
		    if (myStats->sex == FEMALE)
		    {
		        my->sprite = Overhaul::femaleModel(DRYAD);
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
			//const bool boss =
			//    rng.rand() % 50 == 0 &&
			//    !my->flags[USERFLAG2] &&
			//    !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS];
			//if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0 )
			//{
			//	myStats->setAttribute("special_npc", "gharbad");
			//	strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
			//	my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
			//	myStats->sex = MALE;
			//	myStats->STR += 10;
			//	myStats->DEX += 2;
			//	myStats->MAXHP += 75;
			//	myStats->HP = myStats->MAXHP;
			//	myStats->OLDHP = myStats->MAXHP;
			//	myStats->CHR = -1;
			//	spawnedBoss = true;
			//	//TODO: Boss stats

			//	//Spawn in potions.
			//	int end = rng.rand()%NUM_GOATMAN_BOSS_GHARBAD_POTIONS + 5;
			//	for ( int i = 0; i < end; ++i )
			//	{
			//		switch ( rng.rand()%10 )
			//		{
			//			case 0:
			//			case 1:
			//			case 2:
			//			case 3:
			//			case 4:
			//			case 5:
			//			case 6:
			//			case 7:
			//			case 8:
			//				newItem(POTION_BOOZE, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
			//				break;
			//			case 9:
			//				newItem(POTION_HEALING, EXCELLENT, 0, 1, rng.rand(), false, &myStats->inventory);
			//				break;
			//			default:
			//				printlog("Tried to spawn goatman boss \"Gharbad\" invalid potion.");
			//				break;
			//		}
			//	}

			//	newItem(CRYSTAL_SHURIKEN, EXCELLENT, 1 + rng.rand()%1, rng.rand()%NUM_GOATMAN_BOSS_GHARBAD_THROWN_WEAPONS + 2, rng.rand(), true, &myStats->inventory);
			//}

			// random effects
			/*if ( rng.rand() % 8 == 0 )
			{
				my->setEffect(EFF_ASLEEP, true, 1800 + rng.rand() % 1800, false);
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

			// The rolled gear and drops are in lua/builtin/spawn_dryad.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}

	// Which limbs, and their stock models, are in definitions/bodies/dryad.json.
	Overhaul::Bodies::create(*my, myStats, DRYAD, actMonsterDLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actMonsterDLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void monsterDDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/dryad.json.
	Overhaul::die(*my, DRYAD);
}

#define MONSTER_DWALKSPEED .13

namespace
{
// Its head comes back level except while it casts.
void dryadHead(Entity& body, Stat*, int bodypart)
{
	if ( body.monsterAttack != MONSTER_POSE_RANGED_WINDUP3 && bodypart == 1 && multiplayer != CLIENT )
	{
		limbAnimateToLimit(&body, ANIMATE_PITCH, 0.1, 0, false, 0.0);
	}
}

// The casting windups, else the usual attacks.
bool dryadArm(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
	Entity* weaponarm = &arm;
	if ( my->monsterAttack == MONSTER_POSE_RANGED_WINDUP3 )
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
			playSoundEntityLocal(my, 170, 32);
			createParticleDot(my);
			if ( multiplayer != CLIENT )
			{
				myStats->setEffectActive(EFF_PARALYZED, 1);
				myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 40;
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

		if ( my->monsterAttackTime >= 8 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				my->attack(MONSTER_POSE_MAGIC_WINDUP3, 0, nullptr);
			}
		}
	}
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
	{
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterAttackTime == 1 )
			{
				int spellID = SPELL_LIGHTNING_BOLT;

				if ( my->monsterSpecialState == MONSTER_D_SPECIAL_CAST3 )
				{
					real_t oldYaw = my->yaw;
					real_t dist = 100.0;
					if ( Entity* target = uidToEntity(my->monsterTarget) )
					{
						real_t tangent = atan2(target->y - my->y,
							target->x - my->x);
						my->yaw = tangent;
						dist = entityDist(my, target);
					}

					if ( dist < TOUCHRANGE )
					{
						if ( floorMagicCreateRoots(my->x, my->y, my, 0, SPELL_ROOTS, 5 * TICKS_PER_SECOND, PARTICLE_TIMER_ACTION_ROOTS1) )
						{
							spawnMagicEffectParticles(my->x, my->y, my->z, 171);
							playSoundEntity(my, 171, 128);
						}
					}
					else
					{
						if ( floorMagicCreateRoots(my->x, my->y, my, 0, SPELL_ROOTS, 5 * TICKS_PER_SECOND, PARTICLE_TIMER_ACTION_ROOTS_PATH) )
						{
							spawnMagicEffectParticles(my->x, my->y, my->z, 171);
							playSoundEntity(my, 171, 128);
						}
					}
					my->yaw = oldYaw;
				}
				else
				{
					bool setProps = false;
					CastSpellProps_t props;
					if ( my->monsterSpecialState == MONSTER_D_SPECIAL_CAST2 )
					{
						spellID = SPELL_KINETIC_PUSH;
						setProps = props.setToMonsterCast(my, spellID);
					}
					if ( !setProps )
					{
						switch ( local_rng.rand() % 3 )
						{
						case 0:
							spellID = SPELL_LIGHTNING_BOLT;
							break;
						case 1:
							spellID = SPELL_DISRUPT_EARTH;
							break;
						case 2:
							spellID = SPELL_SLAM;
							break;
						default:
							break;
						}
						setProps = props.setToMonsterCast(my, spellID);
					}

					if ( setProps )
					{
						castSpell(my->getUID(), getSpellFromID(spellID), true, false, false, &props);
						/*if ( spellID == SPELL_ROOTS )
						{
							my->setEffect(EFF_ROOTED, true, 5 * TICKS_PER_SECOND, false);
						}*/
					}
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
		my->handleWeaponArmAttack(&arm);
	}
	return true;
}

// The short kinds sit lower on their feet and cast as small creatures do.
void dryadShape(Entity& body, Stat*)
{
	if ( body.sprite == 1514 || body.sprite == 1515 )
	{
		body.focalz = limbs[DRYAD][0][2] + 0.5;
		body.monsterSpellAnimation = MONSTER_SPELLCAST_SMALL_HUMANOID;
	}
}

// Its caps, leaves and other growths, after the humanoid limbs.
void dryadGrowths(Entity& body, Entity& limb, int bodypart, double dist)
{
	Entity* my = &body;
	Entity* entity = &limb;
	Stat* myStats = multiplayer != CLIENT ? my->getStats() : nullptr;
	const bool wearingring = myStats
		&& ((myStats->ring != nullptr && myStats->ring->type == RING_INVISIBILITY)
			|| (myStats->cloak != nullptr && myStats->cloak->type == CLOAK_INVISIBILITY));
	node_t* firstNode = list_Node(&my->children, 12);
	Entity* additionalLimb = firstNode ? static_cast<Entity*>(firstNode->element) : nullptr;
	node_t* helmetNode = list_Node(&my->children, LIMB_HUMANOID_HELMET);
	Entity* helmet = helmetNode ? static_cast<Entity*>(helmetNode->element) : nullptr;
	switch ( bodypart )
	{
	case 12:
	{
		entity->focalx = limbs[DRYAD][11][0];
		entity->focaly = limbs[DRYAD][11][1];
		entity->focalz = limbs[DRYAD][11][2];
		entity->x += limbs[DRYAD][12][0] * cos(my->yaw + PI / 2) + limbs[DRYAD][12][1] * cos(my->yaw);
		entity->y += limbs[DRYAD][12][0] * sin(my->yaw + PI / 2) + limbs[DRYAD][12][1] * sin(my->yaw);
		entity->z += limbs[DRYAD][12][2];
		entity->pitch = my->pitch;
		if ( multiplayer != CLIENT )
		{
			entity->sprite = (my->sprite == 1485 || my->sprite == 1514) ? 1501 : 1502;
			if ( myStats->getEffectActive(EFF_INVISIBLE) || wearingring ) //TODO: isInvisible()?
			{
				entity->flags[INVISIBLE] = true;
			}
			else
			{
				entity->flags[INVISIBLE] = false;
			}
			if ( multiplayer == SERVER )
			{
				// update sprites for clients
				if ( entity->ticks >= *cvar_entity_bodypart_sync_tick )
				{
					bool updateBodypart = false;
					if ( entity->skill[10] != entity->sprite )
					{
						entity->skill[10] = entity->sprite;
						updateBodypart = true;
					}
					if ( entity->skill[11] != entity->flags[INVISIBLE] )
					{
						entity->skill[11] = entity->flags[INVISIBLE];
						updateBodypart = true;
					}
					if ( entity->getUID() % (TICKS_PER_SECOND * 10) == ticks % (TICKS_PER_SECOND * 10) )
					{
						updateBodypart = true;
					}
					if ( updateBodypart )
					{
						serverUpdateEntityBodypart(my, bodypart);
					}
				}
			}
		}
		else
		{
			if ( entity->sprite <= 0 )
			{
				entity->flags[INVISIBLE] = true;
			}
		}

		bool moving = false;
		if ( dist > 0.1 )
		{
			moving = true;
		}
		if ( entity->skill[0] == 0 )
		{
			if ( moving )
			{
				entity->fskill[0] += std::min(dist * MONSTER_DWALKSPEED, 0.5 * MONSTER_DWALKSPEED); // move proportional to move speed
			}
			else if ( my->monsterAttack != 0 )
			{
				entity->fskill[0] += 0.5 * MONSTER_DWALKSPEED; // move fixed speed when attacking if stationary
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
				entity->fskill[0] -= std::min(dist * MONSTER_DWALKSPEED, 2.f * MONSTER_DWALKSPEED);
			}
			else if ( my->monsterAttack != 0 )
			{
				entity->fskill[0] -= MONSTER_DWALKSPEED;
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
		//entity->yaw += -entity->fskill[0] / 4;
		entity->pitch -= entity->fskill[0] / 2;
		entity->z -= 0.25 * sin(entity->fskill[0] * 5);
		entity->roll = -entity->fskill[0] / 8;
		entity->scalez = 1.00 + 0.1 * sin(entity->fskill[0]);
	}
		break;
	// head right
	case 13:
	{
		entity->focalx = limbs[DRYAD][13][0];
		entity->focaly = limbs[DRYAD][13][1];
		entity->focalz = limbs[DRYAD][13][2];
		entity->x += limbs[DRYAD][14][0] * cos(my->yaw + PI / 2) + limbs[DRYAD][14][1] * cos(my->yaw);
		entity->y += limbs[DRYAD][14][0] * sin(my->yaw + PI / 2) + limbs[DRYAD][14][1] * sin(my->yaw);
		entity->z += limbs[DRYAD][14][2];
		entity->pitch = my->pitch;
		if ( multiplayer != CLIENT )
		{
			entity->sprite = (my->sprite == 1485 || my->sprite == 1514) ? 1503 : 1504;
			if ( myStats->getEffectActive(EFF_INVISIBLE) || wearingring ) //TODO: isInvisible()?
			{
				entity->flags[INVISIBLE] = true;
			}
			else
			{
				entity->flags[INVISIBLE] = false;
			}
			if ( multiplayer == SERVER )
			{
				// update sprites for clients
				if ( entity->ticks >= *cvar_entity_bodypart_sync_tick )
				{
					bool updateBodypart = false;
					if ( entity->skill[10] != entity->sprite )
					{
						entity->skill[10] = entity->sprite;
						updateBodypart = true;
					}
					if ( entity->skill[11] != entity->flags[INVISIBLE] )
					{
						entity->skill[11] = entity->flags[INVISIBLE];
						updateBodypart = true;
					}
					if ( entity->getUID() % (TICKS_PER_SECOND * 10) == ticks % (TICKS_PER_SECOND * 10) )
					{
						updateBodypart = true;
					}
					if ( updateBodypart )
					{
						serverUpdateEntityBodypart(my, bodypart);
					}
				}
			}
		}
		else
		{
			if ( entity->sprite <= 0 )
			{
				entity->flags[INVISIBLE] = true;
			}
		}

		if ( additionalLimb ) // follow the yaw of the previous limb.
		{
			//entity->yaw -= -additionalLimb->fskill[0] / 4;
			entity->pitch -= additionalLimb->fskill[0] / 2;
			entity->z -= 0.25 * sin(additionalLimb->fskill[0] * 5);
			entity->roll = additionalLimb->fskill[0] / 8;
			entity->scalez = 1.00 + 0.1 * sin(additionalLimb->fskill[0]);
		}
	}
		break;
	// head center
	case 14:
		entity->focalx = limbs[DRYAD][15][0];
		entity->focaly = limbs[DRYAD][15][1];
		entity->focalz = limbs[DRYAD][15][2];
		entity->x += limbs[DRYAD][16][0] * cos(my->yaw + PI / 2) + limbs[DRYAD][16][1] * cos(my->yaw);
		entity->y += limbs[DRYAD][16][0] * sin(my->yaw + PI / 2) + limbs[DRYAD][16][1] * sin(my->yaw);
		entity->z += limbs[DRYAD][16][2];
		entity->pitch = my->pitch;
		/*if ( keystatus[SDLK_h] )
		{
			entity->fskill[0] += 0.05;
		}*/
		//entity->scalex = 1.0 + std::max(0.0, 0.05 * sin(entity->fskill[0]));
		//entity->scaley = 1.0 + std::max(0.0, 0.05 * sin(entity->fskill[0]));
		//entity->scalez = 1.008 + 0.05 * sin(entity->fskill[0]);
		entity->scalez = 1.008 + 0.05 * sin(additionalLimb->fskill[0]);
		entity->pitch -= 0.05 * sin(std::max(0.0, additionalLimb->fskill[0]) / 10);
		entity->z -= 0.05 * sin(additionalLimb->fskill[0]);
		if ( multiplayer != CLIENT )
		{
			int stage = 0;
			/*if ( keystatus[SDLK_g] )
			{
				keystatus[SDLK_g] = 0;
				stage += 1;
				if ( stage > 2 )
				{
					stage = 0;
				}
			}*/
			if ( stage == 0 )
			{
				entity->sprite = (my->sprite == 1485 || my->sprite == 1514) ? 1495 : 1496;
			}
			else if ( stage == 1 )
			{
				entity->sprite = (my->sprite == 1485 || my->sprite == 1514) ? 1497 : 1498;
			}
			else if ( stage == 2 )
			{
				entity->sprite = (my->sprite == 1485 || my->sprite == 1514) ? 1499 : 1500;
			}
			if ( myStats->getEffectActive(EFF_INVISIBLE) || wearingring
				|| (helmet && helmet->sprite > 0 && !helmet->flags[INVISIBLE])) //TODO: isInvisible()?
			{
				entity->flags[INVISIBLE] = true;
			}
			else
			{
				entity->flags[INVISIBLE] = false;
			}
			if ( multiplayer == SERVER )
			{
				// update sprites for clients
				if ( entity->ticks >= *cvar_entity_bodypart_sync_tick )
				{
					bool updateBodypart = false;
					if ( entity->skill[10] != entity->sprite )
					{
						entity->skill[10] = entity->sprite;
						updateBodypart = true;
					}
					if ( entity->skill[11] != entity->flags[INVISIBLE] )
					{
						entity->skill[11] = entity->flags[INVISIBLE];
						updateBodypart = true;
					}
					if ( entity->getUID() % (TICKS_PER_SECOND * 10) == ticks % (TICKS_PER_SECOND * 10) )
					{
						updateBodypart = true;
					}
					if ( updateBodypart )
					{
						serverUpdateEntityBodypart(my, bodypart);
					}
				}
			}
		}
		else
		{
			if ( entity->sprite <= 0 )
			{
				entity->flags[INVISIBLE] = true;
			}
		}
		break;
	}
}
}

void monsterDMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// The walk, stance and dressing are "motion" in definitions/bodies/dryad.json.
	monsterDebugModels(my, &dist);
	Overhaul::Motions::Hooks hooks;
	hooks.before = dryadShape;
	hooks.root = dryadHead;
	hooks.weaponArm = dryadArm;
	hooks.extra = dryadGrowths;
	Overhaul::Motions::humanoid(my, myStats, dist, DRYAD, hooks);
}

void Entity::monsterDChooseWeapon(const Entity* target, double dist)
{
	Stat* myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	if ( myStats->getAttribute("monster_d_type") == "watcher" )
	{
		if ( monsterStrafeDirection == 0 )
		{
			if ( dist < 64.0 )
			{
				if ( local_rng.rand() % 3 == 0 )
				{
					monsterStrafeDirection = TICKS_PER_SECOND * 5;
				}
			}
		}
		else
		{
			if ( monsterStrafeDirection > 0 )
			{
				monsterStrafeDirection = std::max(0, monsterStrafeDirection - 1);
				if ( monsterStrafeDirection == 0 )
				{
					monsterStrafeDirection = -TICKS_PER_SECOND * 5; // cooldown direction
				}
			}
			else if ( monsterStrafeDirection < 0 )
			{
				monsterStrafeDirection = std::min(0, monsterStrafeDirection + 1);
			}
		}
	}

	// The spells it readies are lua/builtin/dryad.lua.
}

//void Entity::goatmanChooseWeapon(const Entity* target, double dist)
//{
//	if ( monsterSpecialState != 0 )
//	{
//		//Holding a weapon assigned from the special attack. Don't switch weapons.
//		//messagePlayer()
//		return;
//	}
//
//	//TODO: I don't like this function getting called every frame. Find a better place to put it.
//	//Although if I do that, can't do this dirty little hack for the goatman's special...
//
//	//TODO: If applying attack animations that will involve holding a potion for several frames while this code has a chance to run, do a check here to cancel the function if holding a potion.
//
//	Stat *myStats = getStats();
//	if ( !myStats )
//	{
//		return;
//	}
//
//	if ( myStats->weapon && (itemCategory(myStats->weapon) == SPELLBOOK) )
//	{
//		return;
//	}
//
//	int specialRoll = -1;
//	bool usePotionSpecial = false;
//
//	/*
//	 * For the goatman's special:
//	 * * If specialRoll == 0, want to use a booze or healing potion (prioritize healing potion if damaged enough).
//	 * * If no have potion, try to use THROWN in melee.
//	 * * If in melee, if potion is not a healing potion, check if have any THROWN and then 50% chance to use those instead.
//	 */
//
//	node_t* hasPotion = nullptr;
//	bool isHealingPotion = false;
//
//	if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 )
//	{
//		//messagePlayer(clientnum, "Cooldown done!");
//		specialRoll = local_rng.rand()%10;
//
//		if ( specialRoll == 0 )
//		{
//			if ( myStats->HP <= myStats->MAXHP / 3 * 2 )
//			{
//				//Try to get a health potion.
//				hasPotion = itemNodeInInventory(myStats, POTION_EXTRAHEALING, static_cast<Category>(-1));
//				if ( !hasPotion )
//				{
//					hasPotion = itemNodeInInventory(myStats, POTION_HEALING, static_cast<Category>(-1));
//					if ( hasPotion )
//					{
//						//Equip and chuck it now.
//						bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, hasPotion, false, false);
//						if ( !swapped )
//						{
//							//printlog("Error in Entity::goatmanChooseWeapon(): failed to swap healing potion into hand!");
//							//Don't return, want to try equipping either a potion of booze, or one of the other weapon routes (e.h. a THROWN special if in melee or just an axe if worst comes to worst).
//						}
//						else
//						{
//							monsterSpecialState = GOATMAN_POTION;
//							//monsterHitTime = 2 * HITRATE;
//							return;
//						}
//					}
//				}
//				else
//				{
//					//Equip and chuck it now.
//					bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, hasPotion, false, false);
//					if ( !swapped )
//					{
//						//printlog("Error in Entity::goatmanChooseWeapon(): failed to swap healing potion into hand!");
//						//Don't return, want to try equipping either a potion of booze, or one of the other weapon routes (e.h. a THROWN special if in melee or just an axe if worst comes to worst).
//					}
//					else
//					{
//						monsterSpecialState = GOATMAN_POTION;
//						//monsterHitTime = 2 * HITRATE;
//						return;
//					}
//				}
//			}
//
//			if ( !hasPotion )
//			{
//				//Couldn't find a healing potion? Try for a potion of booze.
//				hasPotion = itemNodeInInventory(myStats, POTION_BOOZE, static_cast<Category>(-1));
//				if ( hasPotion )
//				{
//					//Equip and chuck it now.
//					bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, hasPotion, false, false);
//					if ( !swapped )
//					{
//						//printlog("Error in Entity::goatmanChooseWeapon(): failed to swap healing potion into hand!");
//						//Don't return, want to try equipping either a potion of booze, or one of the other weapon routes (e.h. a THROWN special if in melee or just an axe if worst comes to worst).
//					}
//					else
//					{
//						monsterSpecialState = GOATMAN_POTION;
//						//monsterHitTime = 2 * HITRATE;
//						return;
//					}
//				}
//			}
//		}
//	}
//
//	bool inMeleeRange = monsterInMeleeRange(target, dist);
//
//	if ( inMeleeRange )
//	{
//		if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 && specialRoll == 0 )
//		{
//			bool tryChakram = true;
//			if ( hasPotion && local_rng.rand()%10 )
//			{
//				tryChakram = false;
//			}
//
//			if ( tryChakram )
//			{
//				//Grab a chakram instead.
//				node_t* thrownNode = itemNodeInInventory(myStats, -1, THROWN);
//				if ( thrownNode )
//				{
//					bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, thrownNode, false, false);
//					if ( !swapped )
//					{
//						//printlog("Error in Entity::goatmanChooseWeapon(): failed to swap THROWN into hand! Cursed? (%d)", myStats->weapon->beatitude);
//						//Don't return, make sure holding a melee weapon at least.
//					}
//					else
//					{
//						monsterSpecialState = GOATMAN_THROW;
//						return;
//					}
//				}
//			}
//		}
//
//		//Switch to a melee weapon if not already wielding one. Unless monster special state is overriding the AI.
//		if ( !myStats->weapon || !isMeleeWeapon(*myStats->weapon) )
//		{
//			node_t* weaponNode = getMeleeWeaponItemNodeInInventory(myStats);
//			if ( !weaponNode )
//			{
//				if ( myStats->weapon && myStats->weapon->type == MAGICSTAFF_SLOW )
//				{
//					monsterUnequipSlotFromCategory(myStats, &myStats->weapon, MAGICSTAFF);
//				}
//				return; //Resort to fists.
//			}
//
//			bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false);
//			if ( !swapped )
//			{
//				//printlog("Error in Entity::goatmanChooseWeapon(): failed to swap melee weapon into hand! Cursed? (%d)", myStats->weapon->beatitude);
//				//Don't return so that monsters will at least equip ranged weapons in melee range if they don't have anything else.
//			}
//			else
//			{
//				return;
//			}
//		}
//		else
//		{
//			return;
//		}
//	}
//
//	//if ( hasPotion )
//	//{
//	//	//Try to equip the potion first. If fails, then equip normal ranged.
//	//	bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, hasPotion, false, false);
//	//	if ( !swapped )
//	//	{
//	//		printlog("Error in Entity::goatmanChooseWeapon(): failed to swap non-healing potion into hand! (non-melee block) Cursed? (%d)", myStats->weapon->beatitude);
//	//	}
//	//	else
//	//	{
//	//		monsterSpecialState = GOATMAN_POTION;
//	//		return;
//	//	}
//	//}
//
//	//Switch to a thrown weapon or a ranged weapon. Potions are reserved as a special attack.
//	if ( !myStats->weapon || isMeleeWeapon(*myStats->weapon) )
//	{
//		//First search the inventory for a THROWN weapon.
//		node_t *weaponNode = nullptr;
//		if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 && local_rng.rand() % 10 == 0 )
//		{
//			weaponNode = itemNodeInInventory(myStats, -1, THROWN);
//			if ( weaponNode )
//			{
//				if ( swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false) )
//				{
//					monsterSpecialState = GOATMAN_THROW;
//					return;
//				}
//			}
//		}
//		if ( !weaponNode )
//		{
//			//If couldn't find any, search the inventory for a ranged weapon.
//			weaponNode = getRangedWeaponItemNodeInInventory(myStats, true);
//		}
//
//		bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false);
//		return;
//	}
//
//	return;
//}
//
//bool Entity::goatmanCanWieldItem(const Item& item) const
//{
//	Stat* myStats = getStats();
//	if ( !myStats )
//	{
//		return false;
//	}
//
//	if ( monsterAllyIndex >= 0 && (monsterAllyClass != ALLY_CLASS_MIXED || item.interactNPCUid == getUID()) )
//	{
//		return monsterAllyEquipmentInClass(item);
//	}
//
//	switch ( itemCategory(&item) )
//	{
//		case WEAPON:
//			return true;
//		case POTION:
//			switch ( item.type )
//			{
//				case POTION_BOOZE:
//					return true;
//				case POTION_HEALING:
//					return true;
//				default:
//					return false;
//			}
//			break;
//		case TOOL:
//			if ( itemTypeIsQuiver(item.type) )
//			{
//				return true;
//			}
//			break;
//		case THROWN:
//			return true;
//		case ARMOR:
//			{ //Little baby compiler stop whining, wah wah.
//				int equipType = checkEquipType(&item);
//				if ( equipType == TYPE_HAT || equipType == TYPE_HELM )
//				{
//					return false; //No can wear hats, because horns.
//				}
//				return true; //Can wear all other armor.
//			}
//		default:
//			return false;
//	}
//
//	return false;
//}
//




