/*-------------------------------------------------------------------------------

	BARONY
	File: monster_shopkeeper.cpp
	Desc: implements all of the shopkeeper's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Species.hpp"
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
#include "shops.hpp"
#include "mod_tools.hpp"
#include "prng.hpp"
#include "content/GameScripts.hpp"

std::vector<Item*> generateShopkeeperConsumables(Entity& my, Stat& myStats, int storetype)
{

	auto& rng = my.entity_rng ? *my.entity_rng : local_rng;

	std::vector<Item*> itemsGenerated;
	/*if ( !strcmp(map.name, "Mages Guild") )
	{
		return itemsGenerated;
	}*/
	if ( ShopkeeperConsumables_t::entries.find(storetype) == ShopkeeperConsumables_t::entries.end() )
	{
		return itemsGenerated;
	}

	for ( auto& slots : ShopkeeperConsumables_t::entries[storetype] )
	{
		const int tradingReq = slots.slotTradingReq;

		std::vector<unsigned int> chances;
		for ( auto& slot : slots.itemEntries )
		{
			chances.push_back(slot.weightedChance);
		}
		int result = rng.discrete(chances.data(), chances.size());
		auto& slot = slots.itemEntries.at(result);

		if ( rng.rand() % 100 >= slot.percentChance )
		{
			continue; // no spawn
		}
		if ( slot.emptyItemEntry )
		{
			continue;
		}

		ItemType type = slot.type[rng.uniform(0, slot.type.size() - 1)];
		Status status = slot.status[rng.uniform(0, slot.status.size() - 1)];
		Sint16 beatitude = slot.beatitude[rng.uniform(0, slot.beatitude.size() - 1)];
		Sint16 count = slot.count[rng.uniform(0, slot.count.size() - 1)];
		if ( !strcmp(map.name, "Mages Guild") )
		{
			int numplayers = 0;
			for ( int i = 0; i < MAXPLAYERS; ++i )
			{
				if ( !client_disconnected[i] )
				{
					++numplayers;
				}
			}
			if ( type == POTION_HEALING || type == POTION_RESTOREMAGIC )
			{
				int limit = std::max(2, 1 + numplayers);
				if ( count > limit )
				{
					count = limit;
				}
			}
		}
		Uint32 appearance = 0;
		if ( slot.appearance.empty() )
		{
			appearance = rng.rand();
		}
		else
		{
			appearance = slot.appearance[rng.uniform(0, slot.appearance.size() - 1)];
		}
		bool identified = slot.identified[rng.uniform(0, slot.identified.size() - 1)];
		
		if ( Item* item = newItem(type, status, beatitude, count, appearance, identified, &myStats.inventory) )
		{
			item->itemRequireTradingSkillInShop = tradingReq;
			item->itemSpecialShopConsumable = true;
			if ( rng.rand() % 100 >= slot.dropChance )
			{
				// no drop
				item->isDroppable = false;
			}
			else
			{
				item->isDroppable = true;
			}
			itemsGenerated.push_back(item);
		}
	}
	std::vector<Item*> shuffled;
	while ( !itemsGenerated.empty() )
	{
		size_t index = rng.rand() % itemsGenerated.size();
		shuffled.push_back(itemsGenerated[index]);
		itemsGenerated.erase(itemsGenerated.begin() + index);
	}
	std::sort(shuffled.begin(), shuffled.end(), [](const Item* lhs, const Item* rhs) {
		return lhs->itemRequireTradingSkillInShop < rhs->itemRequireTradingSkillInShop;
	});
	int previousReq = -1;
	for ( auto it = shuffled.begin(); it != shuffled.end(); ++it )
	{
		if ( (*it)->itemRequireTradingSkillInShop <= previousReq )
		{
			(*it)->itemRequireTradingSkillInShop = std::min(previousReq + 1, 5);
		}
		previousReq = (*it)->itemRequireTradingSkillInShop;
		(*it)->itemRequireTradingSkillInShop = std::min((*it)->itemRequireTradingSkillInShop, (Uint8)5);
	}
	std::sort(shuffled.begin(), shuffled.end(), [](const Item* lhs, const Item* rhs) {
		return lhs->itemRequireTradingSkillInShop < rhs->itemRequireTradingSkillInShop;
	});
	return shuffled;
}

