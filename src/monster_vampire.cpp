/*-------------------------------------------------------------------------------

BARONY
File: monster_vampire.cpp
Desc: implements all of the vampire monster's code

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
#include "magic/magic.hpp"
#include "prng.hpp"
#include "mod_tools.hpp"

void initVampire(Entity* my, Stat* myStats)
{
	int c;
	node_t* node;

    my->flags[BURNABLE] = true;
	my->initMonster(437); //Sprite 437 = Vampire head model
	my->z = -1;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 329;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 322;
		MONSTER_IDLEVAR = 3;
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != nullptr )
		{
		    if (myStats->sex == FEMALE)
		    {
		        my->sprite = 1137;
		    }
		    if ( !strncmp(map.name, "The Ruins", 9) )
		    {
				strcpy(myStats->name, "young vampire");
		    }
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}

			bool lesserMonster = false;
			if ( !strncmp(myStats->name, "young vampire", strlen("young vampire"))
				&& myStats->leader_uid == 0 )
			{
				lesserMonster = true;
				myStats->HP = 150;
				myStats->MAXHP = myStats->HP;
				myStats->RANDOM_MAXHP = 0;
				myStats->RANDOM_HP = myStats->RANDOM_MAXHP;
				myStats->OLDHP = myStats->HP;
				myStats->STR = 15;
				myStats->RANDOM_STR = 0;
				myStats->DEX = 8;
				myStats->RANDOM_DEX = 0;
				myStats->CON = -5;
				myStats->RANDOM_CON = 0;
				myStats->INT = 15;
				myStats->RANDOM_INT = 0;
				myStats->PER = 5;
				myStats->RANDOM_PER = 0;
				myStats->CHR = -3;
				myStats->RANDOM_CHR = 0;
				myStats->EXP = 0;
				myStats->LVL = 18;
				myStats->GOLD = 50 + rng.rand() % 50;
				myStats->RANDOM_GOLD = 0;
				if ( !myStats->MISC_FLAGS[STAT_FLAG_DISABLE_MINIBOSS] )
				{
					for ( c = 0; c < 4; ++c )
					{
						if ( rng.rand() % 2 == 0 )
						{
							Entity* entity = summonMonster(GHOUL, my->x, my->y);
							if ( entity )
							{
								entity->parent = my->getUID();
								Stat* followerStats = entity->getStats();
								if ( followerStats )
								{
									strcpy(followerStats->name, "enslaved ghoul");
									followerStats->setAttribute("special_npc", "enslaved ghoul");
									followerStats->leader_uid = entity->parent;
								}
								entity->seedEntityRNG(rng.getU32());
							}
						}
					}
				}
			}
			else if ( !strncmp(myStats->name, "Bram Kindly", strlen("Bram Kindly")) )
			{
				myStats->setAttribute("special_npc", "bram kindly");
				strcpy(myStats->name, MonsterData_t::getSpecialNPCName(*myStats).c_str());
				my->sprite = MonsterData_t::getSpecialNPCBaseModel(*myStats);
			    myStats->sex = MALE;
				myStats->setEffectActive(EFF_VAMPIRICAURA, 1);
				myStats->EFFECTS_TIMERS[EFF_VAMPIRICAURA] = -1;
				my->setEffect(EFF_MAGICRESIST, true, -1, true); //-1 duration, never expires.
			}

			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// generates equipment and weapons if available from editor
			createMonsterEquipment(myStats, rng);

			// create any custom inventory items from editor if available
			createCustomInventory(myStats, customItemsToGenerate, rng);

			// count if any custom inventory items from editor
			int customItems = countCustomItems(myStats); //max limit of 6 custom items per entity.

			// count any inventory items set to default in edtior
			int defaultItems = countDefaultItems(myStats);

			my->setHardcoreStats(*myStats);

			newItem(SPELLBOOK_VAMPIRIC_AURA, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
			newItem(SPELLBOOK_DRAIN_SOUL, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);

			// generate the default inventory items for the monster, provided the editor sprite allowed enough default slots
			switch ( defaultItems )
			{
				case 6:
				case 5:
				case 4:
				case 3:
				case 2:
					if ( rng.rand() % 4 == 0 ) // 1 in 4
					{
						newItem(MAGICSTAFF_BLEED, static_cast<Status>(DECREPIT + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
					}
				case 1:
					if ( rng.rand() % 10 == 0 ) // 1 in 10
					{
						newItem(VAMPIRE_DOUBLET, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
					}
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
						//myStats->weapon = newItem(SHORTBOW, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
						break;
					case 4:
					case 5:
					case 6:
					case 7:
						//myStats->weapon = newItem(CROSSBOW, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
						break;
					case 8:
					case 9:
						//myStats->weapon = newItem(MAGICSTAFF_COLD, EXCELLENT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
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
						//myStats->helmet = newItem(LEATHER_HELM, DECREPIT, -1 + rng.rand() % 2, 1, 0, false, nullptr);
						break;
					case 6:
					case 7:
					case 8:
					case 9:
						//myStats->helmet = newItem(IRON_HELM, DECREPIT, -1 + rng.rand() % 2, 1, 0, false, nullptr);
						break;
				}
			}

			//give shield
			if ( myStats->shield == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_SHIELD] == 1 )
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
						//myStats->shield = newItem(WOODEN_SHIELD, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
						break;
					case 8:
						//myStats->shield = newItem(BRONZE_SHIELD, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
						break;
					case 9:
						//myStats->shield = newItem(IRON_SHIELD, DECREPIT, -1 + rng.rand() % 2, 1, rng.rand(), false, nullptr);
						break;
				}
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/vampire.json.
	Overhaul::Bodies::create(*my, myStats, VAMPIRE, actVampireLimb);
}

void actVampireLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void vampireDie(Entity* my)
{
	Entity* gib = spawnGib(my);
	gib->sprite = my->sprite;
    gib->skill[5] = 1;
	serverSpawnGibForClient(gib);
	for ( int c = 0; c < 12; c++ )
	{
		Entity* gib = spawnGib(my);
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	playSoundEntity(my, 325 + local_rng.rand() % 4, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}

#define VAMPIREWALKSPEED .12

namespace
{
using Overhaul::Motions::Step;

void recover(Entity& body, Stat*, int child)
{
	Entity* my = &body;
	if ( multiplayer != CLIENT && child == 1 )
	{
		if ( my->monsterAttack != MONSTER_POSE_VAMPIRE_DRAIN
			&& my->monsterAttack != MONSTER_POSE_VAMPIRE_AURA_CHARGE )
		{
			limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0, false, 0.0);
		}
	}
}

Step followRightArm(Entity& body, Entity& limb, int part)
{
	Entity* my = &body;
	if ( part == LIMB_HUMANOID_LEFTARM
		&& ((my->monsterSpecialState == VAMPIRE_CAST_DRAIN || my->monsterSpecialState == VAMPIRE_CAST_AURA )
		&& my->monsterAttack != 0) )
	{
		// leftarm follows the right arm during special attack
		// will not work when shield is visible
		// else animate normally.
		node_t* shieldNode = list_Node(&my->children, 8);
		if ( shieldNode )
		{
			Entity* shield = (Entity*)shieldNode->element;
			if ( shield->flags[INVISIBLE] )
			{
				Entity* weaponarm = nullptr;
				node_t* weaponarmNode = list_Node(&my->children, LIMB_HUMANOID_RIGHTARM);
				if ( weaponarmNode )
				{
					weaponarm = (Entity*)weaponarmNode->element;
				}
				else
				{
					return Step::STOP;
				}
				limb.pitch = weaponarm->pitch;
				limb.roll = -weaponarm->roll;
			}
		}
		return Step::SKIP;
	}
	if ( part == LIMB_HUMANOID_LEFTARM )
	{
		// for clients to adjust roll in case the above roll/pitch code was not cleared.
		limb.roll = 0;
	}
	return Step::WALK;
}

bool specialAttacks(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
	Entity* weaponarm = &arm;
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
	Entity* leftarm = nullptr;
	// set leftarm
	node_t* leftarmNode = list_Node(&my->children, LIMB_HUMANOID_LEFTARM);
	if ( leftarmNode )
	{
		leftarm = (Entity*)leftarmNode->element;
	}
	else
	{
		return false;
	}

	if ( my->monsterAttack == MONSTER_POSE_VAMPIRE_DRAIN )
	{
		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0;
			createParticleDot(my);
			// play casting sound
			playSoundEntityLocal(my, 170, 64);
			// monster scream
			playSoundEntityLocal(my, MONSTER_SPOTSND, 128);
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 5 * PI / 4, false, 0.0);
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 14 * PI / 8, true, 0.1);
			limbAnimateToLimit(my, ANIMATE_WEAPON_YAW, 0.25, 2 * PI / 8, false, 0.0);
		}

		if ( my->monsterAttackTime >= 2 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				// throw the spell
				my->attack(MONSTER_POSE_MELEE_WINDUP1, 0, nullptr);
			}
		}
		++my->monsterAttackTime;
	}
	else if ( my->monsterAttack == MONSTER_POSE_VAMPIRE_AURA_CHARGE )
	{

		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 6 * PI / 4;
			leftarm->pitch = 6 * PI / 4;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0;
			createParticleDot(my);
			// play casting sound
			playSoundEntityLocal(my, 170, 64);
			// monster scream
			playSoundEntityLocal(my, MONSTER_SPOTSND, 128);
			if ( multiplayer != CLIENT )
			{
				myStats->setEffectActive(EFF_PARALYZED, 1);
				myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 50;
			}
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, 0.05, 2 * PI / 8, true, 0.05);
		limbAnimateToLimit(weaponarm, ANIMATE_ROLL, -0.1, 15 * PI / 8, false, 0.0);
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 14 * PI / 8, true, 0.1);
		}

		if ( my->monsterAttackTime >= 6 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			// reset the limbs
			weaponarm->skill[0] = rightbody->skill[0];
			my->monsterWeaponYaw = 0;
			weaponarm->pitch = rightbody->pitch;
			weaponarm->roll = 0;
			my->monsterArmbended = 0;
			leftarm->roll = 0;
			leftarm->pitch = 0;
			if ( multiplayer != CLIENT )
			{
				my->attack(MONSTER_POSE_VAMPIRE_AURA_CAST, 0, nullptr);
			}
		}
		++my->monsterAttackTime;
	}
	else if ( my->monsterAttack == MONSTER_POSE_VAMPIRE_AURA_CAST )
	{
		weaponarm->roll = 0;
		leftarm->roll = 0;
	}
	else
	{
		my->handleWeaponArmAttack(weaponarm);
	}
	return true;
}

void turnLeftArm(Entity& body, Entity& limb, int part)
{
	Entity* my = &body;
	if ( part != LIMB_HUMANOID_LEFTARM ) { return; }
	if ( my->monsterSpecialState == VAMPIRE_CAST_DRAIN || my->monsterSpecialState == VAMPIRE_CAST_AURA )
	{
		limb.yaw -= MONSTER_WEAPONYAW;
	}
}
}

void vampireMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::Hooks hooks;
	hooks.root = recover;
	hooks.step = followRightArm;
	hooks.weaponArm = specialAttacks;
	hooks.bentArm = turnLeftArm;
	Overhaul::Motions::humanoid(my, myStats, dist, VAMPIRE, hooks);
}

void Entity::vampireChooseWeapon(const Entity* target, double dist)
{
	if ( monsterSpecialState != 0 )
	{
		return;
	}

	Stat *myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	int specialRoll = -1;
	int bonusFromHP = 0;

	if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 )
	{
		Stat* targetStats = target->getStats();
		if ( !targetStats )
		{
			return;
		}

		// occurs less often against fellow monsters.
		specialRoll = local_rng.rand() % (20 + 50 * (target->behavior == &actMonster));
		if ( myStats->HP <= myStats->MAXHP * 0.8 )
		{
			bonusFromHP += 1; // +5% chance if on low health
		}
		if ( myStats->HP <= myStats->MAXHP * 0.4 )
		{
			bonusFromHP += 3; // +extra 15% chance if on lower health
		}

		int requiredRoll = (1 + bonusFromHP);
		if ( targetStats->type == HUMAN )
		{
			requiredRoll++; // tasty human
		}
		if ( targetStats->HUNGER < 500 )
		{
			requiredRoll++; // tasty weak human
		}

		// check the roll
		if ( specialRoll < requiredRoll )
		{
			node_t* node = nullptr;
			bool chooseAura = false;
			if ( !myStats->getEffectActive(EFF_VAMPIRICAURA) )
			{
				if ( myStats->HP <= myStats->MAXHP * 0.4)
				{
					if ( local_rng.rand() % 4 > 0 )
					{
						chooseAura = true; // 75% chance if low HP
					}
				}
				if ( !chooseAura )
				{
					if ( local_rng.rand() % 5 == 0 )
					{
						chooseAura = true; // 20% chance base
					}
				}
			}
			
			if ( chooseAura )
			{
				node = itemNodeInInventory(myStats, SPELLBOOK_VAMPIRIC_AURA, static_cast<Category>(-1));
				if ( node != nullptr )
				{
					swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
					monsterSpecialState = VAMPIRE_CAST_AURA;
					serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
					monsterHitTime = HITRATE * 2; // force immediate attack
					return;
				}
			}
			else
			{
				node = itemNodeInInventory(myStats, SPELLBOOK_DRAIN_SOUL, static_cast<Category>(-1));
				if ( node != nullptr )
				{
					swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
					monsterSpecialState = VAMPIRE_CAST_DRAIN;
					serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
					monsterHitTime = HITRATE * 2; // force immediate attack
					return;
				}
			}
		}
	}

	bool inMeleeRange = monsterInMeleeRange(target, dist);

	if ( inMeleeRange )
	{
		//Switch to a melee weapon if not already wielding one. Unless monster special state is overriding the AI.
		if ( !myStats->weapon || !isMeleeWeapon(*myStats->weapon) )
		{
			node_t* weaponNode = getMeleeWeaponItemNodeInInventory(myStats);
			if ( !weaponNode )
			{
				return; //Resort to fists.
			}

			bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false);
			if ( !swapped )
			{
				//Don't return so that monsters will at least equip ranged weapons in melee range if they don't have anything else.
			}
			else
			{
				return;
			}
		}
		else
		{
			return;
		}
	}

	//Switch to a thrown weapon or a ranged weapon.
	if ( !myStats->weapon || isMeleeWeapon(*myStats->weapon) )
	{
		node_t *weaponNode = getRangedWeaponItemNodeInInventory(myStats, true);
		if ( !weaponNode )
		{
			return; //Nothing available
		}
		bool swapped = swapMonsterWeaponWithInventoryItem(this, myStats, weaponNode, false, false);
		return;
	}
	return;
}
