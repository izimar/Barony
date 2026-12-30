/*-------------------------------------------------------------------------------

	BARONY
	File: monster_incubus.cpp
	Desc: implements all of the incubus monster's code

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
#include "mod_tools.hpp"

void initIncubus(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = true;
	my->initMonster(445); //Sprite 445 = incubus head sprite
	my->z = -1;

	if ( multiplayer != CLIENT )
	{
		MONSTER_SPOTSND = 282;
		MONSTER_SPOTVAR = 3;
		MONSTER_IDLESND = 276;
		MONSTER_IDLEVAR = 3;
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

			if ( !strncmp(myStats->name, "inner demon", strlen("inner demon")) )
			{
				Entity* parent = uidToEntity(my->parent);
				if ( !parent )
				{
					myStats->HP = 0;
				}
				else
				{
					Stat* parentStats = parent->getStats();
					if ( !parentStats )
					{
						myStats->HP = 0;
					}
					else
					{
						myStats->HP = parentStats->HP;
						myStats->MAXHP = myStats->HP;
						myStats->OLDHP = myStats->HP;
						myStats->STR = -999;
						myStats->DEX = std::min(parentStats->DEX, 15);
						// pretend the parent wasn't defending as this gets added in AC() call.
						bool wasDefending = parentStats->defending;
						parentStats->defending = false;
						myStats->CON = AC(parentStats);
						parentStats->defending = wasDefending;

						myStats->INT = parentStats->INT;
						myStats->PER = parentStats->PER;
						myStats->CHR = parentStats->CHR;
						myStats->LVL = parentStats->LVL;
						myStats->GOLD = 0;
			
						myStats->weapon = newItem(TOOL_WHIP, EXCELLENT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, true, nullptr);
					}
				}
			}
			else
			{
				bool lesserMonster = false;
				if ( !strncmp(myStats->name, "lesser incubus", strlen("lesser incubus")) )
				{
					lesserMonster = true;
					myStats->HP = 80;
					myStats->MAXHP = myStats->HP;
					myStats->OLDHP = myStats->HP;
					myStats->STR = 12;
					myStats->DEX = 6;
					myStats->CON = 3;
					myStats->INT = -2;
					myStats->PER = 5;
					myStats->CHR = 5;
					myStats->EXP = 0;
					myStats->LVL = 15;
				}
				// apply random stat increases if set in stat_shared.cpp or editor
				setRandomMonsterStats(myStats, rng);

				// generate 6 items max, less if there are any forced items from boss variants
				int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

				// boss variants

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

				// always give special spell to incubus, undroppable.
				newItem(SPELLBOOK_STEAL_WEAPON, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
				newItem(SPELLBOOK_CHARM_MONSTER, DECREPIT, 0, 1, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);

				if ( myStats->getAttribute("special_npc") == "johann" )
				{
					//newItem(POTION_CONFUSION, SERVICABLE, 0, 10 + rng.rand() % 3, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
					//newItem(POTION_THUNDERSTORM, SERVICABLE, 0, 10 + rng.rand() % 3, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
				}
				else
				{
					if ( rng.rand() % 4 == 0 ) // 1 in 4
					{
						newItem(POTION_CONFUSION, SERVICABLE, 0, 0 + rng.rand() % 3, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
					}
					else // 3 in 4
					{
						newItem(POTION_BOOZE, SERVICABLE, 0, 1 + rng.rand() % 3, MONSTER_ITEM_UNDROPPABLE_APPEARANCE, false, &myStats->inventory);
					}
				}


				// generate the default inventory items for the monster, provided the editor sprite allowed enough default slots
				switch ( defaultItems )
				{
					case 6:
					case 5:
					case 4:
					case 3:
						if ( rng.rand() % 2 == 0 && !lesserMonster ) // 1 in 2
						{
							newItem(MAGICSTAFF_COLD, SERVICABLE, 0, 1, rng.rand(), false, &myStats->inventory);
						}
					case 2:
						if ( rng.rand() % 5 == 0 ) // 1 in 5
						{
							if ( rng.rand() % 2 == 0 )
							{
								newItem(MASK_MASQUERADE, WORN, -2 + rng.rand() % 3, 1, rng.rand(), false, &myStats->inventory);
							}
							else
							{
								newItem(POTION_CONFUSION, SERVICABLE, 0, 1 + rng.rand() % 2, rng.rand(), false, &myStats->inventory);
							}
						}
					case 1:
						if ( rng.rand() % 3 == 0 ) // 1 in 3
						{
							newItem(POTION_BOOZE, SERVICABLE, 0, 1 + rng.rand() % 3, rng.rand(), false, &myStats->inventory);
						}
						break;
					default:
						break;
				}

				//give weapon
				if ( lesserMonster )
				{
					if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
					{
						switch ( rng.rand() % 10 )
						{
							case 0:
							case 1:
								myStats->weapon = newItem(CROSSBOW, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							case 2:
							case 3:
							case 4:
							case 5:
							case 6:
							case 7:
							case 8:
								myStats->weapon = newItem(STEEL_HALBERD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
							case 9:
								myStats->weapon = newItem(MAGICSTAFF_COLD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
						}
					}
				}
				else if ( myStats->weapon == nullptr && myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] == 1 )
				{
					switch ( rng.rand() % 10 )
					{
						case 0:
						case 1:
						case 2:
						case 3:
							myStats->weapon = newItem(CRYSTAL_SPEAR, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 4:
						case 5:
						case 6:
							myStats->weapon = newItem(CROSSBOW, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 7:
						case 8:
							myStats->weapon = newItem(STEEL_HALBERD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
						case 9:
							myStats->weapon = newItem(MAGICSTAFF_COLD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
							break;
					}
				}

				// give shield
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
							case 6:
							case 7:
								break;
							case 8:
							case 9:
								myStats->shield = newItem(MIRROR_SHIELD, static_cast<Status>(WORN + rng.rand() % 2), -1 + rng.rand() % 3, 1, rng.rand(), false, nullptr);
								break;
						}
					}
				}
			}
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/incubus.json.
	Overhaul::Bodies::create(*my, myStats, INCUBUS, actIncubusLimb);
}

void actIncubusLimb(Entity* my)
{
	my->actMonsterLimb();
}

void incubusDie(Entity* my)
{
	Stat* myStats = my->getStats();
	if ( myStats && !strncmp(myStats->name, "inner demon", strlen("inner demon")) )
	{
		// die, no blood.
		//spawnMagicEffectParticles(my->x, my->y, my->z, 171);
		createParticleErupt(my, 983);
		serverSpawnMiscParticles(my, PARTICLE_EFFECT_ERUPT, 983);
		//playSoundEntity(my, 279 + local_rng.rand() % 3, 128);
		playSoundEntity(my, 178, 128);
		my->removeMonsterDeathNodes();
		list_RemoveNode(my->mynode);
		return;
	}

	for ( int c = 0; c < 12; c++ )
	{
		Entity* gib = spawnGib(my);
		if (c < 6) {
			gib->sprite = my->sprite + c;
			gib->skill[5] = 1; // poof
		}
		serverSpawnGibForClient(gib);
	}

	my->spawnBlood();

	playSoundEntity(my, 279 + local_rng.rand() % 3, 128);

	my->removeMonsterDeathNodes();

	list_RemoveNode(my->mynode);
	return;
}

#define INCUBUSWALKSPEED .07

namespace
{
using Overhaul::Motions::Step;

void recover(Entity& body, Stat*, int child)
{
	Entity* my = &body;
	if ( multiplayer != CLIENT && child == 1 )
	{
		if ( my->monsterAttack != MONSTER_POSE_MAGIC_WINDUP3
			&& my->monsterAttack != MONSTER_POSE_INCUBUS_TELEPORT
			&& my->monsterAttack != MONSTER_POSE_INCUBUS_TAUNT )
		{
			limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0, false, 0.0);
		}
	}
}

Step followRightArm(Entity& body, Entity& limb, int part)
{
	Entity* my = &body;
	if ( part == LIMB_HUMANOID_LEFTARM &&
	((my->monsterSpecialState == INCUBUS_STEAL && my->monsterAttack != 0 ) ||
	my->monsterAttack == MONSTER_POSE_INCUBUS_TELEPORT
		|| my->monsterAttack == MONSTER_POSE_INCUBUS_TAUNT) )
	{
		// leftarm follows the right arm during special steal state/teleport attack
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

	// potion special throw
	if ( my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1 )
	{
		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			createParticleDot(my);
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 5 * PI / 4, false, 0.0);

		if ( my->monsterAttackTime >= ANIMATE_DURATION_WINDUP * 4 / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				my->attack(1, 0, nullptr);
			}
		}
		++my->monsterAttackTime;
	}
	else if ( my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP3 )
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
			playSoundEntityLocal(my, MONSTER_SPOTSND + 1, 128);
		}

		limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.25, 5 * PI / 4, false, 0.0);
		if ( multiplayer != CLIENT )
		{
			// move the head and weapon yaw
			limbAnimateToLimit(my, ANIMATE_PITCH, -0.1, 14 * PI / 8, true, 0.1);
			limbAnimateToLimit(my, ANIMATE_WEAPON_YAW, 0.25, 1 * PI / 8, false, 0.0);
		}

		if ( my->monsterAttackTime >= 3 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			if ( multiplayer != CLIENT )
			{
				// throw the spell
				my->attack(MONSTER_POSE_MELEE_WINDUP1, 0, nullptr);
			}
		}
	}
	// teleport animation
	else if( my->monsterAttack == MONSTER_POSE_INCUBUS_TELEPORT
		|| my->monsterAttack == MONSTER_POSE_INCUBUS_TAUNT )
	{
		if ( my->monsterAttackTime == 0 )
		{
			// init rotations
			weaponarm->pitch = 0;
			my->monsterArmbended = 0;
			my->monsterWeaponYaw = 0;
			weaponarm->roll = 0;
			weaponarm->skill[1] = 0; // use this for direction of animation
			// monster scream
			if ( my->monsterAttack == MONSTER_POSE_INCUBUS_TAUNT )
			{
				playSoundEntityLocal(my, 276 + local_rng.rand() % 3, 128);
			}
			else
			{
				playSoundEntityLocal(my, 282 + 2, 128);
			}
			if ( multiplayer != CLIENT )
			{
				// set overshoot for head, freeze incubus in place
				my->monsterAnimationLimbOvershoot = ANIMATE_OVERSHOOT_TO_SETPOINT;
				myStats->setEffectActive(EFF_PARALYZED, 1);
				if ( my->monsterAttack == MONSTER_POSE_INCUBUS_TAUNT )
				{
					myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 250;
				}
				else
				{
					myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 100;
				}
			}
		}

		if ( weaponarm->skill[1] == 0 )
		{
			// wind up arm, change direction when setpoint reached.
			if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -0.2, 13 * PI / 8, false, 0.0) )
			{
				weaponarm->skill[1] = 1;
			}
		}
		else
		{
			// swing and flare out arm.
			limbAnimateToLimit(weaponarm, ANIMATE_PITCH, 0.1, 2 * PI / 16, false, 0.0);
			limbAnimateToLimit(weaponarm, ANIMATE_ROLL, -0.1, 31 * PI / 16, false, 0.0);
		}

		if ( multiplayer != CLIENT )
		{
			// move the head back and forth.
			// keeps between PI and 0 (2PI) so we can lower the head at completion to 0 (2PI).
			if ( my->monsterAnimationLimbOvershoot >= ANIMATE_OVERSHOOT_TO_SETPOINT )
			{
				if ( my->monsterAttack == MONSTER_POSE_INCUBUS_TAUNT )
				{
					limbAnimateWithOvershoot(my, ANIMATE_PITCH, -0.05, 7 * PI / 4, -0.05, 15 * PI / 8, ANIMATE_DIR_POSITIVE);
				}
				else
				{
					limbAnimateWithOvershoot(my, ANIMATE_PITCH, -0.1, 7 * PI / 4, -0.1, 15 * PI / 8, ANIMATE_DIR_POSITIVE);
				}
			}
			else
			{
				// after 1 cycle is complete, reset the overshoot flag and repeat the animation.
				my->monsterAnimationLimbOvershoot = ANIMATE_OVERSHOOT_TO_SETPOINT;
			}
		}

		// animation takes roughly 2 seconds.
		int duration = 10;
		if ( my->monsterAttack == MONSTER_POSE_INCUBUS_TAUNT )
		{
			duration = 50;
		}
		if ( my->monsterAttackTime >= ANIMATE_DURATION_WINDUP * duration / (monsterGlobalAnimationMultiplier / 10.0) )
		{
			weaponarm->skill[0] = rightbody->skill[0];
			weaponarm->pitch = rightbody->pitch;
			weaponarm->roll = -PI / 32;
			my->monsterArmbended = 0;
			my->monsterAttack = 0;
			Entity* leftarm = nullptr;
			node_t* leftarmNode = list_Node(&my->children, LIMB_HUMANOID_LEFTARM);
			if ( leftarmNode )
			{
				leftarm = (Entity*)leftarmNode->element;
				leftarm->roll = PI / 32;
			}
			else
			{
				return false;
			}
			if ( multiplayer != CLIENT )
			{
				my->monsterAnimationLimbOvershoot = ANIMATE_OVERSHOOT_NONE;
			}
		}
		++my->monsterAttackTime; // manually increment timer
	}
	else
	{
		my->handleWeaponArmAttack(weaponarm);
		if ( my->monsterAttack != MONSTER_POSE_MELEE_WINDUP2 && my->monsterAttack != 2 )
		{
			// flare out the weapon arm to match neutral arm position.
			// breaks the horizontal chop attack animation so we skip it.
			weaponarm->roll = -PI / 32;
		}
	}
	return true;
}

void turnLeftArm(Entity& body, Entity& limb, int part)
{
	Entity* my = &body;
	if ( part != LIMB_HUMANOID_LEFTARM ) { return; }
	if ( my->monsterSpecialState == INCUBUS_STEAL )
	{
		limb.yaw -= MONSTER_WEAPONYAW;
	}
}

// An inner demon lasts five seconds, and no longer than its master.
void fade(Entity& body, Stat* myStats)
{
	Entity* my = &body;
	if ( !strncmp(myStats->name, "inner demon", strlen("inner demon")) )
	{
		Entity* parent = uidToEntity(my->parent);
		if ( !parent )
		{
			myStats->HP = 0;
		}
		else if ( my->ticks > TICKS_PER_SECOND * 5 )
		{
			myStats->HP = 0;
		}
	}
}
}

void incubusMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	Overhaul::Motions::Hooks hooks;
	hooks.root = recover;
	hooks.step = followRightArm;
	hooks.weaponArm = specialAttacks;
	hooks.bentArm = turnLeftArm;
	hooks.stance = fade;
	Overhaul::Motions::humanoid(my, myStats, dist, INCUBUS, hooks);
}

void Entity::incubusChooseWeapon(const Entity* target, double dist)
{
	if ( monsterSpecialState != 0 )
	{
		//Holding a weapon assigned from the special attack. Don't switch weapons.
		if ( monsterSpecialState == INCUBUS_TELEPORT_STEAL && monsterSpecialTimer == 0 )
		{
			// handle steal weapon random teleportation
			incubusTeleportRandom();
			monsterSpecialState = 0;
			serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
			attack(MONSTER_POSE_INCUBUS_TELEPORT, 0, nullptr);
		}
		else if ( monsterSpecialState == INCUBUS_TELEPORT && monsterSpecialTimer == 0 )
		{
			// handle idle teleporting to target
			monsterSpecialState = 0;
			serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
		}
		return;
	}

	Stat *myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	if ( !strncmp(myStats->name, "inner demon", strlen("inner demon")) )
	{
		return;
	}

	int specialRoll = -1;
	int bonusFromHP = 0;

	if ( ticks % 10 == 0 && monsterSpecialState != INCUBUS_TELEPORT_STEAL )
	{
		// teleport to target, higher chance at greater distance or lower HP
		specialRoll = local_rng.rand() % 50;
		if ( specialRoll < (1 + (dist > 80 ? 4 : 0) + (myStats->HP <= myStats->MAXHP * 0.8 ? 4 : 0)) )
		{
			monsterSpecialState = INCUBUS_TELEPORT;
			incubusTeleportToTarget(target);
			return;
		}
	}

	if ( monsterSpecialTimer == 0 && (ticks % 10 == 0) && monsterAttack == 0 )
	{
		Stat* targetStats = target->getStats();
		if ( !targetStats )
		{
			return;
		}

		bool tryCharm = true;
		bool trySteal = true;
		if ( targetStats->getEffectActive(EFF_PACIFY) )
		{
			tryCharm = false;
		}
		if ( !targetStats->weapon )
		{
			trySteal = false;
		}

		if ( trySteal || tryCharm )
		{
			if ( myStats->HP <= myStats->MAXHP * 0.8 )
			{
				bonusFromHP += 1; // +2.5% chance if on low health
			}
			if ( myStats->HP <= myStats->MAXHP * 0.4 )
			{
				bonusFromHP += 1; // +extra 2.5% chance if on lower health
			}

			int requiredRoll = (1 + bonusFromHP + (targetStats->getEffectActive(EFF_CONFUSED) ? 4 : 0)
				+ (targetStats->getEffectActive(EFF_DRUNK) ? 2 : 0)
				+ (targetStats->getEffectActive(EFF_PACIFY) ? 2 : 0)); // +2.5% base, + extra if target is inebriated

			if ( trySteal && tryCharm )
			{
				if ( local_rng.rand() % 8 == 0 )
				{
					trySteal = false; // try charm 12.5% of the time.
				}
				else
				{
					tryCharm = false;
				}
			}

			if ( trySteal )
			{
				// try to steal weapon if target is holding.
				// occurs less often against fellow monsters.
				specialRoll = local_rng.rand() % (40 + 40 * (target->behavior == &actMonster));
			}
			else if ( tryCharm )
			{
				specialRoll = local_rng.rand() % 40;
			}

			if ( trySteal )
			{
				requiredRoll += (myStats->weapon == nullptr ? 3 : 0); // bonus if no weapon held
			}

			if ( specialRoll < requiredRoll ) 
			{
				node_t* node = nullptr;
				if ( trySteal )
				{
					node = itemNodeInInventory(myStats, SPELLBOOK_STEAL_WEAPON, static_cast<Category>(-1));
					if ( node != nullptr )
					{
						swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
						monsterSpecialState = INCUBUS_STEAL;
						serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
						return;
					}
				}
				else if ( tryCharm )
				{
					node = itemNodeInInventory(myStats, SPELLBOOK_CHARM_MONSTER, static_cast<Category>(-1));
					if ( node != nullptr )
					{
						swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
						monsterSpecialState = INCUBUS_CHARM;
						serverUpdateEntitySkill(this, 33); // for clients to keep track of animation
						return;
					}
				}
			}
		}
		
		// try new roll for alternate potion throw special.
		// occurs less often against fellow monsters.
		specialRoll = local_rng.rand() % (30 + 30 * (target->behavior == &actMonster));
		if ( specialRoll < (2 + bonusFromHP) ) // +5% base
		{
			node_t* node = nullptr;
			if ( myStats->getAttribute("special_npc") == "johann" )
			{
				node = itemNodeInInventory(myStats, -1, POTION, true);
			}
			else
			{
				node = itemNodeInInventory(myStats, -1, POTION);
			}
			if ( node != nullptr )
			{
				swapMonsterWeaponWithInventoryItem(this, myStats, node, true, true);
				monsterSpecialState = INCUBUS_CONFUSION;
				return;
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

void Entity::incubusTeleportToTarget(const Entity* target)
{
	Entity* spellTimer = createParticleTimer(this, 40, 593);
	spellTimer->particleTimerEndAction = PARTICLE_EFFECT_INCUBUS_TELEPORT_TARGET; // teleport behavior of timer.
	spellTimer->particleTimerEndSprite = 593; // sprite to use for end of timer function.
	spellTimer->particleTimerCountdownAction = PARTICLE_TIMER_ACTION_SHOOT_PARTICLES;
	spellTimer->particleTimerCountdownSprite = 593;
	if ( target != nullptr )
	{
		spellTimer->particleTimerTarget = static_cast<Sint32>(target->getUID()); // get the target to teleport around.
	}
	spellTimer->particleTimerVariable1 = 3; // distance of teleport in tiles
	if ( multiplayer == SERVER )
	{
		serverSpawnMiscParticles(this, PARTICLE_EFFECT_INCUBUS_TELEPORT_TARGET, 593);
	}
}

void Entity::incubusTeleportRandom()
{
	Entity* spellTimer = createParticleTimer(this, 80, 593);
	spellTimer->particleTimerEndAction = PARTICLE_EFFECT_INCUBUS_TELEPORT_STEAL; // teleport behavior of timer.
	spellTimer->particleTimerEndSprite = 593; // sprite to use for end of timer function.
	spellTimer->particleTimerCountdownAction = PARTICLE_TIMER_ACTION_SHOOT_PARTICLES;
	spellTimer->particleTimerCountdownSprite = 593;
	spellTimer->particleTimerPreDelay = 40;
	if ( multiplayer == SERVER )
	{
		serverSpawnMiscParticles(this, PARTICLE_EFFECT_INCUBUS_TELEPORT_STEAL, 593);
	}
}
