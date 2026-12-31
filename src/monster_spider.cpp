/*-------------------------------------------------------------------------------

	BARONY
	File: monster_spider.cpp
	Desc: implements all of the spider monster's code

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
#include "monster.hpp"
#include "engine/audio/sound.hpp"
#include "net.hpp"
#include "items.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "ui/MainMenu.hpp"
#include "prng.hpp"
#include "scores.hpp"

void initSpider(Entity* my, Stat* myStats)
{
	int c;

	my->flags[BURNABLE] = true;
	my->flags[UPDATENEEDED] = true;
	my->flags[INVISIBLE] = false;
	my->z = 4.5;

    my->initMonster(arachnophobia_filter ? 997 : 267);

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, SPIDER, arachnophobia_filter ? "arachnophobia" : nullptr);
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != NULL )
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
			if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0 )
			{
			    if (!arachnophobia_filter) {
					myStats->setAttribute("special_npc", "shelob");
					strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
					my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
			    } else {
					myStats->setAttribute("special_npc", "bubbles");
					strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
					my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
			    }
				myStats->sex = FEMALE;
				myStats->HP = 150;
				myStats->MAXHP = 150;
				myStats->OLDHP = myStats->HP;
				myStats->STR = 10;
				myStats->DEX = 10;
				myStats->CON = 8;
				myStats->INT = 5;
				myStats->PER = 10;
				myStats->CHR = 10;
				myStats->LVL = 15;
				newItem(RING_INVISIBILITY, EXCELLENT, -5, 1, rng.rand(), false, &myStats->inventory);
				int status = DECREPIT + (currentlevel > 5) + (currentlevel > 15) + (currentlevel > 20);
				newItem(ARTIFACT_SWORD, static_cast<Status>(status), 1, 1, rng.rand(), false, &myStats->inventory);
				customItemsToGenerate -= 2;
				int c;
				for ( c = 0; c < 3; c++ )
				{
					Entity* entity = summonMonster(SPIDER, my->x, my->y);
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

			// The rolled gear and drops are in lua/builtin/spawn_spider.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}

	// The limbs are listed in definitions/bodies.
	Overhaul::Bodies::create(*my, myStats, arachnophobia_filter ? CRAB : SPIDER, actSpiderLimb);
}

void spiderDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/spider.json.
	Overhaul::die(*my, SPIDER);
}

void actSpiderLimb(Entity* my)
{
	my->actMonsterLimb();
}

void spiderMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// The legs and pedipalps are in definitions/bodies/spider.json.
	Overhaul::Rigs::run(my, myStats, dist, SPIDER);
}
