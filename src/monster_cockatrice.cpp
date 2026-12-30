/*-------------------------------------------------------------------------------

	BARONY
	File: monster_cockatrice.cpp
	Desc: implements all of the cockatrice monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Rig.hpp"
#include "content/Bodies.hpp"
#include "content/Species.hpp"
#include "content/GameScripts.hpp"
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
		Overhaul::applySounds(*my, myStats, COCKATRICE);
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

			// The rolled gear and drops are in lua/builtin/spawn_cockatrice.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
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
