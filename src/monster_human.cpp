/*-------------------------------------------------------------------------------

	BARONY
	File: monster_human.cpp
	Desc: implements all of the human monster's code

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
#include "classdescriptions.hpp"
#include "player.hpp"
#include "prng.hpp"
#include "scores.hpp"
#include "mod_tools.hpp"

void initHuman(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(113);
	my->z = -1;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = -1;
		MONSTER_SPOTVAR = 1;
		MONSTER_IDLESND = -1;
		MONSTER_IDLEVAR = 1;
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

			my->createPathBoundariesNPC();

			bool isDefaultStats = isMonsterStatsDefault(*myStats);

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// special human variant (named or Zap Brigadier), do not generate any other items
			int specialMonsterVariant = 0;

			// boss variants
			// generate special loadout
			if ( my->monsterSpecialTimer == 0 )
			{
				if ( ((*cvar_summonBosses && conductGameChallenges[CONDUCT_CHEATS_ENABLED]) || rng.rand() % 25 == 0) && !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS]
					&& strcmp(myStats->name, "scriptNPC") && myStats->MISC_FLAGS[STAT_FLAG_NPC] == 0
					&& myStats->leader_uid == 0 )
				{
					specialMonsterVariant = 1;
					int specialMonsterType = rng.rand() % 10;
					if ( !strncmp(map.name, "Mages Guild", 11) )
					{
						while ( specialMonsterType == 6 ) // 2 spiders that spawn cause aggro issues in Hamlet.
						{
							specialMonsterType = rng.rand() % 10;
						}
					}
					switch ( specialMonsterType )
					{
						case 0:
							// red riding hood
							myStats->setAttribute("special_npc", "red riding hood");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 2;
							myStats->sex = FEMALE;
							myStats->LVL = 1;
							myStats->HP = 10;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 10;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 0;
							myStats->DEX = 0;
							myStats->CON = 0;
							myStats->INT = -2;
							myStats->PER = -2;
							myStats->CHR = 4;
							myStats->helmet = newItem(HAT_HOOD_RED, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							myStats->cloak = newItem(CLOAK, EXCELLENT, 1, 1, 2, false, nullptr);
							myStats->weapon = newItem(QUARTERSTAFF, EXCELLENT, 1, 1, rng.rand(), false, nullptr);

							// one for my friends
							newItem(HAT_WOLF_HOOD, EXCELLENT, 1, 1, rng.rand(), false, &myStats->inventory);
							break;
						case 1:
						{
							// king arthur
							myStats->setAttribute("special_npc", "king arthur");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 0;
							myStats->sex = MALE;
							myStats->LVL = 10;
							myStats->HP = 100;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 100;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 10;
							myStats->DEX = 5;
							myStats->CON = 5;
							myStats->INT = 5;
							myStats->PER = 5;
							myStats->CHR = 5;
							myStats->breastplate = newItem(STEEL_BREASTPIECE, EXCELLENT, 1, 1, 1, true, nullptr);
							myStats->gloves = newItem(GAUNTLETS, EXCELLENT, 1, 1, 1, true, nullptr);
							myStats->shoes = newItem(STEEL_BOOTS, EXCELLENT, 1, 1, 1, true, nullptr);
							myStats->cloak = newItem(CLOAK, EXCELLENT, 2, 1, 2, true, nullptr);
							int status = DECREPIT + (currentlevel > 5) + (currentlevel > 15) + (currentlevel > 20);
							myStats->weapon = newItem(ARTIFACT_SWORD, static_cast<Status>(status), 1, 1, rng.rand(), true, nullptr);
							myStats->shield = newItem(STEEL_SHIELD_RESISTANCE, EXCELLENT, 1, 1, 1, true, nullptr);
							myStats->helmet = newItem(HAT_CROWNED_HELM, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							break;
						}
						case 2:
							// merlin
							myStats->setAttribute("special_npc", "merlin");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 5;
							myStats->sex = MALE;
							myStats->LVL = 10;
							myStats->HP = 60;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 200;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 2;
							myStats->DEX = 2;
							myStats->CON = 3;
							myStats->INT = 11;
							myStats->PER = 10;
							myStats->CHR = 2;
							myStats->helmet = newItem(HAT_WIZARD, EXCELLENT, 2, 1, 2, false, nullptr);
							myStats->shoes = newItem(LEATHER_BOOTS_SPEED, EXCELLENT, 2, 1, 2, false, nullptr);
							myStats->cloak = newItem(CLOAK_PROTECTION, EXCELLENT, 5, 1, 3, false, nullptr);
							myStats->weapon = newItem(MAGICSTAFF_LIGHTNING, EXCELLENT, 2, 1, 2, false, nullptr);
							myStats->amulet = newItem(AMULET_MAGICREFLECTION, EXCELLENT, 2, 1, 2, false, nullptr);
							myStats->mask = newItem(MASK_PIPE, EXCELLENT, rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 3:
							// robin hood
							myStats->setAttribute("special_npc", "robin hood");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 1;
							myStats->sex = MALE;
							myStats->LVL = 5;
							myStats->HP = 70;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 50;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 3;
							myStats->DEX = 5;
							myStats->CON = 3;
							myStats->INT = 2;
							myStats->PER = 3;
							myStats->CHR = 5;
							myStats->gloves = newItem(GLOVES, EXCELLENT, 1, 1, 3, true, nullptr);
							myStats->shoes = newItem(LEATHER_BOOTS, SERVICABLE, 1, 1, 3, true, nullptr);
							myStats->cloak = newItem(CLOAK, EXCELLENT, 1, 1, 0, true, nullptr);
							myStats->weapon = newItem(SHORTBOW, EXCELLENT, 1, 1, 3, true, nullptr);
							myStats->helmet = newItem(HAT_BYCOCKET, EXCELLENT, 1 + rng.rand() % 2, 1, 0, false, nullptr);
							break;
						case 4:
							// conan
							myStats->setAttribute("special_npc", "conan the barbarian");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 7;
							myStats->sex = MALE;
							myStats->LVL = 10;
							myStats->HP = 100;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 20;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 10;
							myStats->DEX = 5;
							myStats->CON = 10;
							myStats->INT = 3;
							myStats->PER = 3;
							myStats->CHR = 20;
							myStats->helmet = newItem(HAT_CROWN, EXCELLENT, 1, 1, 1 + (rng.rand() / 2), false, nullptr);
							myStats->shield = newItem(WOODEN_SHIELD, EXCELLENT, 2, 1, rng.rand(), false, nullptr);
							myStats->weapon = newItem(STEEL_AXE, EXCELLENT, 2, 1, rng.rand(), false, nullptr);
							break;
						case 5:
							// othello
							myStats->setAttribute("special_npc", "othello");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 14;
							myStats->sex = MALE;
							myStats->LVL = 10;
							myStats->HP = 50;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 20;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 3;
							myStats->DEX = 3;
							myStats->CON = 3;
							myStats->INT = 3;
							myStats->PER = 0;
							myStats->CHR = 30;
							myStats->gloves = newItem(BRACERS, EXCELLENT, -1, 1, rng.rand(), false, nullptr);
							myStats->breastplate = newItem(IRON_BREASTPIECE, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							myStats->weapon = newItem(STEEL_SWORD, EXCELLENT, 2, 1, rng.rand(), false, nullptr);
							myStats->cloak = newItem(CLOAK, EXCELLENT, 0, 1, 2, false, nullptr);
							myStats->helmet = newItem(HAT_TURBAN, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							break;
						case 6:
						{
							// anansi
							myStats->setAttribute("special_npc", "anansi");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 15;
							myStats->sex = MALE;
							myStats->LVL = 20;
							myStats->HP = 100;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 100;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 10;
							myStats->DEX = 8;
							myStats->CON = 5;
							myStats->INT = 20;
							myStats->PER = 20;
							myStats->CHR = 10;
							myStats->helmet = newItem(HAT_CIRCLET_WISDOM, EXCELLENT, -2 + rng.rand() % 5, 1, rng.rand(), false, nullptr);
							int status = DECREPIT + (currentlevel > 5) + (currentlevel > 15) + (currentlevel > 20);
							myStats->weapon = newItem(ARTIFACT_MACE, static_cast<Status>(status), 1, 1, rng.rand(), false, nullptr);
							int c;
							for ( c = 0; c < 2; c++ )
							{
								Entity* entity = summonMonster(SPIDER, my->x, my->y);
								if ( entity )
								{
									entity->parent = my->getUID();
									entity->flags[USERFLAG2] = true;
									if ( Stat* followerStats = entity->getStats() )
									{
										followerStats->leader_uid = entity->parent;
									}
									entity->seedEntityRNG(rng.getU32());
								}
							}
							newItem(SPELLBOOK_SPIDER_FORM, DECREPIT, 0, 1, rng.rand(), false, &myStats->inventory);
							break;
						}
						case 7:
							// oya
							myStats->setAttribute("special_npc", "oya");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 13;
							myStats->sex = FEMALE;
							myStats->LVL = 20;
							myStats->HP = 100;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 100;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 4;
							myStats->DEX = 10;
							myStats->CON = 2;
							myStats->INT = 20;
							myStats->PER = 10;
							myStats->CHR = 10;
							myStats->cloak = newItem(CLOAK_PROTECTION, EXCELLENT, 3, 1, 1, false, nullptr);
							myStats->helmet = newItem(HAT_HOOD, EXCELLENT, 3, 1, 1, false, nullptr);
							break;
						case 8:
						{
							// vishpala
							myStats->setAttribute("special_npc", "vishpala");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 17;
							myStats->sex = FEMALE;
							myStats->LVL = 10;
							myStats->HP = 70;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 20;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 10;
							myStats->DEX = 5;
							myStats->CON = 5;
							myStats->INT = 5;
							myStats->PER = 5;
							myStats->CHR = 10;
							myStats->cloak = newItem(CLOAK, EXCELLENT, 0, 1, 2, false, nullptr);
							myStats->breastplate = newItem(IRON_BREASTPIECE, EXCELLENT, 0, 1, rng.rand(), false, nullptr);
							myStats->shoes = newItem(IRON_BOOTS, EXCELLENT, 0, 1, rng.rand(), false, nullptr);
							int status = DECREPIT + (currentlevel > 5) + (currentlevel > 15) + (currentlevel > 20);
							myStats->weapon = newItem(ARTIFACT_SPEAR, static_cast<Status>(status), 1, 1, rng.rand(), false, nullptr);
							myStats->shield = newItem(BRONZE_SHIELD, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							break;
						}
						case 9:
							// kali
							myStats->setAttribute("special_npc", "kali");
							strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
							myStats->stat_appearance = 15;
							myStats->sex = FEMALE;
							myStats->LVL = 20;
							myStats->HP = 200;
							myStats->MAXHP = myStats->HP;
							myStats->MP = 200;
							myStats->MAXMP = myStats->MP;
							myStats->STR = 5;
							myStats->DEX = 5;
							myStats->CON = 5;
							myStats->INT = 20;
							myStats->PER = 20;
							myStats->CHR = 20;
							myStats->cloak = newItem(CLOAK_MAGICREFLECTION, EXCELLENT, 1, 1, 2, false, nullptr);
							myStats->shoes = newItem(LEATHER_BOOTS_SPEED, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							myStats->weapon = newItem(SPELLBOOK_FIREBALL, EXCELLENT, 1, 1, rng.rand(), false, nullptr);
							myStats->helmet = newItem(HAT_CIRCLET, EXCELLENT, 2, 1, rng.rand(), false, nullptr);
							break;
						default:
							break;
					}
				}
			}
			else
			{
				specialMonsterVariant = 1;
				// zap brigadier
				myStats->setAttribute("special_npc", "zap brigadier");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				myStats->stat_appearance = 1;
				myStats->sex = static_cast<sex_t>(rng.rand() % 2);
				myStats->LVL = 10;
				myStats->HP = 100;
				myStats->MAXHP = myStats->HP;
				myStats->MP = 200;
				myStats->MAXMP = myStats->MP;
				myStats->STR = 3;
				myStats->DEX = 3;
				myStats->CON = 3;
				myStats->INT = 3;
				myStats->PER = 10;
				myStats->CHR = 10;
				myStats->helmet = newItem(HAT_HOOD, EXCELLENT, 2, 1, 3, false, nullptr);
				myStats->gloves = newItem(GLOVES, EXCELLENT, 0, 1, 2, false, nullptr);
				myStats->shoes = newItem(LEATHER_BOOTS_SPEED, EXCELLENT, 0, 1, 2, false, nullptr);
				myStats->breastplate = newItem(LEATHER_BREASTPIECE, EXCELLENT, 0, 1, 2, false, nullptr);
				myStats->cloak = newItem(CLOAK_PROTECTION, EXCELLENT, 2, 1, 3, false, nullptr);
				myStats->weapon = newItem(MAGICSTAFF_LIGHTNING, EXCELLENT, 1, 1, 2, false, nullptr);
				myStats->amulet = newItem(AMULET_MAGICREFLECTION, EXCELLENT, 1, 1, 2, false, nullptr);
			}

			// random effects
			if ( rng.rand() % 10 == 0 && strcmp(myStats->name, "scriptNPC") && myStats->MISC_FLAGS[STAT_FLAG_NPC] == 0 && myStats->getAttribute("spawn_no_sleep") == "" )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = 1800 + rng.rand() % 1800;
			}

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats);
			//max limit of 6 custom items per entity.

			// count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			if ( specialMonsterVariant == 0 && isDefaultStats )
			{
				if ( my->monsterStoreType == 0 && currentlevel > 5 )
				{
					my->monsterStoreType = (currentlevel / 5) * 3 + (rng.rand() % 4); // scale humans with depth.  3 LVL each 5 floors, + 0-3.
				}
				myStats->EXP += 100 * my->monsterStoreType; // apply experience to level up the humans with floor depth.
				while ( myStats->EXP >= 100 )
				{
					myStats->LVL++;
					int increasestat[3] = { 0, 0, 0 };
					Entity::monsterRollLevelUpStats(increasestat);
					for ( int i = 0; i < 3; i++ )
					{
						switch ( increasestat[i] )
						{
						case STAT_STR:
							myStats->STR++;
							break;
						case STAT_DEX:
							myStats->DEX++;
							break;
						case STAT_CON:
							myStats->CON++;
							break;
						case STAT_INT:
							myStats->INT++;
							break;
						case STAT_PER:
							myStats->PER++;
							break;
						case STAT_CHR:
							myStats->CHR++;
							break;
						default:
							break;
						}
					}
					myStats->HP += HP_MOD;
					myStats->MAXHP += HP_MOD;
					myStats->EXP -= 100;
				}
			}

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

			if ( specialMonsterVariant == 0 )
			{
				// generate random equipment if not a named special human


				//give weapon
				if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
				{
					switch ( rng.rand() % 10 )
					{
						case 0:
						case 1:
							myStats->weapon = newItem(SHORTBOW, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 2:
							myStats->weapon = newItem(BRONZE_AXE, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 3:
							myStats->weapon = newItem(BRONZE_MACE, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 4:
							myStats->weapon = newItem(IRON_MACE, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 5:
							myStats->weapon = newItem(BRONZE_SWORD, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 6:
							myStats->weapon = newItem(IRON_SPEAR, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 7:
							myStats->weapon = newItem(IRON_AXE, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 8:
							myStats->weapon = newItem(IRON_SWORD, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 9:
							myStats->weapon = newItem(CROSSBOW, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
					}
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
						switch ( rng.rand() % 10 )
						{
							case 0:
							case 1:
							case 2:
								myStats->shield = newItem(TOOL_TORCH, SERVICABLE, 0, 1, rng.rand(), false, nullptr);
								break;
							case 3:
							case 4:
								break;
							case 5:
							case 6:
								myStats->shield = newItem(WOODEN_SHIELD, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
							case 7:
							case 8:
								myStats->shield = newItem(BRONZE_SHIELD, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
							case 9:
								myStats->shield = newItem(IRON_SHIELD, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
						}
					}
				}

				// give helmet
				if ( myStats->helmet == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_HELM] == 1 )
				{
					if ( myStats->weapon && isRangedWeapon(*myStats->weapon) && rng.rand() % 4 == 0 )
					{
						myStats->helmet = newItem(HAT_BYCOCKET, WORN, 0, 1, rng.rand(), false, nullptr);
					}
					else
					{
						switch ( rng.rand() % 13 )
						{
							case 0:
							case 1:
							case 2:
								break;
							case 3:
								myStats->helmet = newItem(HAT_HOOD, WORN, 0, 1, rng.rand() % 4, false, nullptr);
								break;
							case 4:
								myStats->helmet = newItem(HAT_PHRYGIAN, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
							case 5:
								myStats->helmet = newItem(HAT_WIZARD, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
							case 6:
							case 7:
								myStats->helmet = newItem(LEATHER_HELM, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
							case 8:
							case 9:
								myStats->helmet = newItem(IRON_HELM, WORN, 0, 1, rng.rand(), false, nullptr);
								break;
							case 10:
							case 11:
							case 12:
							{
								switch ( rng.rand() % 5 )
								{
								case 0:
									myStats->helmet = newItem(HAT_BANDANA, WORN, 0, 1, rng.rand(), false, nullptr);
									break;
								case 1:
									myStats->helmet = newItem(HELM_MINING, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), false, nullptr);
									break;
								case 2:
									myStats->helmet = newItem(HAT_HOOD_ASSASSIN, WORN, 0, 1, rng.rand(), false, nullptr);
									break;
								case 3:
									myStats->helmet = newItem(HAT_HOOD_WHISPERS, WORN, 0, 1, rng.rand(), false, nullptr);
									break;
								case 4:
									if ( myStats->sex == sex_t::FEMALE && rng.rand() % 2 == 0 )
									{
										myStats->helmet = newItem(HAT_SILKEN_BOW, WORN, 0, 1, rng.rand(), false, nullptr);
									}
									else
									{
										myStats->helmet = newItem(HAT_PLUMED_CAP, WORN, 0, 1, rng.rand(), false, nullptr);
									}
									break;
								default:
									break;
								}
							}
								break;
							default:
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
							myStats->cloak = newItem(CLOAK, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 9:
							myStats->cloak = newItem(CLOAK_MAGICREFLECTION, WORN, 0, 1, rng.rand(), false, nullptr);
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
							myStats->breastplate = newItem(LEATHER_BREASTPIECE, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 8:
						case 9:
							myStats->breastplate = newItem(IRON_BREASTPIECE, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
					}
				}

				// give gloves
				if ( myStats->gloves == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_GLOVES] == 1 )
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
							myStats->gloves = newItem(GLOVES, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 8:
						case 9:
							myStats->gloves = newItem(GAUNTLETS, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
					}
				}

				// give boots
				if ( myStats->shoes == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_BOOTS] == 1 )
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
							myStats->shoes = newItem(LEATHER_BOOTS, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						case 8:
						case 9:
							myStats->shoes = newItem(IRON_BOOTS, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
					}
				}

				// give mask
				if ( myStats->mask == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_MASK] == 1 )
				{
					if ( !(myStats->weapon && isRangedWeapon(*myStats->weapon)) )
					{
						switch ( rng.rand() % 20 )
						{
						case 0:
							if ( currentlevel >= 15 )
							{
								myStats->mask = newItem(MASK_CRYSTAL_VISOR, WORN, 0, 1, rng.rand(), false, nullptr);
							}
							else
							{
								myStats->mask = newItem(MASK_STEEL_VISOR, WORN, 0, 1, rng.rand(), false, nullptr);
							}
							break;
						case 1:
							myStats->mask = newItem(MASK_EYEPATCH, WORN, 0, 1, rng.rand(), false, nullptr);
							break;
						default:
							break;
						}
					}
				}
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/human.json.
	Overhaul::Bodies::create(*my, myStats, HUMAN, actHumanLimb);

	if ( multiplayer == CLIENT )
	{
		my->sprite = 113; // human head model
		return;
	}

	// set head model
	if ( myStats->stat_appearance < 5 )
	{
		my->sprite = 113 + 12 * myStats->sex + myStats->stat_appearance;
	}
	else if ( myStats->stat_appearance == 5 )
	{
		my->sprite = 332 + myStats->sex;
	}
	else if ( myStats->stat_appearance >= 6 && myStats->stat_appearance < 12 )
	{
		my->sprite = 341 + myStats->sex * 13 + myStats->stat_appearance - 6;
	}
	else if ( myStats->stat_appearance >= 12 )
	{
		my->sprite = 367 + myStats->sex * 13 + myStats->stat_appearance - 12;
	}
	else
	{
		my->sprite = 113; // default
	}
}

void actHumanLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void humanDie(Entity* my)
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

	playSoundEntity(my, 28, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}

#define HUMANWALKSPEED .12

namespace
{
void guessLimbs(Entity& body, Stat*, int)
{
	if ( multiplayer != CLIENT ) { return; }
	for ( int i = LIMB_HUMANOID_TORSO; i <= LIMB_HUMANOID_LEFTARM; i++ )
	{
		body.humanSetLimbsClient(i);
	}
}

void guessLimb(Entity& body, int part)
{
	body.humanSetLimbsClient(part);
}
}

void humanMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::Hooks hooks;
	hooks.root = guessLimbs;
	hooks.clientModel = guessLimb;
	Overhaul::Motions::humanoid(my, myStats, dist, HUMAN, hooks);
}

bool Entity::humanCanWieldItem(const Item& item) const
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
			return false;
		case THROWN:
			return false;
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

void Entity::humanSetLimbsClient(int bodypart)
{
	int skinColor = 0;
	int sex = MALE;

	// get the skinColor/sex from the head sprite.

	if ( (sprite >= 113 && sprite < 118) 
		|| (sprite >= 125 && sprite < 130) 
		|| (sprite >= 332 && sprite < 334) )
	{
		skinColor = 0; // light.
		if ( (sprite >= 125 && sprite < 130)
			|| sprite == 333 )
		{
			sex = FEMALE;
		}
	}
	else if ( (sprite >= 341 && sprite < 347)
		|| (sprite >= 354 && sprite < 360) )
	{
		skinColor = 1; // medium.
		if ( sprite >= 354 && sprite < 360 )
		{
			sex = FEMALE;
		}
	}
	else if ( (sprite >= 367 && sprite < 373)
		|| (sprite >= 380 && sprite < 386) )
	{
		skinColor = 2; // dark.
		if ( sprite >= 380 && sprite < 386 )
		{
			sex = FEMALE;
		}
	}

	node_t* limbNode = list_Node(&this->children, bodypart);
	Entity* limb = nullptr;
	if ( limbNode )
	{
		limb = (Entity*)limbNode->element;
	}

	if ( !limb )
	{
		return;
	}

	switch ( bodypart )
	{
		case LIMB_HUMANOID_TORSO:
			switch ( skinColor )
			{
				case 1:
					limb->sprite = 334 + 13 * sex;
					break;
				case 2:
					limb->sprite = 360 + 13 * sex;
					break;
				default:
					limb->sprite = 106 + 12 * sex;
					break;
			}
			break;
		case LIMB_HUMANOID_RIGHTLEG:
			switch ( skinColor )
			{
				case 1:
					limb->sprite = 335 + 13 * sex;
					break;
				case 2:
					limb->sprite = 361 + 13 * sex;
					break;
				default:
					limb->sprite = 107 + 12 * sex;
					break;
			}
			break;
		case LIMB_HUMANOID_LEFTLEG:
			switch ( skinColor )
			{
				case 1:
					limb->sprite = 336 + 13 * sex;
					break;
				case 2:
					limb->sprite = 362 + 13 * sex;
					break;
				default:
					limb->sprite = 108 + 12 * sex;
					break;
			}
			break;
		case LIMB_HUMANOID_RIGHTARM:
			switch ( skinColor )
			{
				case 1:
					limb->sprite = 337 + 13 * sex;
					break;
				case 2:
					limb->sprite = 363 + 13 * sex;
					break;
				default:
					limb->sprite = 109 + 12 * sex;
					break;
			}
			break;
		case LIMB_HUMANOID_LEFTARM:
			switch ( skinColor )
			{
				case 1:
					limb->sprite = 338 + 13 * sex;
					break;
				case 2:
					limb->sprite = 364 + 13 * sex;
					break;
				default:
					limb->sprite = 110 + 12 * sex;
					break;
			}
			break;
	}
}
