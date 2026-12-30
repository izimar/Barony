/*-------------------------------------------------------------------------------

	BARONY
	File: monster_kobold.cpp
	Desc: implements all of the kobold monster's code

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
#include "book.hpp"
#include "net.hpp"
#include "collision.hpp"
#include "player.hpp"
#include "magic/magic.hpp"
#include "prng.hpp"

void initKobold(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(421); //Sprite 421 = Kobold head model
	my->z = 2.25;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 302;
		MONSTER_SPOTVAR = 2;
		MONSTER_IDLESND = 295;
		MONSTER_IDLEVAR = 2;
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

			int cultist = 0;

			if ( !strncmp(myStats->name, "kobold cultist", 14) )
			{
				cultist = 1 + rng.rand() % 2;
			}

			my->setHardcoreStats(*myStats);

			//give weapon
			if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
			{
				if ( cultist > 0 )
				{
					if ( cultist == 1 )
					{
						// mage
						switch ( rng.rand() % 5 )
						{
							case 0:
								myStats->weapon = newItem(SPELLBOOK_COLD, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
								break;
							case 1:
								myStats->weapon = newItem(SPELLBOOK_FIREBALL, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
								break;
							case 2:
								myStats->weapon = newItem(SPELLBOOK_BLEED, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
								break;
							case 3:
								newItem(SPELLBOOK_STONEBLOOD, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
								break;
							case 4:
								myStats->weapon = newItem(MAGICSTAFF_BLEED, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
								break;
						}
					}
					else
					{
						// ranged
						switch ( rng.rand() % 5 )
						{
							case 0:
							case 1:
								myStats->weapon = newItem(CROSSBOW, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, nullptr);
								break;
							case 2:
								myStats->weapon = newItem(CROSSBOW, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							case 3:
							case 4:
								myStats->weapon = newItem(SHORTBOW, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
						}
					}
				}
				else
				{
					switch ( rng.rand() % 10 )
					{
						case 0:
						case 1:
						case 2:
							myStats->weapon = newItem(STEEL_SWORD, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 3:
						case 4:
							myStats->weapon = newItem(STEEL_HALBERD, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 5:
						case 6:
						case 7:
						case 8:
							myStats->weapon = newItem(CROSSBOW, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 9:
							myStats->weapon = newItem(IRON_AXE, static_cast<Status>(DECREPIT + rng.rand() % 4), -2 + rng.rand() % 5, 1, rng.rand(), false, nullptr);
							break;
					}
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
					if ( rng.rand() % 20 == 0 )
					{
						newItem(ENCHANTED_FEATHER, SERVICABLE, 0, 1, (2 * (ENCHANTED_FEATHER_MAX_DURABILITY - 1)) / 4, false, &myStats->inventory);
					}
					else if ( rng.rand() % 5 == 0 ) // 20% chance
					{
						if ( rng.rand() % 2 )
						{
							newItem(TOOL_TINOPENER, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
						}
						else
						{
							newItem(TOOL_TOWEL, WORN, -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
						}
					}
				case 1:
					if ( my->hasRangedWeapon() )
					{
						if ( rng.rand() % 5 > 0 ) // 80% chance
						{
							newItem(SPELLBOOK_SLOW, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
						}
					}
					break;
				default:
					break;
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
					if ( cultist > 0 )
					{
						if ( cultist == 1 )
						{
							myStats->shield = newItem(TOOL_CRYSTALSHARD, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
						else
						{
							myStats->shield = newItem(TOOL_LANTERN, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
					}
					else
					{
						switch ( rng.rand() % 10 )
						{
							case 0:
							case 1:
								myStats->shield = newItem(IRON_SHIELD, static_cast<Status>(WORN + rng.rand() % 2), -2 + rng.rand() % 5, 1, rng.rand(), false, nullptr);
								break;
							case 2:
							case 3:
							case 4:
							case 5:
								myStats->shield = newItem(STEEL_SHIELD, static_cast<Status>(DECREPIT + rng.rand() % 4), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							case 6:
							case 7:
								myStats->shield = newItem(TOOL_LANTERN, EXCELLENT, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							case 8:
								myStats->shield = newItem(TOOL_CRYSTALSHARD, SERVICABLE, -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							case 9:
								// nothing
								break;
						}
					}
				}
			}

			// give cloak
			if ( myStats->cloak == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_CLOAK] == 1 )
			{
				if ( cultist > 0 )
				{
					myStats->cloak = newItem(CLOAK, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, cultist - 1, false, nullptr);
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
							break;
						case 5:
						case 6:
						case 7:
						case 8:
						case 9:
							myStats->cloak = newItem(CLOAK, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
					}
				}
			}

			// give helm
			if ( cultist > 0 && myStats->helmet == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_HELM] == 1 )
			{
				myStats->helmet = newItem(HAT_HOOD, static_cast<Status>(WORN + rng.rand() % 3), -1 + rng.rand() % 3, 1, cultist - 1, false, nullptr);
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/kobold.json.
	Overhaul::Bodies::create(*my, myStats, KOBOLD, actKoboldLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actKoboldLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void koboldDie(Entity* my)
{
	int c;
	for ( c = 0; c < 12; ++c )
	{
		Entity* gib = spawnGib(my);
		if (c < 6) {
		    gib->sprite = 421 + 6;
		    gib->skill[5] = 1; // poof
		}
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	my->removeMonsterDeathNodes();

	playSoundEntity(my, 298 + local_rng.rand() % 4, 128);
	list_RemoveNode(my->mynode);
	return;
}

#define KOBOLDWALKSPEED .13

namespace
{
void holdShield(Entity& body, Entity& shield, Entity* arm)
{
	Entity* my = &body;
	Entity* entity2 = nullptr;
	shield.x -= 2.5 * cos(my->yaw + PI / 2) + .20 * cos(my->yaw);
	shield.y -= 2.5 * sin(my->yaw + PI / 2) + .20 * sin(my->yaw);
	shield.z += 1;
	shield.yaw = arm->yaw;
	shield.roll = 0;
	shield.pitch = 0;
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
				entity2->x += 2 * cos(shield.yaw);
				entity2->y += 2 * sin(shield.yaw);
				entity2->z -= 2;
			}
		}
		else if ( shield.sprite == items[TOOL_CRYSTALSHARD].index )
		{
			/*entity2 = spawnFlame(&shield, SPRITE_CRYSTALFLAME);
			entity2->x += 2 * cos(shield.yaw);
			entity2->y += 2 * sin(shield.yaw);
			entity2->z -= 2;*/
		}
		else if ( shield.sprite == items[TOOL_LANTERN].index )
		{
			if ( entity2 = spawnFlame(&shield, SPRITE_FLAME) )
			{
				entity2->x += 2 * cos(shield.yaw);
				entity2->y += 2 * sin(shield.yaw);
				entity2->z += 1;
			}
		}
	}
	if ( MONSTER_SHIELDYAW > PI / 32 )
	{
		if ( shield.sprite != items[TOOL_TORCH].index && shield.sprite != items[TOOL_LANTERN].index && shield.sprite != items[TOOL_CRYSTALSHARD].index )
		{
			// shield, so rotate a little.
			shield.roll += PI / 64;
			shield.x += 2 * cos(my->yaw); // stick out shield a bit when defending to minimise model clipping
			shield.y += 2 * sin(my->yaw);
		}
		else
		{
			shield.x += 0.25 * cos(my->yaw);
			shield.y += 0.25 * sin(my->yaw);
			shield.pitch += PI / 16;
			if ( entity2 )
			{
				entity2->x += 0.75 * cos(arm->yaw);
				entity2->y += 0.75 * sin(arm->yaw);
			}
		}
	}
	if ( itemSpriteIsQuiverThirdPersonModel(shield.sprite) )
	{
		/*shieldLimb->x -= -0.25 * cos(this->yaw + PI / 2) + 1.25 * cos(this->yaw);
		shieldLimb->y -= -0.25 * sin(this->yaw + PI / 2) + 1.25 * sin(this->yaw);*/
		shield.x -= 0.25 * cos(my->yaw + PI / 2);
		shield.y -= 0.25 * sin(my->yaw + PI / 2);
		shield.z += 1;
		shield.yaw += PI / 6;
	}
}
}

void koboldMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::Hooks hooks;
	hooks.shield = holdShield;
	Overhaul::Motions::humanoid(my, myStats, dist, KOBOLD, hooks);
}
