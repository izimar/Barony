/*-------------------------------------------------------------------------------

	BARONY
	File: monster_demon.cpp
	Desc: implements all of the demon monster's code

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

void initDemon(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = false;
	my->initMonster(258);
	my->z = -8.5;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 210;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 214;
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

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants
			const bool boss =
			    rng.rand() % 50 == 0 &&
			    !my->flags[USERFLAG2] &&
			    !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS];
			if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0)
			{
				myStats->setAttribute("special_npc", "deudebreau");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
				myStats->sex = MALE;
				myStats->LVL = 30;
				for ( c = 0; c < 3; c++ )
				{
					Entity* entity = summonMonster(DEMON, my->x, my->y);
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
			}

			// random effects

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats);
			//max limit of 6 custom items per entity.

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
				case 2:
				case 1:
					if ( rng.rand() % 2 == 0 )
					{
						myStats->weapon = newItem(SPELLBOOK_FIREBALL, EXCELLENT, 0, 1, 0, false, nullptr);
					}
					break;
				default:
					break;
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/demon.json.
	Overhaul::Bodies::create(*my, myStats, DEMON, actDemonLimb);
}

void actDemonLimb(Entity* my)
{
	my->actMonsterLimb();
}

void demonDie(Entity* my)
{
	for ( int c = 0; c < 10; c++ )
	{
		Entity* entity = spawnGib(my);
		if ( entity )
		{
		    //entity->z = local_rng.uniform(8, entity->z);
			if ( c < 7 )
			{
                entity->skill[5] = 1; // poof
				entity->sprite = my->sprite == 1008 ? (1008 + c) : (258 + c);
			}
			serverSpawnGibForClient(entity);
		}
	}

	my->spawnBlood();

	playSoundEntity(my, 213, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}


void demonMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// How the limbs move is in definitions/bodies/demon.json.
	Overhaul::Rigs::run(my, myStats, dist, DEMON);
}

void actDemonCeilingBuster(Entity* my)
{
    return; // don't do this anymore jan 16 2023
    
	double x, y;

	// bust ceilings
	for ( x = my->x - my->sizex - 1; x <= my->x + my->sizex + 1; x += 1 )
	{
		for ( y = my->y - my->sizey - 1; y <= my->y + my->sizey + 1; y += 1 )
		{
			if ( x >= 0 && y >= 0 && x < map.width << 4 && y < map.height << 4 )
			{
				int index = (MAPLAYERS - 1) + ((int)floor(y / 16)) * MAPLAYERS + ((int)floor(x / 16)) * MAPLAYERS * map.height;
				if ( map.tiles[index] )
				{
					if ( my->monsterAttack == 0 )
					{
						if ( multiplayer != CLIENT )
						{
							my->attack(MONSTER_POSE_MELEE_WINDUP2, 0, nullptr);
						}
						return;
					}
					else if ( my->monsterAttack == MONSTER_POSE_MELEE_WINDUP2 )
					{
						return;
					}
					map.tiles[index] = 0;
					if ( multiplayer != CLIENT )
					{
						playSoundEntity(my, 67, 128);
						//my->monsterAttack = MONSTER_POSE_MELEE_WINDUP1;
						//my->monsterAttackTime = 0;
						Stat* myStats = my->getStats();
						if ( myStats )
						{
							// easy hack to stop the demon while he breaks stuff
							myStats->setEffectActive(EFF_PARALYZED, 1);
							myStats->EFFECTS_TIMERS[EFF_PARALYZED] = TICKS_PER_SECOND / 2;
						}
					}

					// spawn several rock particles (NOT items)
					int c, i = 6 + local_rng.rand() % 4;
					for ( c = 0; c < i; c++ )
					{
						Entity* entity = nullptr;
						if ( multiplayer == SERVER )
						{
							entity = spawnGib(my);
						}
						else
						{
							entity = spawnGibClient(my->x, my->y, my->z, 5);
						}
						if ( entity )
						{
							entity->x = ((int)(my->x / 16)) * 16 + local_rng.rand() % 16;
							entity->y = ((int)(my->y / 16)) * 16 + local_rng.rand() % 16;
							entity->z = -8;
							entity->flags[PASSABLE] = true;
							entity->flags[INVISIBLE] = false;
							entity->flags[NOUPDATE] = true;
							entity->flags[UPDATENEEDED] = false;
							entity->sprite = items[GEM_ROCK].index;
							entity->yaw = local_rng.rand() % 360 * PI / 180;
							entity->pitch = local_rng.rand() % 360 * PI / 180;
							entity->roll = local_rng.rand() % 360 * PI / 180;
							entity->vel_x = (local_rng.rand() % 20 - 10) / 10.0;
							entity->vel_y = (local_rng.rand() % 20 - 10) / 10.0;
							entity->vel_z = -.25;
							entity->fskill[3] = 0.03;
						}
					}
				}
			}
		}
	}
}
