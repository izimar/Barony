/*-------------------------------------------------------------------------------

	BARONY
	File: monster_crystalgolem.cpp
	Desc: implements all of the crystal golem monster's code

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
#include "magic/magic.hpp"
#include "prng.hpp"

void initCrystalgolem(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = false;
	my->initMonster(475);
	my->z = -1.5;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 273;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 266;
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

			// random effects
			if ( rng.rand() % 8 == 0 && myStats->getAttribute("spawn_no_sleep") == "" )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = 1800 + rng.rand() % 3600;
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

			// generate the default inventory items for the monster, provided the editor sprite allowed enough default slots
			switch ( defaultItems )
			{
				case 6:
				case 5:
				case 4:
				case 3:
					if ( rng.rand() % 10 == 0 ) // 10% for gemstone, rock to obsidian.
					{
						newItem(static_cast<ItemType>(GEM_ROCK + rng.rand() % 17), static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), false, &myStats->inventory);
					}
				case 2:
					if ( rng.rand() % 20 == 0 ) // 5% for secondary armor/weapon.
					{
						if ( rng.rand() % 2 == 0 ) // 50% armor
						{
							newItem(static_cast<ItemType>(CRYSTAL_BREASTPIECE + rng.rand() % 5), static_cast<Status>(DECREPIT + rng.rand() % 4), -2 + rng.rand() % 5, 1, rng.rand(), false, &myStats->inventory);
						}
						else // 50% weapon
						{
							if ( rng.rand() % 5 == 0 ) // 1 in 5 is shuriken, 1-3 count.
							{
								newItem(static_cast<ItemType>(CRYSTAL_SHURIKEN), EXCELLENT, -2 + rng.rand() % 5, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
							}
							else // pick 1 of 4 normal weapons.
							{
								newItem(static_cast<ItemType>(CRYSTAL_SWORD + rng.rand() % 4), static_cast<Status>(DECREPIT + rng.rand() % 4), -2 + rng.rand() % 5, 1, rng.rand(), false, &myStats->inventory);
							}
						}
					}
				case 1:
					if ( rng.rand() % 2 == 0 ) // 50% armor
					{
						newItem(static_cast<ItemType>(CRYSTAL_BREASTPIECE + rng.rand() % 5), static_cast<Status>(DECREPIT + rng.rand() % 4), -2 + rng.rand() % 5, 1, rng.rand(), false, &myStats->inventory);
					}
					else // 50% weapon
					{
						if ( rng.rand() % 5 == 0 ) // 1 in 5 is shuriken, 1-3 count.
						{
							newItem(static_cast<ItemType>(CRYSTAL_SHURIKEN), EXCELLENT, -2 + rng.rand() % 5, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
						}
						else // pick 1 of 4 normal weapons.
						{
							newItem(static_cast<ItemType>(CRYSTAL_SWORD + rng.rand() % 4), static_cast<Status>(DECREPIT + rng.rand() % 4), -2 + rng.rand() % 5, 1, rng.rand(), false, &myStats->inventory);
						}
					}
					break;
				default:
					break;
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/crystalgolem.json.
	Overhaul::Bodies::create(*my, myStats, CRYSTALGOLEM, actCrystalgolemLimb);
}

void actCrystalgolemLimb(Entity* my)
{
	my->actMonsterLimb();
}

void crystalgolemDie(Entity* my)
{
	my->removeMonsterDeathNodes();

	for ( int c = 0; c < 6; c++ )
	{
		Entity* gib = spawnGib(my);
		if (c < 6) {
		    gib->sprite = 475 + c;
		    gib->skill[5] = 1; // poof
		}
		serverSpawnGibForClient(gib);
	}

	playSoundEntity(my, 269 + local_rng.rand() % 4, 128);

	list_RemoveNode(my->mynode);
	return;
}


void crystalgolemMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// How the limbs move is in definitions/bodies/crystalgolem.json.
	Overhaul::Rigs::run(my, myStats, dist, CRYSTALGOLEM);
}
