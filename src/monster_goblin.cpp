/*-------------------------------------------------------------------------------

	BARONY
	File: monster_goblin.cpp
	Desc: implements all of the goblin monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "main.hpp"
#include "content/Bodies.hpp"
#include "content/Motion.hpp"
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
#include "mod_tools.hpp"

void initGoblin(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = true;

	//Sprite 180 = Goblin head model.
	my->initMonster(180);
	my->z = 0;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 60;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 98;
		MONSTER_IDLEVAR = 3;
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
		    if (myStats->sex == FEMALE)
		    {
		        my->sprite = 1039;
		    }
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants
			bool potatoking = false;
			const bool boss =
			    rng.rand() % 50 == 0 &&
			    !my->flags[USERFLAG2] &&
			    !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS];
			if ( (boss || (*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED])) && myStats->leader_uid == 0 )
			{
			    potatoking = true;
				myStats->setAttribute("special_npc", "potato king");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
			    myStats->sex = MALE;
				myStats->HP = 120;
				myStats->MAXHP = 120;
				myStats->OLDHP = myStats->HP;
				myStats->STR += 6;
				int status = DECREPIT + (currentlevel > 5) + (currentlevel > 15) + (currentlevel > 20);
				myStats->weapon = newItem(ARTIFACT_MACE, static_cast<Status>(status), 1, 1, rng.rand(), true, nullptr);
				myStats->helmet = newItem(HAT_JESTER, SERVICABLE, 3 + rng.rand() % 3, 1, rng.rand(), false, nullptr);

				int c;
				for ( c = 0; c < 3; c++ )
				{
					Entity* entity = summonMonster(GOBLIN, my->x, my->y);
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
			if ( rng.rand() % 8 == 0 && myStats->getAttribute("spawn_no_sleep") == "" )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = 1800 + rng.rand() % 1800;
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
					break;
				default:
					break;
			}

			if (!potatoking) {

			    //give weapon
			    if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
			    {
				    switch ( rng.rand() % 10 )
				    {
					    case 0:
					    case 1:
					    case 2:
						    myStats->weapon = newItem(SHORTBOW, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 3:
					    case 4:
					    case 5:
						    myStats->weapon = newItem(BRONZE_AXE, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 6:
					    case 7:
						    myStats->weapon = newItem(IRON_MACE, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 8:
						    myStats->weapon = newItem(IRON_AXE, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 9:
						    myStats->weapon = newItem(MAGICSTAFF_FIRE, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
				    }
			    }

			    if ( myStats->weapon && isMeleeWeapon(*myStats->weapon) )
			    {
				    myStats->CHR = -3; // don't retreat
			    }

			    //give shield
			    if ( myStats->shield == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_SHIELD] == 1 )
			    {
				    if ( myStats->weapon && isRangedWeapon(*myStats->weapon) )
				    {
					    my->monsterGenerateQuiverItem(myStats);
				    }
				    else
				    {
					    // give shield
					    switch ( rng.rand() % 10 )
					    {
						    case 0:
						    case 1:
							    myStats->shield = newItem(TOOL_TORCH, SERVICABLE, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							    break;
						    case 2:
						    case 3:
						    case 4:
							    break;
						    case 5:
						    case 6:
							    myStats->shield = newItem(WOODEN_SHIELD, DECREPIT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							    break;
						    case 7:
						    case 8:
							    myStats->shield = newItem(BRONZE_SHIELD, DECREPIT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							    break;
						    case 9:
							    myStats->shield = newItem(IRON_SHIELD, DECREPIT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							    break;
					    }
				    }
			    }

			    // give cloak
			    if ( myStats->cloak == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_CLOAK] == 1 )
			    {
				    switch ( rng.rand() % 10 )
				    {
					    case 0:
					    case 1:
					    case 2:
					    case 3:
					    case 4:
					    case 5:
						    break;
					    case 6:
					    case 7:
					    case 8:
						    myStats->cloak = newItem(CLOAK, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 9:
						    myStats->cloak = newItem(CLOAK_MAGICREFLECTION, WORN, 0, 1, rng.rand(), false, nullptr);
						    break;
				    }
			    }

			    // give helmet
			    if ( myStats->helmet == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_HELM] == 1 )
			    {
				    switch ( rng.rand() % 10 )
				    {
					    case 0:
					    case 1:
							break;
					    case 2:
							myStats->helmet = newItem(static_cast<ItemType>(HAT_WOLF_HOOD + rng.rand() % 4), 
								WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 3:
					    case 4:
						    myStats->helmet = newItem(HAT_PHRYGIAN, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 5:
						    myStats->helmet = newItem(HAT_WIZARD, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 6:
							if ( myStats->weapon && itemCategory(myStats->weapon) == MAGICSTAFF )
							{
								myStats->helmet = newItem(HAT_HEADDRESS, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							}
					    case 7:
						    myStats->helmet = newItem(LEATHER_HELM, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 8:
					    case 9:
						    myStats->helmet = newItem(IRON_HELM, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
				    }
			    }

			    // give armor
			    if ( myStats->breastplate == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_ARMOR] == 1 )
			    {
				    switch ( rng.rand() % 10 )
				    {
					    case 0:
					    case 1:
					    case 2:
					    case 3:
					    case 4:
						    break;
					    case 5:
					    case 6:
					    case 7:
						    myStats->breastplate = newItem(LEATHER_BREASTPIECE, DECREPIT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
					    case 8:
					    case 9:
						    myStats->breastplate = newItem(IRON_BREASTPIECE, DECREPIT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						    break;
				    }
			    }

				if ( myStats->mask == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_MASK] == 1 )
				{
					switch ( rng.rand() % 20 )
					{
					case 0:
						myStats->mask = newItem(MASK_GRASS_SPRIG, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						break;
					default:
						break;
					}
				}
			}
		}
	}

	// Which limbs, and their stock models, are in definitions/bodies/goblin.json.
	Overhaul::Bodies::create(*my, myStats, GOBLIN, actGoblinLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actGoblinLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void goblinDie(Entity* my)
{
	Entity* gib = spawnGib(my);
	gib->skill[5] = 1; // poof
	gib->sprite = my->sprite;
	serverSpawnGibForClient(gib);
	for ( int c = 0; c < 8; c++ )
	{
		Entity* gib = spawnGib(my);
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	playSoundEntity(my, 63 + local_rng.rand() % 3, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}

#define GOBLINWALKSPEED .13

void goblinMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::humanoid(my, myStats, dist, GOBLIN);
}

bool Entity::goblinCanWieldItem(const Item& item) const
{
	Stat* myStats = getStats();
	if ( !myStats )
	{
		return false;
	}

	if ( monsterAllyIndex >= 0 && (monsterAllyClass != ALLY_CLASS_MIXED || item.interactNPCUid == getUID()) )
	{
		return monsterAllyEquipmentInClass(item);
	}

	switch ( itemCategory(&item) )
	{
		case WEAPON:
			return true;
		case ARMOR:
			return true;
		case MAGICSTAFF:
			return true;
		case THROWN:
			return true;
		case TOOL:
			if ( itemTypeIsQuiver(item.type) )
			{
				return true;
			}
			break;
		default:
			return false;
	}

	return false;
}
