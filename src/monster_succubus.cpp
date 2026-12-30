/*-------------------------------------------------------------------------------

	BARONY
	File: monster_succubus.cpp
	Desc: implements all of the succubus monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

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

void initSuccubus(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(190);
	my->z = -1;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 70;
		MONSTER_SPOTVAR = 1;
		MONSTER_IDLESND = -1;
		MONSTER_IDLEVAR = 1;
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants
		    const bool boss =
		        rng.rand() % 50 == 0 &&
		        !my->flags[USERFLAG2] &&
		        !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS];

			if ( !strcmp(myStats->name, "Marishka") || !strcmp(myStats->name, "Aleera")
				|| !strcmp(myStats->name, "Verona") )
			{
				myStats->setAttribute("special_npc", "bram succubi");
			}
		    else if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0 )
			{
				myStats->setAttribute("special_npc", "lilith");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
				myStats->DEX = 10;
				for ( c = 0; c < 2; c++ )
				{
					Entity* entity = summonMonster(SUCCUBUS, my->x, my->y);
					if ( entity )
					{
						entity->parent = my->getUID();
						if ( Stat* followerStats = entity->getStats() )
						{
							followerStats->leader_uid = entity->parent;
						}
						entity->seedEntityRNG(rng.getU32());
					}
				}
				newItem(MASK_MOUTH_ROSE, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
				customItemsToGenerate -= 1;
			}

			// random effects

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

														 // count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			newItem(SPELLBOOK_CHARM_MONSTER, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);

			// generate the default inventory items for the monster, provided the editor sprite allowed enough default slots
			switch ( defaultItems )
			{
				case 6:
				case 5:
				case 4:
				case 3:
				case 2:
				case 1:
					if ( myStats->getAttribute("special_npc") == "lilith" && rng.rand() % 4 > 0 )
					{
						newItem(MAGICSTAFF_CHARM, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory); // 75% chance
					}
					else if ( rng.rand() % 10 == 0 )
					{
						newItem(MAGICSTAFF_CHARM, static_cast<Status>(DECREPIT + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory); // 10% chance
					}
					else if ( rng.rand() % 10 == 0 )
					{
						newItem(MASK_MASQUERADE, WORN, -2 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
					}
					break;
				default:
					break;
			}
		}
	}

	if ( my->sprite == MonsterData_t::monsterDataEntries[SUCCUBUS].specialNPCs["lilith"].baseModel )
	{
		my->focalz = -3;
		my->focalx = 1;
	}


	// torso
	// Which limbs, and their stock models, are in definitions/bodies/succubus.json.
	Overhaul::Bodies::create(*my, myStats, SUCCUBUS, actSuccubusLimb);
}

void actSuccubusLimb(Entity* my)
{
	my->actMonsterLimb();
}

void succubusDie(Entity* my)
{
	for ( int c = 0; c < 10; c++ )
	{
		Entity* gib = spawnGib(my);
	    if (c < 6) {
	        if (my->sprite == 1126) {
	            gib->sprite = 1124 + c;
	        } else {
	            gib->sprite = 190 + c;
	        }
	        gib->skill[5] = 1; // poof
	    }
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	playSoundEntity(my, 71, 255);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}

#define SUCCUBUSWALKSPEED .25

namespace
{
bool flareArm(Entity& body, Stat*, Entity& arm)
{
	body.handleWeaponArmAttack(&arm);
	// flare out the weapon arm to match neutral arm position.
	// breaks the horizontal chop attack animation so we skip it.
	if ( body.monsterAttack != MONSTER_POSE_MELEE_WINDUP2 && body.monsterAttack != 2 )
	{
		arm.roll = -PI / 32;
	}
	return true;
}
}

void succubusMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::Hooks hooks;
	hooks.weaponArm = flareArm;
	Overhaul::Motions::humanoid(my, myStats, dist, SUCCUBUS, hooks);
}

void Entity::succubusChooseWeapon(const Entity* target, double dist)
{

	Stat *myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	if ( monsterSpecialState != 0 && monsterSpecialTimer != 0 )
	{
		return;
	}

	if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 )
	{
		Stat* targetStats = target->getStats();
		if ( !targetStats )
		{
			return;
		}

		// try to charm enemy.
		int specialRoll = -1;
		int bonusFromHP = 0;
		specialRoll = local_rng.rand() % 40;
		if ( myStats->HP <= myStats->MAXHP * 0.8 )
		{
			bonusFromHP += 1; // +2.5% chance if on low health
		}
		if ( myStats->HP <= myStats->MAXHP * 0.4 )
		{
			bonusFromHP += 1; // +extra 2.5% chance if on lower health
		}

		int requiredRoll = (1 + bonusFromHP + (targetStats->getEffectActive(EFF_CONFUSED) ? 4 : 0)
			+ (targetStats->getEffectActive(EFF_DRUNK) ? 2 : 0)); // +2.5% base, + extra if target is inebriated

		if ( dist < 40 )
		{
			requiredRoll += 1; //+extra 2.5% chance if dist is smaller.
		}

		if ( specialRoll < requiredRoll )
		{
			node_t* node = nullptr;
			node = itemNodeInInventory(myStats, -1, SPELLBOOK);
			if ( node != nullptr )
			{
				swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
				monsterSpecialState = SUCCUBUS_CHARM;
				return;
			}
		}
	}
}