/*-------------------------------------------------------------------------------

	BARONY
	File: monster_gnome.cpp
	Desc: implements all of the gnome monster's code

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
#include "prng.hpp"
#include "mod_tools.hpp"

real_t getNormalHeightMonsterG(Entity& my)
{
	return 1.5;
}

enum MonsterGVariant
{
	NONE,
	SAPPER,
	SKIRMISHER,
	BERSERKER
};

void initMonsterG(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(1569);
	my->z = getNormalHeightMonsterG(*my);

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 736;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 730;
		MONSTER_IDLEVAR = 3;
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
			if ( myStats->sex == FEMALE )
			{
				my->sprite = 1570;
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

			// random effects
			/*if ( rng.rand() % 8 == 0 )
			{
				myStats->setEffectActive(EFF_ASLEEP, 1);
				myStats->EFFECTS_TIMERS[EFF_ASLEEP] = 1800 + rng.rand() % 1800;
			}*/

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

			// count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			MonsterGVariant variant = NONE;

			Item* item = nullptr;
			if ( myStats->getAttribute("monster_g_type") == "" )
			{
				switch ( rng.rand() % 3 )
				{
				case 0:
					myStats->setAttribute("monster_g_type", "sapper");
					variant = SAPPER;
					if ( defaultItems >= 1 )
					{
						item = newItem(GREASE_BALL, SERVICABLE, 0, rng.rand() % 2 + 2, rng.rand(), false, &myStats->inventory);
						item->isDroppable = rng.rand() % 5 == 0;
					}
					if ( defaultItems >= 2 )
					{
						if ( rng.rand() % 4 == 0 )
						{
							item = newItem(POTION_FIRESTORM, SERVICABLE, 0, rng.rand() % 2 + 1, rng.rand(), false, &myStats->inventory);
							item->isDroppable = rng.rand() % 5 == 0;
						}
						item = newItem(POTION_SICKNESS, SERVICABLE, -2, rng.rand() % 2 + 1, rng.rand(), false, &myStats->inventory);
						item->isDroppable = rng.rand() % 5 == 0;
					}
					break;
				case 1:
					myStats->setAttribute("monster_g_type", "skirmisher");
					variant = SKIRMISHER;
					if ( defaultItems >= 1 )
					{
						item = newItem(BOLAS, SERVICABLE, 0, rng.rand() % 2 + 2, rng.rand(), false, &myStats->inventory);
						item->isDroppable = rng.rand() % 5 == 0;
					}
					if ( defaultItems >= 2 )
					{
						item = newItem(GREASE_BALL, SERVICABLE, 0, rng.rand() % 2 + 2, rng.rand(), false, &myStats->inventory);
						item->isDroppable = rng.rand() % 5 == 0;
					}
					break;
				case 2:
					myStats->setAttribute("monster_g_type", "berserker");
					variant = BERSERKER;
					break;
				default:
					break;
				}
			}

			if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
			{
				if ( variant == SKIRMISHER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->weapon = newItem(STEEL_SWORD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
					else
					{
						myStats->weapon = newItem(STEEL_AXE, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
				else if ( variant == SAPPER )
				{
					if ( rng.rand() % 5 == 0 )
					{
						myStats->weapon = newItem(STEEL_FLAIL, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
					else
					{
						myStats->weapon = newItem(STEEL_MACE, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
					
				}
				else if ( variant == BERSERKER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->weapon = newItem(STEEL_AXE, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
			}

			if ( myStats->shield == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_SHIELD] == 1 )
			{
				if ( variant == SAPPER )
				{
					if ( rng.rand() % 2 )
					{
					}
					else
					{
						if ( rng.rand() % 2 )
						{
							myStats->shield = newItem(IRON_SHIELD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
						else
						{
							myStats->shield = newItem(WOODEN_SHIELD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
					}
				}
			}

			if ( myStats->helmet == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_HELM] == 1 )
			{
				if ( variant == SKIRMISHER )
				{
					myStats->helmet = newItem(HAT_HOOD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
				}
			}

			if ( myStats->shoes == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_BOOTS] == 1 )
			{
				if ( variant == SKIRMISHER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->shoes = newItem(LEATHER_BOOTS, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
				else if ( variant == SAPPER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->shoes = newItem(LEATHER_BOOTS, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
			}

			if ( myStats->gloves == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_GLOVES] == 1 )
			{
				if ( variant == SKIRMISHER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->gloves = newItem(GLOVES, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
				else if ( variant == SAPPER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->gloves = newItem(GLOVES, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
				else if ( variant == BERSERKER )
				{
					if ( !myStats->weapon )
					{
						if ( rng.rand() % 2 )
						{
							myStats->gloves = newItem(IRON_KNUCKLES, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
						else if ( rng.rand() % 3 > 0 )
						{
							myStats->gloves = newItem(BRASS_KNUCKLES, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
						else
						{
							myStats->gloves = newItem(SPIKED_GAUNTLETS, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						}
					}
				}
			}

			if ( myStats->cloak == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_CLOAK] == 1 )
			{
				if ( variant == SKIRMISHER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->cloak = newItem(CLOAK, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
			}

			if ( myStats->breastplate == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_ARMOR] == 1 )
			{
				if ( variant == BERSERKER )
				{
					if ( rng.rand() % 2 )
					{
						myStats->breastplate = newItem(TUNIC, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
					}
				}
			}

			if ( myStats->amulet == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_AMULET] == 1 )
			{
				if ( variant == SAPPER )
				{
					if ( rng.rand() % 10 == 0 )
					{
						myStats->amulet = newItem(AMULET_BURNINGRESIST, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
						myStats->amulet->isDroppable = rng.rand() % 5 == 0;
					}
					else
					{
						myStats->amulet = newItem(AMULET_BURNINGRESIST, static_cast<Status>(WORN + rng.rand() % 2), -1, 1, rng.rand(), false, nullptr);
						myStats->amulet->isDroppable = rng.rand() % 10 == 0;
					}
				}
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/gremlin.json.
	Overhaul::Bodies::create(*my, myStats, GREMLIN, actGnomeLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actMonsterGLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void monsterGDie(Entity* my)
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

	playSoundEntity(my, 733 + local_rng.rand() % 3, 128);

	my->spawnBlood();

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}

#define MONSTER_GWALKSPEED .13

namespace
{
// Set while the debug command that poses monsters is on.
bool posing = false;

void recover(Entity& body, Stat*, int child)
{
	Entity* my = &body;
	if ( my->monsterAttack != MONSTER_POSE_RANGED_WINDUP3 && my->monsterAttack != MONSTER_POSE_SPECIAL_WINDUP1
		&& child == 1 && multiplayer != CLIENT )
	{
		limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0, false, 0.0);
	}
}

bool throwOrCast(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
	Entity* weaponarm = &arm;
	if ( my->monsterAttack == MONSTER_POSE_RANGED_WINDUP3
		|| my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
	{
		Entity* rightbody = nullptr;
		// set rightbody to left leg.
		node_t* rightbodyNode = list_Node(&my->children, LIMB_HUMANOID_LEFTLEG);
		if ( rightbodyNode )
		{
			rightbody = (Entity*)rightbodyNode->element;
		}
		else
		{
			return false;
		}

		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0;
			playSoundEntityLocal(my, 736 + local_rng.rand() % 3, 128);
			createParticleDot(my);
			if ( multiplayer != CLIENT )
			{
				my->setEffect(EFF_STUNNED, true, 40, false);
			}
		}
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 11 * PI / 6, false, 0.0);
			limbAnimateToLimit(my, ANIMATE_WEAPON_YAW, 0.05, 2 * PI / 8, false, 0.0);
		}
		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 7 * PI / 4, true, 0.0);
		//limbAnimateToLimit(weaponarm, ANIMATE_ROLL, -0.25, 7 * PI / 4, false, 0.0);

		if ( my->monsterAttackTime >= 4 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				if ( my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
				{
					my->attack(MONSTER_POSE_MAGIC_WINDUP3, 0, nullptr);
				}
				else
				{
					my->attack(MONSTER_POSE_MELEE_WINDUP1, 0, nullptr);
				}
			}
		}
	}
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
	{
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterAttackTime == 1 )
			{
				int spellID = SPELL_SPEED;
				if ( my->monsterSpecialState == MONSTER_G_SPECIAL_CAST1 )
				{
					castSpell(my->getUID(), getSpellFromID(spellID), true, false);
				}
			}
		}
		if ( weaponarm->pitch >= 3 * PI / 2 )
		{
			my->monsterArmbended = 1;
		}

		if ( weaponarm->skill[1] == 0 )
		{
			// chop forwards
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, 0.4, PI / 3, false, 0.0) )
			{
				weaponarm->skill[1] = 1;
			}
		}
		else if ( weaponarm->skill[1] >= 1 )
		{
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 7 * PI / 4, false, 0.0) )
			{
				Entity* rightbody = nullptr;
				// set rightbody to left leg.
				node_t* rightbodyNode = list_Node(&my->children, LIMB_HUMANOID_LEFTLEG);
				if ( rightbodyNode )
				{
					rightbody = (Entity*)rightbodyNode->element;
				}
				if ( rightbody )
				{
					weaponarm->skill[0] = rightbody->skill[0];
					weaponarm->pitch = rightbody->pitch;
				}
				my->monsterWeaponYaw = 0;
				weaponarm->roll = 0;
				my->monsterArmbended = 0;
				my->monsterAttack = 0;
			}
		}
	}
	else
	{
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP1 &&
			my->monsterSpecialState == MONSTER_G_SPECIAL_CAST1
				&& my->monsterAttackTime == 0 )
			{
				my->setEffect(EFF_STUNNED, true, 50, false);
			}
		}
		my->handleWeaponArmAttack(weaponarm);
	}
	return true;
}

void pose(Entity& body, Stat*)
{
	Entity* my = &body;
	if ( posing && my->monsterAttack == 0 && !my->getStats()->getEffectActive(EFF_ASLEEP) )
	{
		my->pitch = my->fskill[0];
		if ( my->fskill[1] > 0.0 )
		{
			my->fskill[1] = std::max(0.0, my->fskill[1] - 0.05);
			my->z += -3.0 * sqrt(sin(PI * my->fskill[1]));
		}
	}
}
}

void monsterGMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	posing = monsterDebugModels(my, &dist);

	Overhaul::Motions::Hooks hooks;
	hooks.root = recover;
	hooks.weaponArm = throwOrCast;
	hooks.beforeLift = pose;
	Overhaul::Motions::humanoid(my, myStats, dist, GREMLIN, hooks);
}

void Entity::monsterGChooseWeapon(const Entity* target, double dist)
{
	if ( monsterSpecialState != 0 )
	{
		//Holding a weapon assigned from the special attack. Don't switch weapons.
		//messagePlayer()
		return;
	}

	Stat* myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	if ( myStats->weapon && (itemCategory(myStats->weapon) == SPELLBOOK) )
	{
		return;
	}

	bool inMeleeRange = monsterInMeleeRange(target, dist);

	//if ( inMeleeRange )
	//{
	//	//if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 && local_rng.rand() % 10 == 0 )
	//	//{
	//	//	bool tryThrow = true;
	//	//	if ( tryThrow )
	//	//	{
	//	//		node_t* thrownNode = itemNodeInInventory(myStats, -1, THROWN);
	//	//		if ( thrownNode )
	//	//		{
	//	//			bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, thrownNode, false, true);
	//	//			if ( !swapped )
	//	//			{
	//	//				//Don't return, make sure holding a melee weapon at least.
	//	//			}
	//	//			else
	//	//			{
	//	//				monsterSpecialState = MONSTER_M_SPECIAL_THROW;
	//	//				return;
	//	//			}
	//	//		}
	//	//	}
	//	//}

	//	//Switch to a melee weapon if not already wielding one. Unless monster special state is overriding the AI.
	//	if ( !myStats->weapon || !isMeleeWeapon(*myStats->weapon) )
	//	{
	//		node_t* weaponNode = getMeleeWeaponItemNodeInInventory(myStats);
	//		if ( !weaponNode )
	//		{
	//			/*if ( myStats->weapon && myStats->weapon->type == MAGICSTAFF_SLOW )
	//			{
	//				monsterUnequipSlotFromCategory(myStats, &myStats->weapon, MAGICSTAFF);
	//			}*/
	//			return; //Resort to fists.
	//		}

	//		bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, true);
	//		if ( !swapped )
	//		{
	//			//Don't return so that monsters will at least equip ranged weapons in melee range if they don't have anything else.
	//		}
	//		else
	//		{
	//			return;
	//		}
	//	}
	//	else
	//	{
	//		return;
	//	}
	//}

	if ( myStats->getAttribute("monster_g_type") == "berserker" )
	{
		int roll = 10;
		if ( myStats->getEffectActive(EFF_SLOW) || myStats->HP <= myStats->MAXHP / 2 )
		{
			roll = 3;
		}
		if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0
			&& local_rng.rand() % roll == 0 && !myStats->getEffectActive(EFF_FAST) )
		{
			if ( dist >= TOUCHRANGE )
			{
				monsterSpecialState = MONSTER_G_SPECIAL_CAST1;
			}
		}
		return;
	}

	//Switch to a thrown weapon or a ranged weapon
	if ( dist < 80.0 )
	{
		int tiles = dist / 16;
		//First search the inventory for a THROWN weapon.
		node_t* weaponNode = nullptr;
		int roll = 10;
		if ( tiles <= 3 )
		{
			roll = 5;
		}
		if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0
			&& local_rng.rand() % roll == 0 )
		{
			Stat* targetStats = target ? target->getStats() : nullptr;
			if ( (dist > STRIKERANGE) || (targetStats && targetStats->getEffectActive(EFF_MAGIC_GREASE)) )
			{
				if ( (targetStats && targetStats->getEffectActive(EFF_MAGIC_GREASE)) )
				{
					// first item
					weaponNode = itemNodeInInventory(myStats, -1, POTION);
				}
				else
				{
					weaponNode = itemNodeInInventory(myStats, -1, POTION, true); // random
				}
			}
			if ( !weaponNode || local_rng.rand() % 4 == 0 )
			{
				weaponNode = itemNodeInInventory(myStats, -1, THROWN, true);
			}
			if ( weaponNode )
			{
				if ( swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, true) )
				{
					monsterSpecialState = MONSTER_G_SPECIAL_THROW;
					return;
				}
			}
		}
		//if ( !weaponNode )
		//{
		//	//If couldn't find any, search the inventory for a ranged weapon.
		//	weaponNode = getRangedWeaponItemNodeInInventory(myStats, true);
		//}

		bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, true);
		return;
	}

	return;
}