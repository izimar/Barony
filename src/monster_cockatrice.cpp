/*-------------------------------------------------------------------------------

	BARONY
	File: monster_cockatrice.cpp
	Desc: implements all of the cockatrice monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Rig.hpp"
#include "content/Bodies.hpp"
#include "main.hpp"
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

void initCockatrice(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(413);
	my->z = -4.5;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 385;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 382;
		MONSTER_IDLEVAR = 2;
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

			// always give special spell to cockatrice, undroppable.
			newItem(SPELLBOOK_STONEBLOOD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
			// variables for potion drops below.
			int minValue = 70;
			int maxValue = 80;
			int numRolls = 1; // 0-2 extra rolls
			if ( rng.rand() % 2 == 0 ) // 50% chance
			{
				++numRolls;
				if ( rng.rand() % 2 == 0 ) // 25% chance, including the previous roll
				{
					++numRolls;
				}
			}

			// generate the default inventory items for the monster, provided the editor sprite allowed enough default slots
			switch ( defaultItems )
			{
				case 6:
				case 5:
					// TODO: cockatrice head.
				case 4:
					if ( rng.rand() % 20 == 0 ) // 5% drop stoneblood spellbook
					{
						newItem(static_cast<ItemType>(SPELLBOOK_STONEBLOOD), static_cast<Status>(1 + rng.rand() % 4), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
					}
				case 3:
					if ( rng.rand() % 5 == 0 ) // 20% for gemstone, luckstone to obsidian. qty 1-2.
					{
						if ( rng.rand() % 3 == 0 )
						{
							newItem(ENCHANTED_FEATHER, WORN, 0, 1, (2 * (ENCHANTED_FEATHER_MAX_DURABILITY - 1)) / 4, false, &myStats->inventory);
						}
						else
						{
							newItem(static_cast<ItemType>(GEM_LUCK + rng.rand() % 16), static_cast<Status>(EXCELLENT), 0, 1 + rng.rand() % 2, rng.rand(), false, &myStats->inventory);
						}
					}
				case 2:
					if ( rng.rand() % 10 < 3 ) // 30% drop stoneblood magicstaff
					{
						newItem(static_cast<ItemType>(MAGICSTAFF_STONEBLOOD), static_cast<Status>(1 + rng.rand() % 4), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
					}
				case 1:
					for ( int i = 0; i < numRolls; ++i )
					{
						if ( rng.rand() % 3 == 0 ) // 33% chance to choose high value item
						{
							minValue = 100;
							maxValue = 100;
						}
						ItemType itemType = itemTypeWithinGoldValue(Category::POTION, minValue, maxValue, rng);
						newItem(itemType, static_cast<Status>(1 + rng.rand() % 4), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
						// reset values for next loop.
						minValue = 70;
						maxValue = 80;
					}
					break;
				default:
					break;
			}

			//give weapon
			if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
			{
				//TODO: normal spell?
			}
		}
	}

	// The limbs are listed in definitions/bodies.
	Overhaul::Bodies::create(*my, myStats, COCKATRICE, actCockatriceLimb);
}

void actCockatriceLimb(Entity* my)
{
	my->actMonsterLimb();
}

void cockatriceDie(Entity* my)
{
	int c;
	for ( c = 0; c < 12; c++ )
	{
		Entity* gib = spawnGib(my);
	    if (c < 8) {
	        gib->sprite = 413 + c;
	        gib->skill[5] = 1; // poof
	    }
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	//playSoundEntity(my, 28, 128);
	playSoundEntity(my, 388 + local_rng.rand() % 2, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}


void cockatriceMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// How the limbs move is in definitions/bodies/cockatrice.json.
	Overhaul::Rigs::run(my, myStats, dist, COCKATRICE);
}
