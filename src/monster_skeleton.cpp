/*-------------------------------------------------------------------------------

	BARONY
	File: monster_skeleton.cpp
	Desc: implements all of the skeleton monster's code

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
#include "magic/magic.hpp"
#include "prng.hpp"
#include "scores.hpp"
#include "mod_tools.hpp"

void initSkeleton(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = false;

	//Sprite 229 = Skeleton head model
	my->initMonster(229);
	my->z = -0.5;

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
		    if ( myStats->sex == FEMALE )
		    {
		        my->sprite = 1103;
		    }
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			// apply random stat increases if set in stat_shared.cpp or editor

			if ( my->monsterAllySummonRank != 0 )
			{
				int rank = std::min(my->monsterAllySummonRank, 7);
				bool secondarySummon = true;
				if ( MonsterData_t::nameMatchesSpecialNPCName(*myStats, "skeleton knight") )
				{
					secondarySummon = false;
				}
				my->skeletonSummonSetEquipment(myStats, rank);
				myStats->GOLD = 0;
				my->light = addLight(my->x / 16, my->y / 16, "summoned_skeleton_glow");

				Entity* leader = uidToEntity(myStats->leader_uid);
				if ( leader )
				{
					Stat* leaderStats = leader->getStats();
					if ( leaderStats )
					{
						if ( !secondarySummon )
						{
							if ( leaderStats->playerSummonLVLHP != 0 ) // first stat initialisation if equal to 0
							{
								myStats->LVL = (leaderStats->playerSummonLVLHP & 0xFFFF0000) >> 16;
								myStats->MAXHP = leaderStats->playerSummonLVLHP & 0x0000FFFF;
								myStats->HP = myStats->MAXHP;
								myStats->OLDHP = myStats->MAXHP;

								myStats->STR = (leaderStats->playerSummonSTRDEXCONINT & 0xFF000000) >> 24;
								myStats->DEX = (leaderStats->playerSummonSTRDEXCONINT & 0x00FF0000) >> 16;
								myStats->CON = (leaderStats->playerSummonSTRDEXCONINT & 0x0000FF00) >> 8;
								myStats->INT = (leaderStats->playerSummonSTRDEXCONINT & 0x000000FF) >> 0;

								myStats->PER = (leaderStats->playerSummonPERCHR & 0xFF000000) >> 24;
								myStats->CHR = (leaderStats->playerSummonPERCHR & 0x00FF0000) >> 16;
							}
							else
							{
								// set variables for first time cast
								myStats->HP = 60;
								myStats->MAXHP = myStats->HP;
								myStats->OLDHP = myStats->HP;

								leaderStats->playerSummonLVLHP = (myStats->LVL << 16);
								leaderStats->playerSummonLVLHP |= (myStats->MAXHP);

								myStats->STR = std::max(1, myStats->STR);
								myStats->DEX = std::max(2, myStats->DEX);
								myStats->CON = std::max(0, myStats->CON);
								myStats->INT = std::max(0, myStats->INT);
								myStats->PER = std::max(0, myStats->PER);
								myStats->CHR = std::max(0, myStats->CHR);
								leaderStats->playerSummonSTRDEXCONINT = (myStats->STR << 24);
								leaderStats->playerSummonSTRDEXCONINT |= (myStats->DEX << 16);
								leaderStats->playerSummonSTRDEXCONINT |= (myStats->CON << 8);
								leaderStats->playerSummonSTRDEXCONINT |= (myStats->INT);

								leaderStats->playerSummonPERCHR = (myStats->PER << 24);
								leaderStats->playerSummonPERCHR |= (myStats->CHR << 16);
								leaderStats->playerSummonPERCHR |= (my->monsterAllySummonRank << 8);
							}
						}
						else
						{
							if ( leaderStats->playerSummon2LVLHP != 0 ) // first stat initialisation if equal to 0
							{
								myStats->LVL = (leaderStats->playerSummon2LVLHP & 0xFFFF0000) >> 16;
								myStats->MAXHP = leaderStats->playerSummon2LVLHP & 0x0000FFFF;
								myStats->HP = myStats->MAXHP;
								myStats->OLDHP = myStats->MAXHP;

								myStats->STR = (leaderStats->playerSummon2STRDEXCONINT & 0xFF000000) >> 24;
								myStats->DEX = (leaderStats->playerSummon2STRDEXCONINT & 0x00FF0000) >> 16;
								myStats->CON = (leaderStats->playerSummon2STRDEXCONINT & 0x0000FF00) >> 8;
								myStats->INT = (leaderStats->playerSummon2STRDEXCONINT & 0x000000FF) >> 0;

								myStats->PER = (leaderStats->playerSummon2PERCHR & 0xFF000000) >> 24;
								myStats->CHR = (leaderStats->playerSummon2PERCHR & 0x00FF0000) >> 16;
							}
							else
							{
								// set variables for first time cast
								// make up level deficit from primary summon.
								int levelUps = 0;
								if ( leaderStats->playerSummonLVLHP > 0 )
								{
									levelUps = std::max(3, static_cast<int>((leaderStats->playerSummonLVLHP & 0xFFFF0000) >> 16) - 3);
								}
								levelUps = std::max(0, levelUps - myStats->LVL);
								int increasestat[3] = { 0, 0, 0 };
								for ( int i = 0; i < levelUps; ++i )
								{
									myStats->LVL++;
									myStats->HP += HP_MOD;
									myStats->MAXHP += HP_MOD;
									myStats->HP = std::min(myStats->HP, myStats->MAXHP);
									my->playerStatIncrease(CLASS_ROGUE, increasestat); // rogue weighting
									for ( int j = 0; j < 3; j++ )
									{
										switch ( increasestat[j] )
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
								}

								my->skeletonSummonSetEquipment(myStats, std::min(7, 1 + (myStats->LVL / 5)));

								leaderStats->playerSummon2LVLHP = (myStats->LVL << 16);
								leaderStats->playerSummon2LVLHP |= (myStats->MAXHP);

								myStats->STR = std::max(0, myStats->STR);
								myStats->DEX = std::max(3, myStats->DEX);
								myStats->CON = std::max(0, myStats->CON);
								myStats->INT = std::max(0, myStats->INT);
								myStats->PER = std::max(1, myStats->PER);
								myStats->CHR = std::max(0, myStats->CHR);
								leaderStats->playerSummon2STRDEXCONINT = (myStats->STR << 24);
								leaderStats->playerSummon2STRDEXCONINT |= (myStats->DEX << 16);
								leaderStats->playerSummon2STRDEXCONINT |= (myStats->CON << 8);
								leaderStats->playerSummon2STRDEXCONINT |= (myStats->INT);

								leaderStats->playerSummon2PERCHR = (myStats->PER << 24);
								leaderStats->playerSummon2PERCHR |= (myStats->CHR << 16);
								leaderStats->playerSummon2PERCHR |= (my->monsterAllySummonRank << 8);
							}
						}

						myStats->MAXMP = getCostOfSpell(&spell_summon, leader);
						myStats->MP = 0;

						if ( multiplayer == SERVER && leader->behavior == &actPlayer )
						{
							serverUpdateAllyStat(leader->skill[2], my->getUID(), myStats->LVL, myStats->HP, myStats->MAXHP, myStats->type);
							serverUpdatePlayerSummonStrength(leader->skill[2]);
							serverUpdateEntitySkill(my, 50); // update the rank of the monster.
						}
					}
					else
					{
						myStats->HP = 0;
					}
				}
				else
				{
					myStats->HP = 0;
				}

				
			}
			else
			{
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
					myStats->setAttribute("special_npc", "funny bones");
					strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
					my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
			        myStats->sex = MALE;
					myStats->HP = 100;
					myStats->MAXHP = 100;
					myStats->STR += 6;
					int status = DECREPIT + (currentlevel > 5) + (currentlevel > 15) + (currentlevel > 20);
					myStats->weapon = newItem(ARTIFACT_AXE, static_cast<Status>(status), 1, 1, rng.rand(), false, nullptr);
					myStats->cloak = newItem(CLOAK_PROTECTION, WORN, 0, 1, 2, false, nullptr);
					newItem(MASK_EYEPATCH, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, &myStats->inventory);
			    }
				else
				{
					// not boss if a follower, or name has already been set to something other than blank.
					if ( strncmp(map.name, "Underworld", 10) )
					{
						//give weapon
						if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
						{
							switch ( rng.rand() % 10 )
							{
								case 0:
								case 1:
									myStats->weapon = newItem(BRONZE_AXE, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
									break;
								case 2:
								case 3:
									myStats->weapon = newItem(BRONZE_SWORD, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
									break;
								case 4:
								case 5:
									myStats->weapon = newItem(IRON_SPEAR, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
									break;
								case 6:
								case 7:
									myStats->weapon = newItem(IRON_AXE, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
									break;
								case 8:
								case 9:
									myStats->weapon = newItem(IRON_SWORD, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
									break;
							}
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

				//give weapon
				if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
				{
					switch ( rng.rand() % 10 )
					{
						case 0:
						case 1:
						case 2:
						case 3:
							myStats->weapon = newItem(SHORTBOW, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
							break;
						case 4:
						case 5:
						case 6:
						case 7:
							myStats->weapon = newItem(CROSSBOW, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
							break;
						case 8:
						case 9:
							myStats->weapon = newItem(MAGICSTAFF_COLD, EXCELLENT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
							break;
					}
				}

				//give helmet
				if ( myStats->helmet == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_HELM] == 1 )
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
							myStats->helmet = newItem(LEATHER_HELM, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
							break;
						case 6:
						case 7:
						case 8:
						case 9:
							myStats->helmet = newItem(IRON_HELM, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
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
							case 3:
							case 4:
							case 5:
								break;
							case 6:
							case 7:
								myStats->shield = newItem(WOODEN_SHIELD, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
								break;
							case 8:
								myStats->shield = newItem(BRONZE_SHIELD, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
								break;
							case 9:
								myStats->shield = newItem(IRON_SHIELD, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
								break;
						}
					}
				}
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/skeleton.json.
	Overhaul::Bodies::create(*my, myStats, SKELETON, actSkeletonLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actSkeletonLimb(Entity* my)
{
	Entity* parent = uidToEntity(my->skill[2]);

	if ( parent && parent->behavior == &actMonster )
	{
		if ( Stat* stats = parent->getStats() )
		{
			const char* lightName = nullptr;
			if ( MonsterData_t::nameMatchesSpecialNPCName(*stats, "skeleton sentinel") )
			{
				lightName = "summoned_skeleton_glow";
			}
			else if ( MonsterData_t::nameMatchesSpecialNPCName(*stats, "skeleton knight") )
			{
				lightName = "summoned_skeleton_glow";
			}

			if ( my->light )
			{
				list_RemoveNode(my->light->node);
				my->light = nullptr;
			}

			if ( lightName )
			{
				my->light = addLight(my->x / 16, my->y / 16, lightName);
				my->actMonsterLimb(false);
				return;
			}
		}
	}
	my->actMonsterLimb(true);
}

void skeletonDie(Entity* my)
{
	if ( multiplayer != CLIENT && my->monsterAllySummonRank != 0 )
	{
		Stat* myStats = my->getStats();
		Entity* leader = uidToEntity(myStats->leader_uid);
		if ( leader )
		{
			Stat* leaderStats = leader->getStats();
			if ( leaderStats )
			{
				// refund mana to caster.
				int spellCost = getCostOfSpell(&spell_summon, leader);
				if ( (leader->getINT() + leaderStats->getModifiedProficiency(spell_summon.skillID)) >= SKILL_LEVEL_EXPERT )
				{
					// we summoned 2 units, halve the return rate.
					spellCost /= 2;
				}
				//for ( node_t* node = leaderStats->FOLLOWERS.first; node != nullptr; node = node->next )
				//{
				//	Uint32* c = (Uint32*)node->element;
				//	Entity* otherSummon = uidToEntity(*c);
				//	if ( otherSummon && otherSummon->monsterAllySummonRank != 0 && otherSummon->monsterAllyGetPlayerLeader() == leader )
				//	{
				//		spellCost /= 2;
				//		Stat* otherSummonStat = otherSummon->getStats();
				//		if ( !strcmp(otherSummonStat->name, "skeleton sentinel") )
				//		{
				//			otherSummonStat->MAXMP /= 2; // halve the other summon's possible return MP.
				//			otherSummonStat->MAXMP = std::max(1, otherSummonStat->MAXMP);
				//			otherSummonStat->MP /= 2;
				//		}
				//		break;
				//	}
				//}
				int manaToRefund = std::min(spellCost, static_cast<int>(myStats->MP / static_cast<float>(myStats->MAXMP) * spellCost)); // MP to restore
				if ( manaToRefund > 0 )
				{
					manaToRefund -= local_rng.rand() % (std::max(1, manaToRefund / 3));
					if ( leaderStats->HP <= 0 )
					{
						manaToRefund = 0;
					}
					Entity* spellEntity = createParticleSapCenter(leader, my, SPELL_SUMMON, 599, 791);
					if ( spellEntity )
					{
						playSoundEntity(my, 167, 128); // succeeded spell sound
						spellEntity->skill[7] = manaToRefund;
						if ( leader->behavior == &actPlayer )
						{
							messagePlayerMonsterEvent(leader->skill[2], 0xFFFFFFFF, *myStats, Language::get(3194), Language::get(3195), MSG_COMBAT);
						}
					}
				}
			}
		}
	}

	my->removeMonsterDeathNodes();

	int c;
	for ( c = 0; c < 6; c++ )
	{
		Entity* entity = spawnGib(my);
		if ( entity )
		{
            entity->skill[5] = 1; // poof
            if (my->sprite == 1103) {
			    switch ( c )
			    {
				    case 0:
					    entity->sprite = 1099;
					    break;
				    case 1:
					    entity->sprite = 1101;
					    break;
				    case 2:
					    entity->sprite = 1103;
					    break;
				    case 3:
					    entity->sprite = 1104;
					    break;
				    case 4:
					    entity->sprite = 1105;
					    break;
				    case 5:
					    entity->sprite = 1106;
					    break;
			    }
            }
            else {
			    switch ( c )
			    {
				    case 0:
					    entity->sprite = 229;
					    break;
				    case 1:
					    entity->sprite = 230;
					    break;
				    case 2:
					    entity->sprite = 231;
					    break;
				    case 3:
					    entity->sprite = 233;
					    break;
				    case 4:
					    entity->sprite = 235;
					    break;
				    case 5:
					    entity->sprite = 236;
					    break;
			    }
			}
			serverSpawnGibForClient(entity);
		}
	}
	playSoundEntity(my, 94, 128);
	list_RemoveNode(my->mynode);
	return;
}

#define SKELETONWALKSPEED .13

namespace
{
// A revenant's skeleton lasts a while, and no longer than its master.
void fade(Entity& body, Stat* myStats)
{
	Entity* my = &body;
	if ( myStats->getAttribute("revenant_skeleton") != "" )
	{
		if ( my->parent != 0 )
		{
			Entity* parent = uidToEntity(my->parent);
			if ( !parent )
			{
				my->setHP(0);
				my->setObituary(Language::get(6806));
			}
		}

		int lifetime = std::stoi(myStats->getAttribute("revenant_skeleton"));
		--lifetime;
		if ( lifetime <= 0 )
		{
			my->setHP(0);
			my->setObituary(Language::get(6806));
		}
		else
		{
			myStats->setAttribute("revenant_skeleton", std::to_string(lifetime));
		}
	}
}
}

void skeletonMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::Hooks hooks;
	hooks.stance = fade;
	Overhaul::Motions::humanoid(my, myStats, dist, SKELETON, hooks);
}

void Entity::skeletonSummonSetEquipment(Stat* myStats, int rank)
{
	if ( MonsterData_t::nameMatchesSpecialNPCName(*myStats, "skeleton knight") )
	{
		switch ( rank )
		{
			case 1:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(BRONZE_SWORD, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = BRONZE_SWORD;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(LEATHER_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = LEATHER_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(BRONZE_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = BRONZE_SHIELD;
				}
				break;
			case 2:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(IRON_SPEAR, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = IRON_SPEAR;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(LEATHER_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = LEATHER_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(BRONZE_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = BRONZE_SHIELD;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(IRON_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = IRON_BOOTS;
				}
				break;
			case 3:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(IRON_SPEAR, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = IRON_SPEAR;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(IRON_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = IRON_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(IRON_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = IRON_SHIELD;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(IRON_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = IRON_BOOTS;
				}
				break;
			case 4:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(STEEL_HALBERD, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = STEEL_HALBERD;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(IRON_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = IRON_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(IRON_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = IRON_SHIELD;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(STEEL_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = STEEL_BOOTS;
				}
				break;
			case 5:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(STEEL_HALBERD, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = STEEL_HALBERD;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(STEEL_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = STEEL_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(STEEL_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = STEEL_SHIELD;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(STEEL_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = STEEL_BOOTS;
				}
				break;
			case 6:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(CRYSTAL_SPEAR, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = CRYSTAL_SPEAR;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(STEEL_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = STEEL_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(STEEL_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = STEEL_SHIELD;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(CRYSTAL_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = CRYSTAL_BOOTS;
				}
				break;
			case 7:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(CRYSTAL_SPEAR, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = CRYSTAL_SPEAR;
				}
				if ( !myStats->breastplate )
				{
					myStats->breastplate = newItem(CRYSTAL_BREASTPIECE, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->breastplate->type = CRYSTAL_BREASTPIECE;
				}
				if ( !myStats->shield )
				{
					myStats->shield = newItem(CRYSTAL_SHIELD, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shield->type = CRYSTAL_SHIELD;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(CRYSTAL_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = CRYSTAL_BOOTS;
				}
				break;
			default:
				break;
		}
	}
	else if ( MonsterData_t::nameMatchesSpecialNPCName(*myStats, "skeleton sentinel") )
	{
		switch ( rank )
		{
			case 1:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(SLING, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = SLING;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK;
				}
				break;
			case 2:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(SLING, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = SLING;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(LEATHER_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = LEATHER_BOOTS;
				}
				break;
			case 3:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(SHORTBOW, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = SHORTBOW;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(LEATHER_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = LEATHER_BOOTS;
				}
				break;
			case 4:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(SHORTBOW, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = SHORTBOW;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(IRON_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = IRON_BOOTS;
				}
				break;
			case 5:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(CROSSBOW, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = CROSSBOW;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK;
				}
				if ( !myStats->gloves )
				{
					myStats->gloves = newItem(BRACERS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->gloves->type = BRACERS;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(IRON_BOOTS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = IRON_BOOTS;
				}
				break;
			case 6:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(CROSSBOW, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = CROSSBOW;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK;
				}
				if ( !myStats->gloves )
				{
					myStats->gloves = newItem(BRACERS, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->gloves->type = BRACERS;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(STEEL_BOOTS_FEATHER, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = STEEL_BOOTS_FEATHER;
				}
				break;
			case 7:
				if ( !myStats->weapon )
				{
					myStats->weapon = newItem(CROSSBOW, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->weapon->type = CROSSBOW;
				}
				if ( !myStats->helmet )
				{
					myStats->helmet = newItem(HAT_HOOD, DECREPIT, 0, 1, 2, false, nullptr);
				}
				else
				{
					myStats->helmet->type = HAT_HOOD;
					myStats->helmet->appearance = 2;
				}
				if ( !myStats->mask )
				{
					myStats->mask = newItem(MASK_BANDIT, DECREPIT, 0, 1, 0, false, nullptr);
				}
				else
				{
					myStats->mask->type = MASK_BANDIT;
					myStats->mask->appearance = 0;
				}
				if ( !myStats->cloak )
				{
					myStats->cloak = newItem(CLOAK_BLACK, DECREPIT, 0, 1, 1, false, nullptr);
				}
				else
				{
					myStats->cloak->type = CLOAK_BLACK;
				}
				if ( !myStats->gloves )
				{
					myStats->gloves = newItem(CRYSTAL_GLOVES, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->gloves->type = CRYSTAL_GLOVES;
				}
				if ( !myStats->shoes )
				{
					myStats->shoes = newItem(STEEL_BOOTS_FEATHER, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
				}
				else
				{
					myStats->shoes->type = STEEL_BOOTS_FEATHER;
				}
				break;
			default:
				break;
		}

		if ( myStats->helmet )
		{
			myStats->helmet->isDroppable = false;
		}
		if ( myStats->cloak )
		{
			myStats->cloak->isDroppable = false;
		}
		if ( myStats->mask )
		{
			myStats->mask->isDroppable = false;
		}
	}
}