void initShopkeeper(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(217);
	my->z = -1;

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, SHOPKEEPER);
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		my->createPathBoundariesNPC();

		for ( int x = my->monsterPathBoundaryXStart - 16; x <= my->monsterPathBoundaryXEnd + 16; x += 16 )
		{
			for ( int y = my->monsterPathBoundaryYStart - 16; y <= my->monsterPathBoundaryYEnd + 16; y += 16 )
			{
				if ( x / 16 >= 0 && x / 16 < map.width && y / 16 >= 0 && y / 16 < map.height )
				{
					shoparea[y / 16 + (x / 16)*map.height] = true;
				}
			}
		}

		if ( myStats != NULL )
		{
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			if ( !strcmp(myStats->name, "") )
			{
				strcpy(myStats->name, Language::get(158 + rng.rand() % 26));
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			if ( currentlevel >= 25 && myStats->HP == 300 && myStats->MAXHP == 300 )
			{
				myStats->HP *= 2;
				myStats->MAXHP *= 2;
				myStats->OLDHP = myStats->HP;
			}

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants

			// random effects
			if ( Overhaul::rollsAsleep(rng, SHOPKEEPER) )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = Overhaul::sleepTurns(rng, SHOPKEEPER);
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

			//give weapon
			if ( myStats->weapon == NULL && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
			{
				if ( currentlevel < 25 )
				{
					myStats->weapon = newItem(SPELLBOOK_MAGICMISSILE, EXCELLENT, 0, 1, 0, false, NULL);
				}
				else
				{
					if ( rng.rand() % 2 == 0 )
					{
						myStats->weapon = newItem(SPELLBOOK_DRAIN_SOUL, EXCELLENT, 0, 1, 0, false, NULL);
					}
					else
					{
						myStats->weapon = newItem(SPELLBOOK_BLEED, EXCELLENT, 0, 1, 0, false, NULL);
					}
				}
			}

			// give shopkeeper items
			if ( myStats->MISC_FLAGS[STAT_FLAG_NPC] == 14 )
			{
				myStats->MISC_FLAGS[STAT_FLAG_MYSTERIOUS_SHOPKEEP] = 1;
				my->monsterStoreType = 10;
			}
			else if ( myStats->MISC_FLAGS[STAT_FLAG_NPC] > 0 )
			{
				my->monsterStoreType = myStats->MISC_FLAGS[STAT_FLAG_NPC] - 1;
				if ( my->monsterStoreType > 9 )
				{
					my->monsterStoreType = rng.rand() % 10;
				}
			}
			else
			{
				my->monsterStoreType = rng.rand() % 10;
			}
			int numitems = 10 + rng.rand() % 5;
			int blessedShopkeeper = 1; // bless important pieces of gear like armor, jewelry, weapons..

			int shoplevel = currentlevel;
			if ( gameModeManager.currentSession.challengeRun.isActive(GameModeManager_t::CurrentSession_t::ChallengeRun_t::CHEVENT_SHOPPING_SPREE) )
			{
				shoplevel = std::max(15, shoplevel);
			}

			if ( shoplevel >= 30 )
			{
				if ( rng.rand() % 3 == 0 )
				{
					blessedShopkeeper = 3;
				}
				else
				{
					blessedShopkeeper = 2;
				}
			}
			else if ( shoplevel >= 25 )
			{
				if ( rng.rand() % 4 == 0 )
				{
					blessedShopkeeper = 3;
				}
				else
				{
					blessedShopkeeper = 2;
				}
			}
			else if ( shoplevel >= 18 )
			{
				if ( rng.rand() % 3 == 0 )
				{
					blessedShopkeeper = 2;
				}
			}

			int customShopkeeperInUse = ((myStats->MISC_FLAGS[STAT_FLAG_SHOPKEEPER_CUSTOM_PROPERTIES] >> 12) & 0xF);
			int oldMonsterStoreType = my->monsterStoreType;
			if ( customShopkeeperInUse == MonsterStatCustomManager::StatEntry::ShopkeeperCustomFlags::ENABLE_GEN_ITEMS )
			{
				if ( (myStats->MISC_FLAGS[STAT_FLAG_SHOPKEEPER_CUSTOM_PROPERTIES] & 0xFF) > 1 )
				{
					numitems = (myStats->MISC_FLAGS[STAT_FLAG_SHOPKEEPER_CUSTOM_PROPERTIES] & 0xFF) - 1;
				}
				if ( ((myStats->MISC_FLAGS[STAT_FLAG_SHOPKEEPER_CUSTOM_PROPERTIES] >> 8) & 0xF) > 0 )
				{
					blessedShopkeeper = std::max(1, (myStats->MISC_FLAGS[STAT_FLAG_SHOPKEEPER_CUSTOM_PROPERTIES] >> 8) & 0xF);
				}
			}
			else if ( customShopkeeperInUse == MonsterStatCustomManager::StatEntry::ShopkeeperCustomFlags::DISABLE_GEN_ITEMS )
			{
				my->monsterStoreType = -1;
			}

			bool sellVampireBlood = false;
			for ( c = 0; c < MAXPLAYERS; ++c )
			{
				if ( playerRequiresBloodToSustain(c) )
				{
					sellVampireBlood = true;
					break;
				}
			}

			int lastGeneratedItemType = -1;
			int lastGeneratedItemSpellType = -1;
			Item* tmpItem = nullptr;
			bool doneAlembic = false;
			bool doneLockpick = false;
			bool doneBackpack = false;
			bool doneTinkeringKit = false;
			bool doneFoci = false;
			if ( !strcmp(map.name, "Mages Guild") )
			{
				doneAlembic = true;
				doneTinkeringKit = true;
			}
			bool doneFeather = false;
			int doneHardwareHat = 0;
			switch ( my->monsterStoreType )
			{
				case -1:
					my->monsterStoreType = oldMonsterStoreType; // don't generate any items.
					break;
				case 0:
					// arms & armor store
					if ( blessedShopkeeper > 0 )
					{
						numitems += rng.rand() % 5; // offset some of the quantity reduction.
					}
					for ( c = 0; c < numitems; c++ )
					{
						if ( shoplevel >= 18 )
						{
							if ( rng.rand() % 2 )
							{
								if ( rng.rand() % 10 == 0 )
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, THROWN, 8, shoplevel, rng), static_cast<Status>(SERVICABLE + rng.rand() % 2), 0, 3 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
								}
								else
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, ARMOR, 5, shoplevel, rng), static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1 + rng.rand() % 4, rng.rand(), false, &myStats->inventory);
								}
							}
							else
							{
								tmpItem = newItem(itemLevelCurveEntity(*my, WEAPON, 10, shoplevel, rng), static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1 + rng.rand() % 4, rng.rand(), false, &myStats->inventory);
							}
						}
						else
						{
							if ( rng.rand() % 2 )
							{
								if ( rng.rand() % 8 == 0 )
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, THROWN, 0, shoplevel + 20, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 3 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
								}
								else
								{
									tmpItem = newItem(static_cast<ItemType>(rng.rand() % 20), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 4, rng.rand(), false, &myStats->inventory);
								}
							}
							else
							{
								int i = rng.rand() % 23;
								if ( i < 18 )
								{
									tmpItem = newItem(static_cast<ItemType>(GLOVES + i), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 4, rng.rand(), false, &myStats->inventory);
								}
								else if ( i < 21 )
								{
									tmpItem = newItem(static_cast<ItemType>(GLOVES + i + 4), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 6, rng.rand(), false, &myStats->inventory);
								}
								else
								{
									// punching armaments
									tmpItem = newItem(static_cast<ItemType>(BRASS_KNUCKLES + rng.rand() % 3), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 2, rng.rand(), false, &myStats->inventory);
								}
							}
						}
						// post-processing
						if ( tmpItem )
						{
							if ( tmpItem->beatitude > 0 )
							{
								tmpItem->count = 1;
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
							itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
						}
					}
					break;
				case 1:
					// hat store
					for ( c = 0; c < numitems; c++ )
					{
						//if ( blessedShopkeeper > 0 )
						//{
						//	numitems += rng.rand() % 5; // offset some of the quantity reduction.
						//}
						tmpItem = newItem(itemLevelCurveEntity(*my, ARMOR, 0, shoplevel + 5, rng), 
							static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 
							1 + ((rng.rand() % 4 == 0 ? 1 : 0)) /* 1 hat, random % to be +qty */, rng.rand(), false, &myStats->inventory);
						// post-processing
						if ( tmpItem && tmpItem->beatitude > 0 )
						{
							tmpItem->count = 1;
							tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
						}
						if ( tmpItem )
						{
							itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
						}
					}
					break;
				case 2:
					// jewelry store
					for ( c = 0; c < numitems; c++ )
					{
						switch ( rng.rand() % 3 )
						{
							case 0:
								tmpItem = newItem(itemLevelCurveEntity(*my, AMULET, 0, shoplevel + 5, rng), static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1 + rng.rand() % 2, rng.rand(), false, &myStats->inventory);
								break;
							case 1:
								tmpItem = newItem(itemLevelCurveEntity(*my, RING, 0, shoplevel + 5, rng), static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1 + rng.rand() % 2, rng.rand(), false, &myStats->inventory);
								break;
							case 2:
								tmpItem = newItem(static_cast<ItemType>(GEM_GARNET + rng.rand() % 16), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 2, rng.rand(), false, &myStats->inventory);
								break;
						}
						// post-processing
						if ( tmpItem && tmpItem->beatitude > 0 )
						{
							tmpItem->count = 1;
							tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
						}
						if ( tmpItem )
						{
							itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
						}
					}
					break;
				case 3:
					// bookstore
					for ( c = 0; c < numitems; c++ )
					{
						switch ( rng.rand() % 3 )
						{
							case 0:
							case 1:
								/*if ( shoplevel >= 18 )
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, SPELLBOOK, 0, shoplevel, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 2, rng.rand(), true, &myStats->inventory);
								}
								else
								{
								}*/
								tmpItem = newItem(static_cast<ItemType>(SPELLBOOK_FORCEBOLT + rng.rand() % 21), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 2, rng.rand(), true, &myStats->inventory);
								break;
							case 2:
								tmpItem = newItem(itemLevelCurveEntity(*my, SCROLL, 0, 35, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 2, rng.rand(), true, &myStats->inventory);
								break;
							/*case 2:
								if ( rng.rand() % 3 == 0 )
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, SCROLL, 0, 35, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 2, rng.rand(), true, &myStats->inventory);
								}
								else
								{
									tmpItem = newItem(READABLE_BOOK, static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
								}
								break;*/
						}
						// post-processing
						if ( rng.rand() % blessedShopkeeper > 0 )
						{
							if ( tmpItem )
							{
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
						}
						if ( tmpItem )
						{
							if ( items[tmpItem->type].category == TOME_SPELL || items[tmpItem->type].category == SPELLBOOK )
							{
								int spell_level = currentlevel + 6;
								//if ( spell_level >= 10 )
								//{
								//	if ( rng.rand() % 8 == 0 ) // some lower level spells
								//	{
								//		spell_level = 0 + 5 * rng.rand() % 3;
								//	}
								//}
								itemLevelCurvePostProcess(my, tmpItem, rng, spell_level, &lastGeneratedItemType, &lastGeneratedItemSpellType);
							}
							else
							{
								itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
							}
							if ( items[tmpItem->type].category == SPELLBOOK && shoplevel >= 18 )
							{
								tmpItem->beatitude = rng.rand() % blessedShopkeeper;
							}
						}
					}
					if ( !doneFeather && rng.rand() % 20 == 0 )
					{
						if ( rng.rand() % 5 == 0 )
						{
							newItem(ENCHANTED_FEATHER, EXCELLENT, 0, 1, ENCHANTED_FEATHER_MAX_DURABILITY - 1, true, &myStats->inventory);
						}
						else
						{
							newItem(ENCHANTED_FEATHER, SERVICABLE, 0, 1, (3 * (ENCHANTED_FEATHER_MAX_DURABILITY - 1)) / 4, true, &myStats->inventory);
						}
						tmpItem = newItem(SCROLL_BLANK, static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 3, rng.rand(), true, &myStats->inventory);
						doneFeather = true;
					}
					break;
				case 4:
					// apothecary
					for ( c = 0; c < numitems; c++ )
					{
						if ( !doneAlembic && rng.rand() % 2 == 0 )
						{
							if ( rng.rand() % 2 == 0 )
							{
								tmpItem = newItem(TOOL_ALEMBIC, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								if ( rng.rand() % blessedShopkeeper > 0 )
								{
									if ( tmpItem )
									{
										tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
									}
								}
							}
							if ( rng.rand() % 2 == 0 )
							{
								tmpItem = newItem(TOOL_ALEMBIC, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								if ( rng.rand() % blessedShopkeeper > 0 )
								{
									if ( tmpItem )
									{
										tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
									}
								}
							}
							tmpItem = newItem(TOOL_ALEMBIC, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
							doneAlembic = true;
						}
						else
						{
							tmpItem = newItem(static_cast<ItemType>(POTION_WATER + rng.rand() % 15), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 5, rng.rand(), true, &myStats->inventory);
						}
						// post-processing
						if ( rng.rand() % blessedShopkeeper > 0 )
						{
							if ( tmpItem )
							{
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
						}
					}
					newItem(POTION_EMPTY, SERVICABLE, 0, 2 + rng.rand() % 5, 0, true, &myStats->inventory);
					if ( sellVampireBlood )
					{
						tmpItem = newItem(FOOD_BLOOD, EXCELLENT, 0, 2 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
					}
					break;
				case 5:
					// staff shop
					for ( c = 0; c < numitems; c++ )
					{
						if ( !doneFoci && rng.rand() % 15 == 0 )
						{
							int limit = 5;
							if ( rng.rand() % 10 == 0 )
							{
								// no limit
							}
							else if ( currentlevel <= 8 )
							{
								limit = 2;
							}
							else if ( currentlevel <= 12 )
							{
								limit = 2;
							}
							switch ( rng.rand() % limit )
							{
							case 0:
								tmpItem =newItem(TOOL_FOCI_FIRE, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								break;
							case 1:
								tmpItem = newItem(TOOL_FOCI_SNOW, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								break;
							case 2:
								tmpItem = newItem(TOOL_FOCI_SAND, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								break;
							case 3:
								tmpItem = newItem(TOOL_FOCI_ARCS, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								break;
							case 4:
								tmpItem = newItem(TOOL_FOCI_NEEDLES, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								break;
							default:
								break;
							}
							doneFoci = true;
						}
						else if ( shoplevel >= 18 )
						{
							tmpItem = newItem(itemLevelCurveEntity(*my, MAGICSTAFF, 0, shoplevel, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
						}
						else
						{
							tmpItem = newItem(itemLevelCurveEntity(*my, MAGICSTAFF, 0, 15, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
						}
						// post-processing
							if ( rng.rand() % blessedShopkeeper > 0 )
							{
							if ( tmpItem )
							{
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
						}
						if ( tmpItem )
						{
							itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
						}
					}
					break;
				case 6:
					// food store
					for ( c = 0; c < numitems; c++ )
					{
						tmpItem = newItem(static_cast<ItemType>(FOOD_BREAD + rng.rand() % 7), static_cast<Status>(SERVICABLE + rng.rand() % 2), 0, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
						// post-processing
						if ( rng.rand() % blessedShopkeeper > 0 )
						{
							if ( tmpItem )
							{
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
						}
					}
					break;
				case 7:
				{
					int spawnedItems = 0; // make sure to not spawn over 20 items otherwise overwrites the special shop selection
					// hardware store
					for ( c = 0; c < numitems; c++ )
					{
						if ( spawnedItems >= 20 )
						{
							break;
						}
						if ( rng.rand() % 20 == 0 )
						{
							tmpItem = newItem(itemLevelCurveEntity(*my, THROWN, 0, shoplevel + 20, rng), static_cast<Status>(SERVICABLE + rng.rand() % 2), 0, 3 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
						}
						else
						{
							tmpItem = newItem(static_cast<ItemType>(TOOL_PICKAXE + rng.rand() % 11), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
						}
						++spawnedItems;
						// post-processing
						if ( rng.rand() % blessedShopkeeper > 0 )
						{
							if ( tmpItem )
							{
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
						}
						if ( tmpItem )
						{
							itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
						}

						if ( !doneLockpick && rng.rand() % 2 == 0 && spawnedItems < 20 )
						{
							tmpItem = newItem(TOOL_LOCKPICK, static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 3, rng.rand(), true, &myStats->inventory);
							++spawnedItems;
							if ( rng.rand() % blessedShopkeeper > 0 )
							{
								if ( tmpItem )
								{
									tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
								}
							}
							doneLockpick = true;
						}

						if ( !doneTinkeringKit && rng.rand() % 5 == 0 && spawnedItems < 20 )
						{
							newItem(TOOL_TINKERING_KIT, DECREPIT, 0, 1, rng.rand(), true, &myStats->inventory);
							++spawnedItems;
							doneTinkeringKit = true;
						}

						if ( !doneAlembic && rng.rand() % 2 == 0 && spawnedItems < 20 )
						{
							tmpItem = newItem(TOOL_ALEMBIC, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
							++spawnedItems;
							if ( rng.rand() % blessedShopkeeper > 0 )
							{
								if ( tmpItem )
								{
									tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
								}
							}
							if ( rng.rand() % 2 == 0 && spawnedItems < 20 )
							{
								tmpItem = newItem(TOOL_ALEMBIC, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								++spawnedItems;
								if ( tmpItem )
								{
									tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
								}
							}
							else if ( rng.rand() % 2 == 0 && spawnedItems < 20 )
							{
								tmpItem = newItem(TOOL_ALEMBIC, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
								++spawnedItems;
								if ( tmpItem )
								{
									tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
								}
							}
							doneAlembic = true;
						}

					}
					if ( !doneBackpack && rng.rand() % 10 == 0 && spawnedItems < 20 )
					{
						newItem(CLOAK_BACKPACK, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
						++spawnedItems;
						doneBackpack = true;
					}
					if ( (doneHardwareHat == 0 && rng.rand() % 5 == 0) || (doneHardwareHat == 1 && rng.rand() % 20 == 0) )
					{
						doneHardwareHat++;
						int numHats = 1 + ((rng.rand() % 4 == 0) ? 1 : 0);
						while ( numHats > 0 )
						{
							if ( spawnedItems >= 20 ) { break; }
							--numHats;
							int roll = rng.rand() % 15;
							ItemType hat = WOODEN_SHIELD;
							switch ( roll )
							{
							case 0:
							case 1:
							case 2:
							case 3:
							case 4:
							case 5:
							case 6:
							case 7:
							case 8:
							case 9:
								hat = HELM_MINING;
								break;
							case 10:
							case 11:
							case 12:
								hat = MASK_HAZARD_GOGGLES;
								break;
							case 13:
								hat = MASK_PIPE;
								break;
							case 14:
								hat = MASK_MOUTHKNIFE;
								break;
							default:
								break;
							}
							Item* tmpItem = newItem(hat, static_cast<Status>(WORN + rng.rand() % 3), 0, 1, rng.rand(), true, &myStats->inventory);
							++spawnedItems;
							if ( rng.rand() % blessedShopkeeper > 0 )
							{
								if ( tmpItem )
								{
									tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
									tmpItem->beatitude += rng.rand() % blessedShopkeeper;
								}
							}
						}
					}
					break;
				}
				case 8:
					// weapon/hunting store
					if ( shoplevel < 10 && customShopkeeperInUse == 0 )
					{
						numitems = 7 + rng.rand() % 4;
					}
					for ( c = 0; c < numitems; c++ )
					{
						switch ( rng.rand() % 20 )
						{
							case 0:
							case 1:
							case 2:
							case 3:
							{
								// ranged weapons
								std::vector<ItemType> rangedWeapons;
								rangedWeapons.push_back(SHORTBOW);
								if ( shoplevel < 5 )
								{
									rangedWeapons.push_back(SLING);
								}
								if ( shoplevel >= 8 )
								{
									rangedWeapons.push_back(CROSSBOW);
								}
								if ( shoplevel >= 13 )
								{
									rangedWeapons.push_back(LONGBOW);
								}
								if ( shoplevel >= 15 )
								{
									rangedWeapons.push_back(HEAVY_CROSSBOW);
									rangedWeapons.push_back(COMPOUND_BOW);
								}
								ItemType chosenType = rangedWeapons[rng.rand() % rangedWeapons.size()];
								tmpItem = newItem(chosenType, static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1, rng.rand(), false, &myStats->inventory);
								break;
							}
							case 4:
							case 5:
							case 6:
							case 7:
							case 8:
							case 9:
							case 10:
							case 11:
								// standard weapons
								if ( shoplevel >= 18 )
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, WEAPON, 10, shoplevel + 5, rng), static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1, rng.rand(), false, &myStats->inventory);
								}
								else
								{
									tmpItem = newItem(itemLevelCurveEntity(*my, WEAPON, 0, shoplevel + 5, rng), static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1, rng.rand(), false, &myStats->inventory);
								}
								break;
							case 12:
							case 13:
								// thrown weapons (10%), sometime punching things
								if ( rng.rand() % 10 == 0 )
								{
									// punching stuff (5%)
									std::vector<ItemType> gloveWeapons;
									gloveWeapons.push_back(BRASS_KNUCKLES);
									if ( shoplevel >= items[SPIKED_GAUNTLETS].level )
									{
										gloveWeapons.push_back(SPIKED_GAUNTLETS);
									}
									if ( shoplevel >= items[IRON_KNUCKLES].level )
									{
										gloveWeapons.push_back(IRON_KNUCKLES);
									}
									ItemType chosenType = gloveWeapons[rng.rand() % gloveWeapons.size()];
									tmpItem = newItem(chosenType, static_cast<Status>(WORN + rng.rand() % 3), rng.rand() % blessedShopkeeper, 1, rng.rand(), false, &myStats->inventory);
								}
								else
								{
									if ( shoplevel >= 18 )
									{
										tmpItem = newItem(itemLevelCurveEntity(*my, THROWN, 0, shoplevel + 20, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 3 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
									}
									else
									{
										tmpItem = newItem(itemLevelCurveEntity(*my, THROWN, 0, 8, rng), static_cast<Status>(SERVICABLE + rng.rand() % 2), 0, 3 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
									}
								}
								break;
							case 14:
							case 15:
							case 16:
							case 17:
							case 18:
							case 19:
							{
								// quivers (30%)
								std::vector<ItemType> quivers;
								quivers.push_back(QUIVER_SILVER);
								quivers.push_back(QUIVER_LIGHTWEIGHT);
								if ( shoplevel >= 5 )
								{
									quivers.push_back(QUIVER_KNOCKBACK);
								}
								if ( shoplevel >= 10 )
								{
									quivers.push_back(QUIVER_FIRE);
									quivers.push_back(QUIVER_HUNTING);
								}
								if ( shoplevel >= 18 )
								{
									quivers.push_back(QUIVER_PIERCE);
									quivers.push_back(QUIVER_CRYSTAL);
								}
								ItemType chosenType = quivers[rng.rand() % quivers.size()];
								tmpItem = newItem(chosenType, EXCELLENT, 0, 10 + rng.rand() % 6, 0, true, &myStats->inventory); // 10-15 arrows.
								break;
							}
							default:
								break;
						}
						// post-processing
						if ( tmpItem )
						{
							if ( tmpItem->beatitude > 0 )
							{
								tmpItem->count = 1;
								tmpItem->status = static_cast<Status>(SERVICABLE + rng.rand() % 2);
							}
							itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
						}
					}
					break;
				case 9:
					// general store
					for ( c = 0; c < numitems; c++ )
					{
						Category cat = static_cast<Category>(rng.rand() % (Category::CATEGORY_MAX - 2));
						tmpItem = newItem(itemLevelCurveEntity(*my, cat, 0, shoplevel + 5, rng), static_cast<Status>(WORN + rng.rand() % 3), 0, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
						if ( tmpItem && (itemCategory(tmpItem) == WEAPON || itemCategory(tmpItem) == ARMOR || itemCategory(tmpItem) == RING || itemCategory(tmpItem) == AMULET) )
						{
							tmpItem->beatitude += rng.rand() % blessedShopkeeper;
							// post-processing
							if ( tmpItem->beatitude > 0 )
							{
								tmpItem->count = 1;
							}
						}

						itemLevelCurvePostProcess(my, tmpItem, rng, currentlevel, &lastGeneratedItemType, &lastGeneratedItemSpellType);
					}
					if ( !doneTinkeringKit && rng.rand() % 20 == 0 )
					{
						if ( rng.rand() % 5 == 0 )
						{
							newItem(TOOL_TINKERING_KIT, WORN, 0, 1, rng.rand(), true, &myStats->inventory);
						}
						else
						{
							newItem(TOOL_TINKERING_KIT, DECREPIT, 0, 1, rng.rand(), true, &myStats->inventory);
						}
						doneTinkeringKit = true;
					}
					if ( sellVampireBlood )
					{
						tmpItem = newItem(FOOD_BLOOD, EXCELLENT, 0, 1 + rng.rand() % 4, rng.rand(), false, &myStats->inventory);
					}
					break;
				case 10:
				{
					// mysterious merchant.
					// general store
					numitems = 15;
					int itemx = 0;
					int itemy = 0;
					while ( numitems > 0 )
					{
						for ( auto orbCategories : shopkeeperMysteriousItems )
						{
							for ( auto itemInCategory : orbCategories.second )
							{
								if ( itemInCategory == ENCHANTED_FEATHER )
								{
									Item* item = newItem(static_cast<ItemType>(itemInCategory), EXCELLENT, 0, 1, ENCHANTED_FEATHER_MAX_DURABILITY - 1, true, &myStats->inventory);
									item->x = itemx;
									item->y = itemy;
								}
								else if ( itemTypeIsQuiver(static_cast<ItemType>(itemInCategory)) )
								{
									Item* item = newItem(static_cast<ItemType>(itemInCategory), SERVICABLE, 0, 50, ITEM_GENERATED_QUIVER_APPEARANCE, true, &myStats->inventory);
									item->x = itemx;
									item->y = itemy;
								}
								else
								{
									int bless = 0;
									Status status = SERVICABLE;
									if ( itemInCategory >= CRYSTAL_SWORD && itemInCategory <= CRYSTAL_MACE )
									{
										bless = 3;
										status = EXCELLENT;
									}
									else if ( itemInCategory >= ARTIFACT_SWORD && itemInCategory <= ARTIFACT_BOW )
									{
										status = SERVICABLE;
									}
									else if ( itemInCategory == MASK_ARTIFACT_VISOR )
									{
										status = EXCELLENT;
									}
									Item* item = newItem(static_cast<ItemType>(itemInCategory), status, bless, 1, rng.rand(), true, &myStats->inventory);
									item->x = itemx;
									item->y = itemy;
								}
								--numitems;
								++itemx;
								if ( itemx >= Player::ShopGUI_t::MAX_SHOP_X )
								{
									itemx = 0;
									++itemy;
									itemy = std::min(itemy, Player::ShopGUI_t::MAX_SHOP_Y);
								}
							}
							++itemy;
							itemy = std::min(itemy, Player::ShopGUI_t::MAX_SHOP_Y);
							itemx = 0;
						}
						break;
					}
					break;
				}
				default:
					break;
			}
			if ( customShopkeeperInUse != MonsterStatCustomManager::StatEntry::ShopkeeperCustomFlags::DISABLE_GEN_ITEMS )
			{
				Overhaul::GameScripts::shopStock(myStats->inventory, my->monsterStoreType, rng);
			}
		}

		node_t* nextnode;
		// sort items into slots
		if ( my->monsterStoreType != 10 )
		{
			std::vector<std::pair<int, Item*>> priceAndItems;
			for ( node_t* node = myStats->inventory.first; node != nullptr; node = nextnode )
			{
				nextnode = node->next;
				Item* item = (Item*)node->element;
				if ( !item ) { continue; }

				priceAndItems.push_back(std::make_pair(item->buyValue(clientnum), item));
			}

			std::sort(priceAndItems.begin(), priceAndItems.end(), [](std::pair<int, Item*> lhs, std::pair<int, Item*> rhs) {
				return lhs.first > rhs.first;
			});

			int slotx = 0;
			int sloty = 0;
			std::set<int> takenSlots;
			for ( auto& v : priceAndItems )
			{
				Item* item = v.second;
				item->x = slotx;
				item->y = sloty;
				takenSlots.insert(slotx + sloty * 100);
				++slotx;
				if ( slotx >= Player::ShopGUI_t::MAX_SHOP_X )
				{
					slotx = 0;
					++sloty;
				}
				if ( sloty >= Player::ShopGUI_t::MAX_SHOP_Y )
				{
					break;
				}
			}

			slotx = Player::ShopGUI_t::MAX_SHOP_X - 1;
			sloty = Player::ShopGUI_t::MAX_SHOP_Y - 1;
			auto generatedItems = generateShopkeeperConsumables(*my, *myStats, my->monsterStoreType);
			for ( auto it = generatedItems.rbegin(); it != generatedItems.rend(); ++it )
			{
				if ( takenSlots.find(slotx + sloty * 100) != takenSlots.end() )
				{
					break; // too many items
				}
				(*it)->x = slotx;
				(*it)->y = sloty;
				--slotx;
				if ( slotx < 0 )
				{
					slotx = Player::ShopGUI_t::MAX_SHOP_X - 1;
					--sloty;
				}
				if ( sloty < 0 )
				{
					break;
				}
			}
		}

		for ( node_t* node = myStats->inventory.first; node != nullptr; node = nextnode )
		{
			nextnode = node->next;
			Item* item = (Item*)node->element;
			if ( !item ) { continue; }

			if ( itemCategory(item) == POTION )
			{
				// convert potion appearances into standard types
				for ( size_t p = 0; p < potionStandardAppearanceMap.size(); ++p )
				{
					if ( potionStandardAppearanceMap[p].first == item->type )
					{
						item->appearance = potionStandardAppearanceMap[p].second;
					}
				}
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/shopkeeper.json.
	Overhaul::Bodies::create(*my, myStats, SHOPKEEPER, actShopkeeperLimb);
}

void actShopkeeperLimb(Entity* my)
{
	my->actMonsterLimb();
}

void shopkeeperDie(Entity* my)
{
	int c;
	for ( c = 0; c < 10; c++ )
	{
		Entity* gib = spawnGib(my);
		if (c < 6) {
		    gib->sprite = 217 + c;
		    gib->skill[5] = 1; // poof
		}
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	my->removeMonsterDeathNodes();

	for ( int i = 0; i < MAXPLAYERS; ++i )
	{
		if ( players[i]->isLocalPlayer() && shopkeeper[i] == my->getUID() )
		{
			players[i]->closeAllGUIs(CLOSEGUI_ENABLE_SHOOTMODE, CLOSEGUI_CLOSE_ALL);
		}
		else if ( i > 0 && !client_disconnected[i] && multiplayer == SERVER && !players[i]->isLocalPlayer() )
		{
			// inform client of abandonment
			strcpy((char*)net_packet->data, "SHPC");
			SDLNet_Write32(my->getUID(), &net_packet->data[4]);
			net_packet->address.host = net_clients[i - 1].host;
			net_packet->address.port = net_clients[i - 1].port;
			net_packet->len = 8;
			sendPacketSafe(net_sock, -1, net_packet, i - 1);
		}
	}

	list_RemoveNode(my->mynode);
	return;
}

#define SHOPKEEPERWALKSPEED .15

namespace
{
void holdShield(Entity& body, Entity& shield, Entity*)
{
	Entity* my = &body;
	Entity* entity2 = nullptr;
	shield.x -= 2.5 * cos(my->yaw + PI / 2) + .20 * cos(my->yaw);
	shield.y -= 2.5 * sin(my->yaw + PI / 2) + .20 * sin(my->yaw);
	shield.z += 2.5;
	if ( shield.sprite == items[TOOL_LANTERN].index )
	{
		shield.z += 2;
	}
	if ( flickerLights || my->ticks % TICKS_PER_SECOND == 1 )
	{
		if ( shield.sprite == items[TOOL_TORCH].index )
		{
			if ( entity2 = spawnFlame(&shield, SPRITE_FLAME) )
			{
				entity2->x += 2 * cos(my->yaw);
				entity2->y += 2 * sin(my->yaw);
				entity2->z -= 2;
			}
		}
		else if ( shield.sprite == items[TOOL_CRYSTALSHARD].index )
		{
			/*entity2 = spawnFlame(&shield, SPRITE_CRYSTALFLAME);
			entity2->x += 2 * cos(my->yaw);
			entity2->y += 2 * sin(my->yaw);
			entity2->z -= 2;*/
		}
		else if ( shield.sprite == items[TOOL_LANTERN].index )
		{
			if ( entity2 = spawnFlame(&shield, SPRITE_FLAME) )
			{
				entity2->x += 2 * cos(my->yaw);
				entity2->y += 2 * sin(my->yaw);
				entity2->z += 1;
			}
		}
	}
}
}

void shopkeeperMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	if ( multiplayer != CLIENT && myStats->MISC_FLAGS[STAT_FLAG_MYSTERIOUS_SHOPKEEP] > 0 )
	{
		if ( my->ticks == 5 * TICKS_PER_SECOND )
		{
			serverUpdateEntitySkill(my, 18); // update the store type for clients.
		}
		if ( myStats->HP < ((3 * myStats->MAXHP) / 4) )
		{
			playSoundEntity(my, 77, 64);
			createParticleErupt(my, 593);
			serverSpawnMiscParticles(my, PARTICLE_EFFECT_ERUPT, 593);
			my->removeMonsterDeathNodes();
			list_RemoveNode(my->mynode);
			return;
		}
	}

	Overhaul::Motions::Hooks hooks;
	hooks.shield = holdShield;
	Overhaul::Motions::humanoid(my, myStats, dist, SHOPKEEPER, hooks);
}

void shopkeeperMysteriousGenerateInventory(ItemType orb)
{
	/*std::vector<int> items;
	if ( orb == ARTIFACT_ORB_GREEN )
	{
		items.push_back(QUIVER_CRYSTAL);
		items.push_back(QUIVER_LIGHTWEIGHT);
		items.push_back(QUIVER_HUNTING);
		items.push_back(HEAVY_CROSSBOW);
		items.push_back(BOOMERANG);
		items.push_back(ARTIFACT_BOW);
	}
	else if ( orb == ARTIFACT_ORB_BLUE )
	{
		items.push_back(ARTIFACT_MACE);
		items.push_back(ENCHANTED_FEATHER);
	}
	else if ( orb == ARTIFACT_ORB_RED )
	{
		items.push_back(ARTIFACT_AXE);
		items.push_back(ARTIFACT_SWORD);
		items.push_back(ARTIFACT_SPEAR);
	}

	if ( !items.empty() )
	{
		if ( shopkeeperMysteriousItems.find(orb) == shopkeeperMysteriousItems.end() )
		{
			shopkeeperMysteriousItems.insert(std::make_pair(orb, items));
		}
		else
		{
			shopkeeperMysteriousItems[orb] = items;
		}
	}*/
}
