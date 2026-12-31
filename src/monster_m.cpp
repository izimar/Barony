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

real_t getNormalHeightMonsterM(Entity& my)
{
	if ( my.sprite == 1520 )
	{
		return 1.5;
	}
	return -0.5;
}

void initMonsterM(Entity* my, Stat* myStats)
{
	if ( !my )
	{
		return;
	}
	node_t* node;
	bool spawnedBoss = false;

	my->flags[BURNABLE] = true;
	my->initMonster(1519);
	my->z = getNormalHeightMonsterM(*my);

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, MYCONID);
	}

	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
			if ( myStats->sex == FEMALE )
			{
				my->sprite = Overhaul::femaleModel(MYCONID);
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
			//	strcpy(myStats->name, MonsterMata_t::getSpecialNPCName(*myStats).c_str());
			//	my->sprite = MonsterMata_t::getSpecialNPCBaseModel(*myStats);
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

			// The rolled gear and drops are in lua/builtin/spawn_myconid.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}

	// Which limbs, and their stock models, are in definitions/bodies/myconid.json.
	Overhaul::Bodies::create(*my, myStats, MYCONID, actMonsterMLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actMonsterMLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void monsterMDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/myconid.json.
	Overhaul::die(*my, MYCONID);
}

#define MONSTER_MWALKSPEED .13

namespace
{
bool debugModel = false; // model debugging, in debug builds

// Its head comes back level except while it casts.
void myconidHead(Entity& body, Stat*, int bodypart)
{
	if ( body.monsterAttack != MONSTER_POSE_RANGED_WINDUP3 && body.monsterAttack != MONSTER_POSE_SPECIAL_WINDUP1 && bodypart == 1 && multiplayer != CLIENT )
	{
		limbAnimateToLimit(&body, ANIMATE_PITCH, 0.1, 0, false, 0.0);
	}
}

// The casting windups, else the usual attacks.
bool myconidArm(Entity& body, Stat* myStats, Entity& arm)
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
			playSoundEntityLocal(my, 747, 128);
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
				int spellID = SPELL_SPORE_BOMB;
				if ( my->monsterSpecialState == MONSTER_M_SPECIAL_CAST3 )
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

					castSpell(my->getUID(), getSpellFromID(spellID), true, false);
					
					playSoundEntity(my, 171, 128);
					my->yaw = oldYaw;
				}
				else
				{
					real_t dist = 100.0;
					real_t yawDiff = 0.0;
					if ( Entity* target = uidToEntity(my->monsterTarget) )
					{
						yawDiff = my->yawDifferenceFromEntity(target);
						dist = entityDist(my, target);
					}
					bool setProps = false;
					CastSpellProps_t props;
					if ( my->monsterSpecialState == MONSTER_M_SPECIAL_CAST1
						&& (dist > TOUCHRANGE || (yawDiff >= 0 && yawDiff < PI)) )
					{
						spellID = SPELL_TELEKINESIS;
						setProps = props.setToMonsterCast(my, spellID);
					}
					if ( !setProps )
					{
						spellID = SPELL_SPORES;
					}

					if ( setProps )
					{
						castSpell(my->getUID(), getSpellFromID(spellID), true, false, false, &props);
					}
					else
					{
						castSpell(my->getUID(), getSpellFromID(spellID), true, false);

						if ( spellID == SPELL_SPORES )
						{
							for ( int x = -1; x <= 1; ++x )
							{
								for ( int y = -1; y <= 1; ++y )
								{
									floorMagicCreateSpores(my, my->x + x * 16.0, my->y + y * 16.0, my, 0, SPELL_SPORES);
								}
							}
						}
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
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP1 &&
				my->monsterSpecialState == MONSTER_M_SPECIAL_CAST1
				&& my->monsterAttackTime == 0 )
			{
				my->setEffect(EFF_ROOTED, true, 50, false, true, false, false);
			}
		}
		my->handleWeaponArmAttack(&arm);
	}
	return true;
}

