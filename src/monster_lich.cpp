/*-------------------------------------------------------------------------------

	BARONY
	File: monster_lich.cpp
	Desc: implements all of the lich monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Rig.hpp"
#include "content/Species.hpp"
#include "content/GameScripts.hpp"
#include "main.hpp"
#include "content/Bodies.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "monster.hpp"
#include "engine/audio/sound.hpp"
#include "items.hpp"
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "scores.hpp"
#include "prng.hpp"

void initLich(Entity* my, Stat* myStats)
{
	int c;

	my->flags[BURNABLE] = false;
	my->flags[UPDATENEEDED] = true;
	my->flags[INVISIBLE] = false;

	my->z = -2;
	my->yaw = PI;
	my->initMonster(274);
	my->skill[29] = 120;

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, LICH);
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

			if ( myStats->HP == 1000 )
			{
				for ( c = 0; c < MAXPLAYERS; ++c )
				{
					if ( !client_disconnected[c] )
					{
						myStats->MAXHP += 250;
					}
				}
				myStats->HP = myStats->MAXHP;
				myStats->OLDHP = myStats->HP;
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

			// The rolled gear and drops are in lua/builtin/spawn_lich.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems);
		}
	}

	// right arm
	// Which limbs, and their stock models, are in definitions/bodies/lich.json.
	Overhaul::Bodies::create(*my, myStats, LICH, actLichLimb);
}

void lichDie(Entity* my)
{
	node_t* node, *nextnode;
	int c;
	for ( c = 0; c < 20; c++ )
	{
		Entity* entity = spawnGib(my);
		if ( entity )
		{
			switch ( c )
			{
				case 0:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_1", 0);
					break;
				case 1:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_2", 0);
					break;
				case 2:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_3", 0);
					break;
				case 3:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_4", 0);
					break;
				case 4:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_5", 0);
					break;
				case 5:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_6", 0);
					break;
				case 6:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_7", 0);
					break;
				case 7:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_8", 0);
					break;
				case 8:
					entity->sprite = Overhaul::Bodies::model(LICH, "gib_9", 0);
					break;
				default:
					break;
			}
			serverSpawnGibForClient(entity);
		}
	}

	my->removeMonsterDeathNodes();

	//playSoundEntity(my, 94, 128);
	my->removeLightField();
	// kill all other monsters on the level
	for ( node = map.creatures->first; node != nullptr; node = nextnode ) //Only searching for monsters, so don't search full map.entities.
	{
		nextnode = node->next;
		Entity* entity = (Entity*)node->element;
		if ( entity == my )
		{
			continue;
		}
		if ( entity->behavior == &actMonster && !entity->monsterAllyGetPlayerLeader() )
		{
			spawnExplosion(entity->x, entity->y, entity->z);
			Stat* stats = entity->getStats();
			if ( stats && achievementObserver.checkUidIsFromPlayer(stats->leader_uid) < 0 )
			{
				if ( stats->type != HUMAN )
				{
					stats->HP = 0;
				}
			}
		}
	}
	for ( c = 0; c < MAXPLAYERS; c++ )
	{
		playSoundPlayer(c, 153, 128);
		steamAchievementClient(c, "BARONY_ACH_LICH_HUNTER");
		if ( completionTime < 20 * 60 * TICKS_PER_SECOND
			&& currentlevel >= 20 )
		{
			//messagePlayer(c, "completion time: %d", completionTime);
			steamAchievementClient(c, "BARONY_ACH_BOOTS_OF_SPEED");
		}

	}

	if ( multiplayer == SERVER )
	{
		for ( c = 1; c < MAXPLAYERS; c++ )
		{
			if ( client_disconnected[c] || players[c]->isLocalPlayer() )
			{
				continue;
			}
			strcpy((char*)net_packet->data, "BDTH");
			net_packet->address.host = net_clients[c - 1].host;
			net_packet->address.port = net_clients[c - 1].port;
			net_packet->len = 4;
			sendPacketSafe(net_sock, -1, net_packet, c - 1);
		}
	}
	spawnExplosion(my->x, my->y, my->z);
	list_RemoveNode(my->mynode);
	return;
}

void actLichLimb(Entity* my)
{
	my->actMonsterLimb();
}

void lichAnimate(Entity* my, double dist)
{
	// The boss's glow and second phase. How the limbs move is in definitions/bodies/lich.json.
	Stat* myStats = nullptr;
	my->removeLightField();
	if ( multiplayer != CLIENT )
	{
		myStats = my->getStats();
		if ( myStats->HP > myStats->MAXHP / 2 )
		{
			my->light = addLight(my->x / 16, my->y / 16, "herx_glow");
		}
		else if ( !my->monsterLichBattleState )
		{
			my->monsterLichBattleState = 1;
			serverUpdateEntitySkill(my, 27);
		}
	}
	else if ( !my->monsterLichBattleState )
	{
		my->light = addLight(my->x / 16, my->y / 16, "herx_glow");
	}
	Overhaul::Rigs::run(my, myStats, dist, LICH);
}
