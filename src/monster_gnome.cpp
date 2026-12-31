/*-------------------------------------------------------------------------------

	BARONY
	File: monster_gnome.cpp
	Desc: implements all of the gnome monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Species.hpp"
#include "content/GameScripts.hpp"
#include "main.hpp"
#include "content/Bodies.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "items.hpp"
#include "monster.hpp"
#include "engine/audio/sound.hpp"
#include "book.hpp"
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "content/Motion.hpp"
#include "prng.hpp"
#include "mod_tools.hpp"

enum GnomeVariant
{
	GNOME_DEFAULT,
	GNOME_THIEF_MELEE,
	GNOME_THIEF_RANGED
};

void initGnome(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = true;
	std::string gnome_type = myStats ? myStats->getAttribute("gnome_type") : "";
	if ( gnome_type.find("gnome2") != std::string::npos )
	{
		if ( gnome_type.find("gnome2F") != std::string::npos )
		{
			my->initMonster(Overhaul::Bodies::model(GNOME, "head_gnome2f", 0));
		}
		else
		{
			my->initMonster(Overhaul::Bodies::model(GNOME, "head_gnome2", 0));
		}
	}
	else
	{
		my->initMonster(Overhaul::Bodies::model(GNOME, "head", 0));
	}
	my->z = 2.25;

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, GNOME, gnome_type.find("gnome2") != std::string::npos ? "gnome2" : nullptr);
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

			if ( currentlevel >= 16 && rng.rand() % 5 >= 1 )
			{
				// gnome thieves
				if ( myStats->getAttribute("gnome_type") == "" )
				{
					gnome_type = "";
					if ( rng.rand() % 2 == 0 )
					{
						gnome_type = "gnome2";
					}
					else
					{
						gnome_type = "gnome2F";
					}

					if ( myStats->leader_uid == 0 && !my->flags[USERFLAG2] )
					{
						gnome_type += "_ranged";

						int numAllies = 2 + rng.rand() % 4;
						int i = 0;
						while ( i < numAllies )
						{
							Entity* entity = summonMonster(GNOME, my->x, my->y);
							if ( entity )
							{
								entity->parent = my->getUID();
								if ( Stat* followerStats = entity->getStats() )
								{
									followerStats->leader_uid = entity->parent;
									std::string followerType = rng.rand() % 2 ? "gnome2" : "gnome2F";
									if ( i % 2 == 0 || i % 3 == 0 )
									{
										followerType += "_melee";
									}
									else
									{
										followerType += "_ranged";
									}
									followerStats->setAttribute("gnome_type", followerType);
								}
								entity->seedEntityRNG(rng.getU32());
							}
							++i;
						}
						if ( !strcmp(myStats->name, "") )
						{
							strcpy(myStats->name, Language::get(6303));
						}
					}
					else
					{
						gnome_type += rng.rand() % 2 ? "_melee" : "_ranged";
					}

					if ( gnome_type.find("gnome2F") != std::string::npos )
					{
						my->sprite = Overhaul::Bodies::model(GNOME, "head_gnome2f", 0);
					}
					else
					{
						my->sprite = Overhaul::Bodies::model(GNOME, "head_gnome2", 0);
					}
					myStats->setAttribute("gnome_type", gnome_type);
				}
			}

			if ( myStats->getAttribute("gnome_type").find("gnome2") != std::string::npos )
			{
				if ( !strcmp(myStats->name, "") )
				{
					strcpy(myStats->name, Language::get(6302));
				}
			}

			if ( myStats->getAttribute("gnome_type").find("gnome2F") != std::string::npos )
			{
				myStats->sex = sex_t::FEMALE;
				Overhaul::applySounds(*my, myStats, GNOME, "gnome2");
			}
			else if ( myStats->getAttribute("gnome_type").find("gnome2") != std::string::npos )
			{
				myStats->sex = sex_t::MALE;
				Overhaul::applySounds(*my, myStats, GNOME, "gnome2");
			}

			GnomeVariant gnomeVariant = GNOME_DEFAULT;
			if ( myStats->getAttribute("gnome_type").find("_ranged") != std::string::npos )
			{
				gnomeVariant = GNOME_THIEF_RANGED;
			}
			else if ( myStats->getAttribute("gnome_type").find("_melee") != std::string::npos )
			{
				gnomeVariant = GNOME_THIEF_MELEE;
			}

			if ( gnomeVariant != GNOME_DEFAULT )
			{
				myStats->HP = 80;
				myStats->MAXHP = myStats->HP;
				myStats->OLDHP = myStats->HP;

				myStats->CON = 8;
				myStats->PER = 5;
				myStats->STR = 7;
				myStats->LVL = 10;
				myStats->DEX = 5;
				if ( rng.rand() % 2 )
				{
					myStats->GOLD = 15;
					myStats->RANDOM_GOLD = 15;
				}
				else
				{
					myStats->GOLD = 0;
					myStats->RANDOM_GOLD = 0;
				}
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants

			// random effects
			if ( Overhaul::rollsAsleep(rng, GNOME) && myStats->getAttribute("spawn_no_sleep") == "" )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = Overhaul::sleepTurns(rng, GNOME);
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

			// The rolled gear and drops are in lua/builtin/spawn_gnome.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems, { { "gnomeVariant", static_cast<int>(gnomeVariant) }, { "secondKind", gnome_type == "gnome2" || gnome_type == "gnome2F" } });
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/gnome.json.
	Overhaul::Bodies::create(*my, myStats, GNOME, actGnomeLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actGnomeLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void gnomeDie(Entity* my)
{
	if ( !my ) { return; }
	for ( int c = 0; c < 10; c++ )
	{
		Entity* entity = spawnGib(my);
		if ( entity )
		{
		    if (c < 6) {
		        entity->sprite = 295 + c;
		        entity->skill[5] = 1; // poof
		    }
			serverSpawnGibForClient(entity);
		}
	}

	if ( my->getStats() && my->getStats()->getAttribute("gnome_type").find("gnome2") != std::string::npos )
	{
		// underlings flee on leader death
		if ( my->getStats() && my->getStats()->killer_uid != 0 )
		{
			Entity* killer = uidToEntity(my->getStats()->killer_uid);
			if ( killer && (killer->behavior == &actPlayer || killer->behavior == &actMonster) )
			{
				bool affected = false;
				for ( node_t* node = map.creatures->first; node != nullptr; node = node->next )
				{
					Entity* entity = (Entity*)node->element;
					if ( entity && entity->getStats() && entity->getStats()->leader_uid == my->getUID() )
					{
						if ( entity->isMobile() )
						{
							Entity* ohit = hit.entity;
							real_t tangent = atan2(entity->y - my->y, entity->x - my->x);
							lineTraceTarget(my, my->x, my->y, tangent, 128.0, 0, false, entity); // trace to leader
							if ( hit.entity != entity )
							{
								tangent = atan2(entity->y - killer->y, entity->x - killer->x);
								lineTraceTarget(killer, killer->x, killer->y, tangent, 128.0, 0, false, entity); // trace to killer
							}
							if ( hit.entity == entity )
							{
								if ( entity->setEffect(EFF_FEAR, true, TICKS_PER_SECOND * 5, true) )
								{
									entity->monsterAcquireAttackTarget(*killer, MONSTER_STATE_PATH);
									entity->monsterFearfulOfUid = killer->getUID();
									playSoundEntity(entity, 687, 128); // fear.ogg
									affected = true;
								}
							}
							entity->getStats()->leader_uid = 0;
							hit.entity = ohit;
						}
					}
				}
				if ( affected )
				{
					int player = -1;
					if ( killer->behavior == &actPlayer )
					{
						player = killer->skill[2];
					}
					else if ( Entity* leader = killer->monsterAllyGetPlayerLeader() )
					{
						player = leader->skill[2];
					}
					if ( player >= 0 )
					{
						messagePlayerColor(player, MESSAGE_COMBAT, makeColorRGB(0, 255, 0), Language::get(6265));
					}
				}
			}
		}
		playSoundEntity(my, 698 + local_rng.rand() % 4, 128);
	}
	else
	{
		playSoundEntity(my, 225 + local_rng.rand() % 4, 128);
	}

	my->spawnBlood();

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}


void gnomeMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	monsterDebugModels(my, &dist);
	Overhaul::Motions::humanoid(my, myStats, dist, GNOME);
}
