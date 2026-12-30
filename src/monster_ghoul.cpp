/*-------------------------------------------------------------------------------

	BARONY
	File: monster_ghoul.cpp
	Desc: implements all of the ghoul monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "main.hpp"
#include "content/Rig.hpp"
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
#include "prng.hpp"
#include "scores.hpp"

void initGhoul(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(246);
	if (my->z < 10) {
	    // this if check allows ghouls to rise out of gravestones.
	    my->z = -.25;
	}

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 142;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 146;
		MONSTER_IDLEVAR = 3;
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

			bool lesserMonster = false;
			if ( !strncmp(myStats->name, "enslaved ghoul", strlen("enslaved ghoul")) )
			{
				if ( !strncmp(map.name, "Bram's Castle", 13) )
				{
				}
				else
				{
					myStats->HP = 110;
					myStats->MAXHP = myStats->HP;
					myStats->OLDHP = myStats->HP;
					myStats->STR = 13;
					myStats->DEX = 5;
					if ( !strncmp(map.name, "The Haunted Castle", 18) )
					{
						myStats->LVL = 10;
					}
					else
					{
						myStats->LVL = 15;
					}
					myStats->PER = 10;
					if ( rng.rand() % 2 == 0 )
					{
						myStats->setEffectActive(EFF_VAMPIRICAURA, 1);
						myStats->EFFECTS_TIMERS[EFF_VAMPIRICAURA] = -1;
					}
				}
			}


			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			int bosschance = 50;
			if ( !strncmp(map.name, "The Haunted Castle", 18) )
			{
				bosschance = 100;
			}

			// boss variants
			const bool boss =
				rng.rand() % bosschance == 0 &&
			    !my->flags[USERFLAG2] &&
			    !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS];
			if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0 )
			{
				myStats->setAttribute("special_npc", "coral grimes");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
				for ( c = 0; c < 3; c++ )
				{
					Entity* entity = summonMonster(GHOUL, my->x, my->y);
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
				myStats->sex = MALE;
				myStats->HP *= 3;
				myStats->MAXHP *= 3;
				myStats->OLDHP = myStats->HP;
				myStats->LVL = 15;
				myStats->DEX = 2;
				myStats->STR = 13;
				newItem(GEM_GARNET, EXCELLENT, 0, 1, rng.rand(), false, &myStats->inventory);
				newItem(HAT_BOUNTYHUNTER, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
				customItemsToGenerate -= 2;
			}
			else
			{
				if ( !strncmp(map.name, "Bram's Castle", 13) )
				{
					myStats->setEffectActive(EFF_VAMPIRICAURA, 1);
					myStats->EFFECTS_TIMERS[EFF_VAMPIRICAURA] = -1;
				}
			}

			// random effects

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			// max limit of 6 custom items per entity.
			int customItems = countCustomItems(myStats);

			// count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			// generate the default inventory items for the monster, provided the editor sprite allowed enough default slots
			switch ( defaultItems )
			{
				case 6:
				case 5:
				case 4:
				case 3:
					if ( rng.rand() % 20 == 0 )
					{
						newItem(POTION_WATER, SERVICABLE, 2, 1, rng.rand(), false, &myStats->inventory);
					}
				case 2:
					if ( rng.rand() % 10 == 0 )
					{
						newItem(itemLevelCurve(TOOL, 0, currentlevel, rng), DECREPIT, 1, 1, rng.rand(), false, &myStats->inventory);
					}
				case 1:
					if ( rng.rand() % 4 == 0 )
					{
						newItem(FOOD_MEAT, DECREPIT, -1, 1, rng.rand(), false, &myStats->inventory);
					}
					break;
				default:
					break;
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/ghoul.json.
	Overhaul::Bodies::create(*my, myStats, GHOUL, actGhoulLimb);
}

void actGhoulLimb(Entity* my)
{
	my->actMonsterLimb();
}

void ghoulDie(Entity* my)
{
	for ( int c = 0; c < 10; c++ )
	{
		Entity* entity = spawnGib(my);
		if ( entity )
		{
			if ( c < 6 )
			{
                entity->skill[5] = 1; // poof
				entity->sprite = my->sprite == 1017 ? (1015 + c) : (246 + c);
			}
			serverSpawnGibForClient(entity);
		}
	}

	my->spawnBlood(212);

	my->removeMonsterDeathNodes();

	playSoundEntity(my, 145, 128);
	list_RemoveNode(my->mynode);
	return;
}


void ghoulMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// How the limbs move is in definitions/bodies/ghoul.json.
	Overhaul::Rigs::run(my, myStats, dist, GHOUL);
}
