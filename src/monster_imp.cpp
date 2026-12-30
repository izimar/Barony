/*-------------------------------------------------------------------------------

	BARONY
	File: monster_imp.cpp
	Desc: implements all of the imp monster's code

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
#include "prng.hpp"

void initImp(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = false;
	my->initMonster(289);
	my->z = -4.5;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 198;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 201;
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
			myStats->setEffectActive(EFF_LEVITATING, 1);
			myStats->EFFECTS_TIMERS[EFF_LEVITATING] = 0;

			if ( rng.rand() % 4 == 0 && strncmp(map.name, "Hell Boss", 9) && myStats->getAttribute("spawn_no_sleep") == "" )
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
				case 2:
				case 1:
					if ( rng.rand() % 4 == 0 )
					{
						newItem(static_cast<ItemType>(SPELLBOOK_FORCEBOLT + rng.rand() % 21), static_cast<Status>(1 + rng.rand() % 4), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
					}
					break;
				default:
					break;
			}

			//give weapon
			if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
			{
				myStats->weapon = newItem(SPELLBOOK_FIREBALL, EXCELLENT, 0, 1, 0, false, nullptr);
			}
		}
	}

	// The limbs are listed in definitions/bodies.
	Overhaul::Bodies::create(*my, myStats, CREATURE_IMP, actImpLimb);
}

void actImpLimb(Entity* my)
{
	my->actMonsterLimb();
}

void impDie(Entity* my)
{
	int c;
	for ( c = 0; c < 12; c++ )
	{
		Entity* gib = spawnGib(my);
	    if (c < 6) {
	        gib->sprite = 289 + c;
	        gib->skill[5] = 1; // poof
	    }
	    else if (c >= 6 && c < 8) {
	        gib->sprite = 309 + (c - 6);
	        gib->skill[5] = 1; // poof
	    }
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	playSoundEntity(my, 28, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}


void impMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// How the limbs move is in definitions/bodies/imp.json.
	Overhaul::Rigs::run(my, myStats, dist, CREATURE_IMP);
}