// The short kinds sit lower on their feet and cast as small creatures do.
void myconidShape(Entity& body, Stat*)
{
	if ( body.sprite == 1520 )
	{
		body.focalz = limbs[MYCONID][0][2] + 0.5;
		body.monsterSpellAnimation = MONSTER_SPELLCAST_SMALL_HUMANOID;
	}
}

// Its caps, leaves and other growths, after the humanoid limbs.
void myconidGrowths(Entity& body, Entity& limb, int bodypart, double dist)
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
		entity->focalx = limbs[MYCONID][11][0];
		entity->focaly = limbs[MYCONID][11][1];
		entity->focalz = limbs[MYCONID][11][2];
		entity->x += limbs[MYCONID][12][0] * cos(my->yaw + PI / 2) + limbs[MYCONID][12][1] * cos(my->yaw);
		entity->y += limbs[MYCONID][12][0] * sin(my->yaw + PI / 2) + limbs[MYCONID][12][1] * sin(my->yaw);
		entity->z += limbs[MYCONID][12][2];
		entity->pitch = my->pitch;
		if ( multiplayer != CLIENT )
		{
			entity->sprite = Overhaul::Bodies::model(MYCONID, "head_left", my->sprite);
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
				entity->fskill[0] += std::min(dist * MONSTER_MWALKSPEED, 2.f * MONSTER_MWALKSPEED); // move proportional to move speed
			}
			else if ( my->monsterAttack != 0 )
			{
				entity->fskill[0] += MONSTER_MWALKSPEED; // move fixed speed when attacking if stationary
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
				entity->fskill[0] -= std::min(dist * MONSTER_MWALKSPEED, 2.f * MONSTER_MWALKSPEED);
			}
			else if ( my->monsterAttack != 0 )
			{
				entity->fskill[0] -= MONSTER_MWALKSPEED;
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
		entity->yaw += -entity->fskill[0] / 4;
		//entity->pitch += entity->fskill[0] / 4;
		entity->roll = -entity->fskill[0];
	}
	break;
	// head right
	case 13:
	{
		entity->focalx = limbs[MYCONID][13][0];
		entity->focaly = limbs[MYCONID][13][1];
		entity->focalz = limbs[MYCONID][13][2];
		entity->x += limbs[MYCONID][14][0] * cos(my->yaw + PI / 2) + limbs[MYCONID][14][1] * cos(my->yaw);
		entity->y += limbs[MYCONID][14][0] * sin(my->yaw + PI / 2) + limbs[MYCONID][14][1] * sin(my->yaw);
		entity->z += limbs[MYCONID][14][2];
		entity->pitch = my->pitch;
		if ( multiplayer != CLIENT )
		{
			entity->sprite = Overhaul::Bodies::model(MYCONID, "head_right", my->sprite);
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
			entity->yaw -= -additionalLimb->fskill[0] / 4;
			//entity->pitch += additionalLimb->fskill[0] / 16;
			entity->roll = additionalLimb->fskill[0];
		}
	}
	break;
	// head center
	case 14:
		entity->focalx = limbs[MYCONID][15][0];
		entity->focaly = limbs[MYCONID][15][1];
		entity->focalz = limbs[MYCONID][15][2];
		entity->x += limbs[MYCONID][16][0] * cos(my->yaw + PI / 2) + limbs[MYCONID][16][1] * cos(my->yaw);
		entity->y += limbs[MYCONID][16][0] * sin(my->yaw + PI / 2) + limbs[MYCONID][16][1] * sin(my->yaw);
		entity->z += limbs[MYCONID][16][2] - 0.01;
		entity->pitch = my->pitch;
		/*if ( keystatus[SDLK_h] )
		{
			entity->fskill[0] += 0.05;
		}*/
		if ( entity->sprite == Overhaul::Bodies::model(MYCONID, "cap_duster", my->sprite) )
		{
			entity->focalz -= .25;
		}

		entity->pitch += (entity->fskill[2]) * (PI / 64) * sin(entity->fskill[1]);
		entity->roll = (entity->fskill[2]) * (PI / 64) * sin(entity->fskill[1] + PI / 2);

		real_t bobScale = 0.08 * entity->skill[0];
		entity->scalex = 1.01 + bobScale * sin(entity->fskill[3]);
		entity->scaley = 1.01 + bobScale * sin(entity->fskill[3]);
		entity->scalez = 1.01 - bobScale * sin(entity->fskill[3]);

		if ( my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1
			&& my->monsterAttackTime == 1 )
		{
			entity->skill[0] = 4;

			entity->fskill[3] = 0.0;
			entity->fskill[1] = 2 * PI * 0.0;
			entity->fskill[2] = 0.0;
		}

		if ( entity->skill[0] > 0 )
		{
			entity->fskill[2] = std::min(1.0, std::max(0.05, entity->fskill[2] * 1.15));
			if ( entity->skill[0] == 4 ) // circle first
			{
				if ( entity->fskill[1] >= 2 * PI )
				{
					entity->skill[0]--;
				}
			}
			else
			{
				entity->fskill[3] += 0.25;
				if ( entity->fskill[3] >= 2 * PI )
				{
					entity->fskill[3] -= 2 * PI;
					entity->skill[0]--;
				}
			}
		}
		else
		{
			entity->fskill[2] *= 0.95;
		}
		entity->fskill[1] += 0.125;

		//entity->scalex = 1.008 + std::max(0.0, 0.05 * sin(entity->fskill[0]));
		//entity->scaley = 1.008 + std::max(0.0, 0.05 * sin(entity->fskill[0]));
		//entity->scalez = 1.008 + 0.05 * sin(entity->fskill[0]);
		if ( multiplayer != CLIENT )
		{
			if ( debugModel && (svFlags & SV_FLAG_CHEATS) )
			{
				static int stage = 0;
				if ( keystatus[SDLK_g] )
				{
					keystatus[SDLK_g] = 0;
					stage += 1;
					if ( stage > 2 )
					{
						stage = 0;
					}
				}
				entity->sprite = Overhaul::Bodies::model(MYCONID, "cap", my->sprite);
				if ( stage == 0 )
				{
					entity->sprite = Overhaul::Bodies::model(MYCONID, "cap", my->sprite);
				}
				else if ( stage == 1 )
				{
					entity->sprite = Overhaul::Bodies::model(MYCONID, "cap_duster", my->sprite);
				}
				else if ( stage == 2 )
				{
					entity->sprite = Overhaul::Bodies::model(MYCONID, "cap_discanter", my->sprite);
				}
			}
			else
			{
				entity->sprite = Overhaul::Bodies::model(MYCONID, "cap", my->sprite);
				if ( myStats->getAttribute("monster_m_type") == "duster" )
				{
					entity->sprite = Overhaul::Bodies::model(MYCONID, "cap_duster", my->sprite);
				}
				else if ( myStats->getAttribute("monster_m_type") == "discanter" )
				{
					entity->sprite = Overhaul::Bodies::model(MYCONID, "cap_discanter", my->sprite);
				}
			}

			if ( myStats->getEffectActive(EFF_INVISIBLE) || wearingring
				|| (helmet && helmet->sprite > 0 && !helmet->flags[INVISIBLE]) ) //TODO: isInvisible()?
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

void monsterMMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// The walk, stance and dressing are "motion" in definitions/bodies/myconid.json.
	debugModel = monsterDebugModels(my, &dist);
	Overhaul::Motions::Hooks hooks;
	hooks.before = myconidShape;
	hooks.root = myconidHead;
	hooks.weaponArm = myconidArm;
	hooks.extra = myconidGrowths;
	Overhaul::Motions::humanoid(my, myStats, dist, MYCONID, hooks);
}




