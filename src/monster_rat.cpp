/*-------------------------------------------------------------------------------

	BARONY
	File: monster_rat.cpp
	Desc: implements all of the rat monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Bodies.hpp"
#include "content/Species.hpp"
#include "content/GameScripts.hpp"
#include "main.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "monster.hpp"
#include "engine/audio/sound.hpp"
#include "items.hpp"
#include "net.hpp"
#include "collision.hpp"
#include "prng.hpp"
#include "scores.hpp"

void initRat(Entity* my, Stat* myStats)
{
	my->flags[BURNABLE] = true;
	my->flags[UPDATENEEDED] = true;
	my->flags[INVISIBLE] = false;

	my->initMonster(131);

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, RAT);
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
				myStats->setAttribute("special_npc", "algernon");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
	            my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
				myStats->HP = 60;
				myStats->MAXHP = 60;
				myStats->OLDHP = myStats->HP;
				myStats->STR = -1;
				myStats->DEX = 20;
				myStats->CON = 2;
				myStats->INT = 20;
				myStats->PER = -2;
				myStats->CHR = 5;
				myStats->LVL = 10;
				newItem(GEM_EMERALD, static_cast<Status>(1 + rng.rand() % 4), 0, 1, rng.rand(), true, &myStats->inventory);
				customItemsToGenerate = customItemsToGenerate - 1;
				int c;
				for ( c = 0; c < 6; c++ )
				{
					Entity* entity = summonMonster(RAT, my->x, my->y);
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
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

														 // count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			// The rolled gear and drops are in lua/builtin/spawn_rat.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}
	if ( multiplayer != CLIENT && myStats )
	{
		if ( myStats->getAttribute("special_npc") == "algernon" )
		{
			my->z -= 0.5; // algernon is slightly larger than an ordinary rat.
		}
	}
}

static bool isAlgernon(int sprite)
{
	for ( const char* name : { "algernon", "algernon_step", "algernon_bite_1", "algernon_bite_2",
		"algernon_bite_3", "algernon_bite_4", "algernon_bite_5" } )
	{
		if ( sprite == Overhaul::Bodies::model(RAT, name, 0) ) { return true; }
	}
	return false;
}

void ratAnimate(Entity* my, double dist)
{
    if (my->ticks == my->getUID() % TICKS_PER_SECOND) {
        if (multiplayer == SERVER) {
            // in case we are algernon, update the sprite for clients
            serverUpdateEntitySprite(my);
        }
    }

	// walk cycle
	if (dist >= 0.1 && !MONSTER_ATTACK) {
	    if (my->ticks % 10 == 0)
	    {
	        // normal rat walk cycle
		    if ( my->sprite == Overhaul::Bodies::model(RAT, "walk", 0) ) {
			    my->sprite = Overhaul::Bodies::model(RAT, "walk_step", 0);
		    } else if (my->sprite == Overhaul::Bodies::model(RAT, "walk_step", 0)) {
			    my->sprite = Overhaul::Bodies::model(RAT, "walk", 0);
		    }

		    // algernon walk cycle
		    if ( my->sprite == Overhaul::Bodies::model(RAT, "algernon", 0) ) {
			    my->sprite = Overhaul::Bodies::model(RAT, "algernon_step", 0);
		    } else if (my->sprite == Overhaul::Bodies::model(RAT, "algernon_step", 0)) {
			    my->sprite = Overhaul::Bodies::model(RAT, "algernon", 0);
		    }
	    }
	}

    // attack cycle
	if (MONSTER_ATTACK) {
	    const int frame = TICKS_PER_SECOND / 10;
	    const bool algernon = isAlgernon(my->sprite);
	    if (MONSTER_ATTACKTIME == frame * 0) { // frame 1
	        my->sprite = algernon ? Overhaul::Bodies::model(RAT, "algernon_bite_1", 0) : Overhaul::Bodies::model(RAT, "bite_1", 0);
            my->z = 4.5;
	    }
	    if (MONSTER_ATTACKTIME == frame * 1) { // frame 2
	        my->sprite = algernon ? Overhaul::Bodies::model(RAT, "algernon_bite_2", 0) : Overhaul::Bodies::model(RAT, "bite_2", 0);
            my->z = 3.5;
	    }
	    if (MONSTER_ATTACKTIME == frame * 2) { // frame 3
	        my->sprite = algernon ? Overhaul::Bodies::model(RAT, "algernon_bite_3", 0) : Overhaul::Bodies::model(RAT, "bite_3", 0);
            my->z = 2.5;
	    }
	    if (MONSTER_ATTACKTIME == frame * 4) { // frame 4
	        my->sprite = algernon ? Overhaul::Bodies::model(RAT, "algernon_bite_4", 0) : Overhaul::Bodies::model(RAT, "bite_4", 0);
            my->z = 2;
	        const Sint32 temp = MONSTER_ATTACKTIME;
	        my->attack(1, 0, nullptr); // munch
	        MONSTER_ATTACKTIME = temp;
	    }
	    if (MONSTER_ATTACKTIME == frame * 6) { // frame 5
	        my->sprite = algernon ? Overhaul::Bodies::model(RAT, "algernon_bite_5", 0) : Overhaul::Bodies::model(RAT, "bite_5", 0);
            my->z = 3;
	    }
	    if (MONSTER_ATTACKTIME == frame * 7) { // end
	        if (algernon) {
	            my->sprite = Overhaul::Bodies::model(RAT, "algernon", 0);
	            my->z = 5.5;
	        } else {
	            my->sprite = Overhaul::Bodies::model(RAT, "walk", 0);
	            my->z = 6;
	        }
	        MONSTER_ATTACK = 0;
	        MONSTER_ATTACKTIME = 0;
	    }
	    else {
		    ++MONSTER_ATTACKTIME;
        }
	}
	my->new_z = my->z;
	my->creatureHandleLiftZ();
}

void ratDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/rat.json.
	Overhaul::die(*my, RAT);
}
