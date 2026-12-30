/*-------------------------------------------------------------------------------

	BARONY
	File: monster_crystalgolem.cpp
	Desc: implements all of the crystal golem monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Species.hpp"
#include "content/GameScripts.hpp"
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
		Overhaul::applySounds(*my, myStats, CRYSTALGOLEM);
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
			if ( Overhaul::rollsAsleep(rng, CRYSTALGOLEM) && myStats->getAttribute("spawn_no_sleep") == "" )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = Overhaul::sleepTurns(rng, CRYSTALGOLEM);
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

			// The rolled gear and drops are in lua/builtin/spawn_crystalgolem.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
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
	// What it leaves behind is "death" in definitions/species/crystalgolem.json.
	Overhaul::die(*my, CRYSTALGOLEM);
}


void crystalgolemMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// How the limbs move is in definitions/bodies/crystalgolem.json.
	Overhaul::Rigs::run(my, myStats, dist, CRYSTALGOLEM);
}
