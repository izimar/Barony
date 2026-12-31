/*-------------------------------------------------------------------------------

	BARONY
	File: monster_automaton.cpp
	Desc: implements all of the automaton monster's code

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "content/Species.hpp"
#include "content/GameScripts.hpp"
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
#include "shops.hpp"

void initAutomaton(Entity* my, Stat* myStats)
{
	node_t* node;

	my->flags[BURNABLE] = false;
	my->initMonster(467); //Sprite 467 = Automaton head model
	my->z = -.5;

	if ( multiplayer != CLIENT )
	{
		Overhaul::applySounds(*my, myStats, AUTOMATON);
	}
	if ( multiplayer != CLIENT && !MONSTER_INIT )
	{
		auto& rng = my->entity_rng ? *my->entity_rng : local_rng;

		if ( myStats != NULL )
		{
	        if (myStats->sex == FEMALE)
	        {
	            my->sprite = Overhaul::femaleModel(AUTOMATON);
	        }
			if ( my->monsterStoreType == 1 )
			{
				strcpy(myStats->name, "damaged automaton");
			}
			if ( !myStats->leader_uid )
			{
				myStats->leader_uid = 0;
			}
			bool lesserMonster = false;
			bool greaterMonster = false;
			if ( !strncmp(myStats->name, "damaged automaton", strlen("damaged automaton")) )
			{
				lesserMonster = true;
				myStats->HP = 80;
				myStats->MAXHP = 115;
				myStats->RANDOM_MAXHP = 0;
				myStats->RANDOM_HP = 30;
				myStats->OLDHP = myStats->HP;
				myStats->STR = 13;
				myStats->DEX = 4;
				myStats->CON = 8;
				myStats->INT = -1;
				myStats->PER = 10;
				myStats->CHR = -3;
				myStats->EXP = 0;
				myStats->LVL = 16;
			}
			else if ( !strncmp(myStats->name, "corrupted automaton", strlen("corrupted automaton")) )
			{
				greaterMonster = true;
				myStats->HP = 200;
				myStats->MAXHP = 200;
				myStats->RANDOM_MAXHP = 0;
				myStats->RANDOM_HP = 0;
				myStats->STR = 35;
				myStats->DEX = 13;
				myStats->CON = 10;
				myStats->INT = 10;
				myStats->PER = 25;
				myStats->CHR = -3;
				myStats->LVL = 30;
				for ( int c = 1; c < MAXPLAYERS; ++c )
				{
					if ( !client_disconnected[c] )
					{
						myStats->MAXHP += 50;
						myStats->HP = myStats->MAXHP;
						myStats->CON += 2;
					}
				}
				myStats->OLDHP = myStats->HP;
				myStats->EDITOR_ITEMS[ITEM_SLOT_WEAPON] = 1;
				myStats->EDITOR_ITEMS[ITEM_SLOT_SHIELD] = 1;
				myStats->EDITOR_ITEMS[ITEM_SLOT_ARMOR] = 1;
				myStats->EDITOR_ITEMS[ITEM_SLOT_BOOTS] = 1;
				myStats->EDITOR_ITEMS[ITEM_SLOT_CLOAK] = 1;
			}
			// apply random stat increases if set in stat_shared.cpp or editor
			setRandomMonsterStats(myStats, rng);

			// generate 6 items max, less if there are any forced items from boss variants
			int customItemsToGenerate = ITEM_CUSTOM_SLOT_LIMIT;

			// boss variants
			//if ( rng.rand() % 50 || my->flags[USERFLAG2] )
			//{
			//	if ( strncmp(map.name, "Underworld", 10) )
			//	{
			//		switch ( rng.rand() % 10 )
			//		{
			//			case 0:
			//			case 1:
			//				//myStats->weapon = newItem(BRONZE_AXE, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, NULL);
			//				break;
			//			case 2:
			//			case 3:
			//				//myStats->weapon = newItem(BRONZE_SWORD, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, NULL);
			//				break;
			//			case 4:
			//			case 5:
			//				//myStats->weapon = newItem(IRON_SPEAR, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, NULL);
			//				break;
			//			case 6:
			//			case 7:
			//				//myStats->weapon = newItem(IRON_AXE, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, NULL);
			//				break;
			//			case 8:
			//			case 9:
			//				//myStats->weapon = newItem(IRON_SWORD, WORN, -1 + rng.rand() % 2, 1, rng.rand(), false, NULL);
			//				break;
			//		}
			//	}
			//}
			//else
			//{
			//	myStats->HP = 100;
			//	myStats->MAXHP = 100;
			//	strcpy(myStats->name, "Funny Bones");
			//	myStats->weapon = newItem(ARTIFACT_AXE, EXCELLENT, 1, 1, rng.rand(), true, NULL);
			//	myStats->cloak = newItem(CLOAK_PROTECTION, WORN, 0, 1, 2, true, NULL);
			//}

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

			// The rolled gear and drops are in lua/builtin/spawn_automaton.lua.
			Overhaul::GameScripts::monsterSpawn(*my, *myStats, defaultItems, { { "greaterMonster", greaterMonster } });
		}
	}

	// torso
	// Which limbs, and their stock models, are in definitions/bodies/automaton.json.
	Overhaul::Bodies::create(*my, myStats, AUTOMATON, actAutomatonLimb);

	if ( multiplayer == CLIENT || MONSTER_INIT )
	{
		return;
	}
}

void actAutomatonLimb(Entity* my)
{
	my->actMonsterLimb(true);
}

void automatonDie(Entity* my)
{
	// What it leaves behind is "death" in definitions/species/automaton.json.
	Overhaul::die(*my, AUTOMATON);
}

namespace
{
using Overhaul::Motions::Step;

bool breakingDown(Entity& body)
{
	return body.monsterSpecialState == AUTOMATON_MALFUNCTION_START || body.monsterSpecialState == AUTOMATON_MALFUNCTION_RUN;
}

// Badly hurt, it may start to break down, or else be confused for a moment.
void automatonHurt(Entity& body, Stat* myStats)
{
	Entity* my = &body;
	if ( myStats->getEffectActive(EFF_ASLEEP) ) { return; }
	if ( !(myStats->amulet && myStats->amulet->type == AMULET_LIFESAVING && myStats->amulet->beatitude >= 0) )
	{
		if ( (myStats->HP < 25 && !myStats->getEffectActive(EFF_CONFUSED))
			|| (myStats->HP < 50 && !strncmp(myStats->name, "corrupted automaton", strlen("corrupted automaton")))
			)
		{
			// threshold for boom boom
			if ( local_rng.rand() % 4 > 0 ) // 3/4
			{
				my->monsterSpecialState = AUTOMATON_MALFUNCTION_START;
				my->monsterSpecialTimer = MONSTER_SPECIAL_COOLDOWN_AUTOMATON_MALFUNCTION;
				serverUpdateEntitySkill(my, 33);

				myStats->setEffectActive(EFF_PARALYZED, 1);
				myStats->EFFECTS_TIMERS[EFF_PARALYZED] = -1;
			}
			else
			{
				if ( strncmp(myStats->name, "corrupted automaton", strlen("corrupted automaton")) )
				{
					my->setEffect(EFF_CONFUSED, Uint8(MAXPLAYERS + 1), -1, true, true, true, true);
				}
				myStats->setEffectActive(EFF_PARALYZED, 1);
				myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 25;
				playSoundEntity(my, 263, 128);
				spawnMagicEffectParticles(my->x, my->y, my->z, 170);
			}
		}
	}
}

void automatonBreakDown(Entity& body, Stat* myStats)
{
	Entity* my = &body;
	if ( my->monsterSpecialState == AUTOMATON_MALFUNCTION_START || my->monsterSpecialState == AUTOMATON_MALFUNCTION_RUN )
	{
		if ( my->monsterSpecialState == AUTOMATON_MALFUNCTION_START )
		{
			my->monsterSpecialState = AUTOMATON_MALFUNCTION_RUN;
			createParticleExplosionCharge(my, 174, 100, 0.1);

			if ( multiplayer != CLIENT && my->monsterCanTradeWith(-1) )
			{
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
			}
		}
		if ( multiplayer != CLIENT )
		{
			if ( my->monsterSpecialTimer <= 0 )
			{
				my->attack(MONSTER_POSE_AUTOMATON_MALFUNCTION, 0, my);
				spawnExplosion(my->x, my->y, my->z);
				my->setHP(0);
			}
		}
	}

	if ( ticks % (2 * TICKS_PER_SECOND) == 0 && local_rng.rand() % 5 > 0 )
	{
		playSoundEntityLocal(my, 259, 16);
	}
}

// The timer to the explosion, run once a tick.
void automatonTimer(Entity& body, Stat*, int bodypart)
{
	Entity* my = &body;
	if ( multiplayer != CLIENT )
	{
		if ( bodypart == 0 && my->monsterSpecialState == AUTOMATON_MALFUNCTION_RUN  )
		{
			--my->monsterSpecialTimer;
			if ( my->monsterSpecialTimer == 100 )
			{
				playSoundEntity(my, 321, 128);
			}
			if ( my->monsterSpecialTimer < 80 )
			{
				my->z += 0.02;
				limbAnimateToLimit(my, ANIMATE_PITCH, 0.1, 0.7, true, 0.1);
			}
			else
			{
				limbAnimateToLimit(my, ANIMATE_PITCH, 0.01, PI / 5, false, 0.0);
			}
		}
	}
}

// Its legs stay planted while it breaks down.
void automatonPlanted(Entity& body, Entity& limb, int part)
{
	if ( breakingDown(body) && (part == LIMB_HUMANOID_RIGHTLEG || part == LIMB_HUMANOID_LEFTLEG) )
	{
		limb.z = -.5;
	}
}

// Recycling's wave of the hands, else the usual attacks.
bool automatonArm(Entity& body, Stat* myStats, Entity& arm)
{
	Entity* my = &body;
	Entity* weaponarm = &arm;
	if ( my->monsterAttack != MONSTER_POSE_SPECIAL_WINDUP1 )
	{
		my->handleWeaponArmAttack(&arm);
		return true;
	}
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

	// magic wiggle hands
	if ( my->monsterAttackTime == 0 )
	{
		// init rotations
		my->monsterArmbended = 0;
		my->monsterWeaponYaw = 0;
		weaponarm->roll = 0;
		weaponarm->pitch = 0;
		weaponarm->yaw = my->yaw;
		weaponarm->skill[1] = 0;
		// casting particles
		createParticleDot(my);
		// play casting sound
		playSoundEntityLocal(my, 170, 32);
		if ( multiplayer != CLIENT )
		{
			myStats->setEffectActive(EFF_PARALYZED, 1);
			myStats->EFFECTS_TIMERS[EFF_PARALYZED] = 30;
		}
	}

	double animationYawSetpoint = 0.f;
	double animationYawEndpoint = 0.f;
	double armSwingRate = 0.f;
	double animationPitchSetpoint = 0.f;
	double animationPitchEndpoint = 0.f;

	switch ( my->monsterSpellAnimation )
	{
		case MONSTER_SPELLCAST_HUMANOID:
			animationYawSetpoint = normaliseAngle2PI(my->yaw + 1 * PI / 8);
			animationYawEndpoint = normaliseAngle2PI(my->yaw - 1 * PI / 8);
			animationPitchSetpoint = 1 * PI / 8;
			animationPitchEndpoint = 15 * PI / 8;
			armSwingRate = 0.15;
			break;
		default:
			break;
	}

	if ( weaponarm->skill[1] == 0 )
	{
		if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, armSwingRate, animationPitchSetpoint, false, 0.0) )
		{
			if ( limbAnimateToLimit(weaponarm, ANIMATE_YAW, armSwingRate, animationYawSetpoint, false, 0.0) )
			{
				weaponarm->skill[1] = 1;
			}
		}
	}
	else
	{
		if ( limbAnimateToLimit(weaponarm, ANIMATE_PITCH, -armSwingRate, animationPitchEndpoint, false, 0.0) )
		{
			if ( limbAnimateToLimit(weaponarm, ANIMATE_YAW, -armSwingRate, animationYawEndpoint, false, 0.0) )
			{
				weaponarm->skill[1] = 0;
			}
		}
	}

	if ( my->monsterAttackTime >= 3 * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0) )
	{
		weaponarm->skill[0] = rightbody->skill[0];
		weaponarm->pitch = rightbody->pitch;
		my->monsterArmbended = 0;
		my->monsterAttack = 0;
		if ( multiplayer != CLIENT )
		{
			spawnMagicEffectParticles(my->x, my->y, my->z / 2, 174);
			my->monsterSpecialState = AUTOMATON_RECYCLE_ANIMATION_COMPLETE;
		}
	}
	return true;
}

Step automatonRightArm(Entity& body, Entity& limb, int part)
{
	if ( part == LIMB_HUMANOID_LEFTLEG || body.monsterSpecialState != AUTOMATON_MALFUNCTION_RUN ) { return Step::WALK; }
	limbAnimateToLimit(&limb, ANIMATE_PITCH, -0.1, 13 * PI / 8, true, 0.1);
	return Step::SKIP;
}

Step automatonStep(Entity& body, Entity& limb, int part)
{
	return part == LIMB_HUMANOID_LEFTARM ? automatonRightArm(body, limb, part) : Step::WALK;
}
}

void automatonMoveBodyparts(Entity* my, Stat* myStats, double dist)
{
	// The walk, stance and dressing are "motion" in definitions/bodies/automaton.json.
	Overhaul::Motions::Hooks hooks;
	hooks.frozen = breakingDown;
	hooks.beforeLift = automatonHurt;
	hooks.before = automatonBreakDown;
	hooks.root = automatonTimer;
	hooks.placed = automatonPlanted;
	hooks.weaponArm = automatonArm;
	hooks.sideStep = automatonRightArm;
	hooks.step = automatonStep;
	Overhaul::Motions::humanoid(my, myStats, dist, AUTOMATON, hooks);
}

void Entity::automatonRecycleItem()
{
	Stat* myStats = getStats();
	if ( !myStats )
	{
		return;
	}

	if ( monsterCanTradeWith(-1) )
	{
		return;
	}

	if ( this->monsterSpecialTimer > 0 && !(this->monsterSpecialState == AUTOMATON_RECYCLE_ANIMATION_COMPLETE) )
	{
		// if we're on cooldown, skip checking
		// also we need the callback from my->attack() to set monsterSpecialState = AUTOMATON_RECYCLE_ANIMATION_COMPLETE once the animation completes.
		return;
	}

	node_t* node = nullptr;
	node_t* nextnode = nullptr;
	int numItemsHeld = list_Size(&myStats->inventory);
	//messagePlayer(0, "Numitems: %d", numItemsHeld);
	if ( numItemsHeld < 2 )
	{
		return;
	}

	if ( this->monsterSpecialTimer == 0 && this->monsterSpecialState == AUTOMATON_RECYCLE_ANIMATION_WAITING )
	{
		// put the skill on cooldown.
		this->monsterSpecialTimer = MONSTER_SPECIAL_COOLDOWN_AUTOMATON_RECYCLE;
	}

	int i = 0;
	int itemIndex = 0;
	int chances[10]; // max 10 items
	for ( int i = 0; i < 10; ++i )
	{
		chances[i] = -1;
	}
	int matches = 0;

	// search for valid recyclable items, set chance for valid index.
	for ( node = myStats->inventory.first; node != nullptr; node = nextnode )
	{
		if ( matches >= 10 )
		{
			break;
		}
		nextnode = node->next;
		Item* item = (Item*)node->element;
		if ( item != nullptr )
		{
			if ( (itemCategory(item) == WEAPON || itemCategory(item) == THROWN || itemCategory(item) == ARMOR)
				&& item->status > BROKEN )
			{
				chances[matches] = itemIndex;
				++matches;
			}
		}
		++itemIndex;
	}

	//messagePlayer(0, "Found %d items", matches);

	if ( matches < 2 ) // not enough valid items found.
	{
		this->monsterSpecialTimer = 250; // reset cooldown to 5 seconds to check again quicker.
		return;
	}
	
	if ( this->monsterSpecialState == AUTOMATON_RECYCLE_ANIMATION_WAITING )
	{
		// this is the first run of the check, we'll execute the casting animation and wait for this to be set to 1 when it ends.
		this->attack(MONSTER_POSE_SPECIAL_WINDUP1, 0, nullptr);
		return;
	}

	this->monsterSpecialState = AUTOMATON_RECYCLE_ANIMATION_WAITING; // reset my special state after the previous lines.
	int pickItem1 = local_rng.rand() % matches; // pick random valid item index in inventory
	int pickItem2 = local_rng.rand() % matches;
	while ( pickItem2 == pickItem1 )
	{
		pickItem2 = local_rng.rand() % matches; // make sure index 2 is unique
	}

	itemIndex = 0;
	Item* item1 = nullptr;
	Item* item2 = nullptr;

	// search again for the 2 indexes, store the items and nodes.
	for ( node = myStats->inventory.first; node != nullptr; node = nextnode )
	{
		nextnode = node->next;
		if ( chances[pickItem1] == itemIndex )
		{
			item1 = (Item*)node->element;
		}
		else if ( chances[pickItem2] == itemIndex )
		{
			item2 = (Item*)node->element;
		}
		++itemIndex;
	}

	if ( item1 == nullptr || item2 == nullptr )
	{
		return;
	}

	//messagePlayer(0, "made it past");

	int maxGoldValue = ((item1->getGoldValue() + item2->getGoldValue()) * 2) / 3;
	if ( local_rng.rand() % 2 == 0 )
	{
		maxGoldValue = ((item1->getGoldValue() + item2->getGoldValue()) * 1) / 2;
	}
	int minGoldValue = ((item1->getGoldValue() + item2->getGoldValue()) * 1) / 3;
	ItemType type;
	// generate a weapon/armor piece and add it into the inventory.
	switch ( local_rng.rand() % 10 )
	{
		case 0:
		case 1:
		case 2:
			type = itemTypeWithinGoldValue(WEAPON, minGoldValue, maxGoldValue, local_rng);
			if ( type == GEM_ROCK )
			{
				// fall through, try again with next category
			}
			else
			{
				break;
			}
		case 3:
		case 4:
		case 5:
		case 6:
		case 7:
		case 8:
			type = itemTypeWithinGoldValue(ARMOR, minGoldValue, maxGoldValue, local_rng);
			if ( type == GEM_ROCK )
			{
				// fall through, try again with next category
			}
			else
			{
				break;
			}
		case 9:
			type = itemTypeWithinGoldValue(THROWN, minGoldValue, maxGoldValue, local_rng);
			break;
		default:
			break;
	}

	if ( type != GEM_ROCK ) // found an item in category
	{
		Item* item = nullptr;
		Item* degraded = nullptr;
		// recycle item1 or item2, reduce durability.
		if ( local_rng.rand() % 2 == 0 )
		{
			item = newItem(type, item1->status, item1->beatitude, 1, local_rng.rand(), item1->identified, &myStats->inventory);
			item1->status = static_cast<Status>(std::max(0, item1->status - 2));
			degraded = item1;
		}
		else
		{
			item = newItem(type, item2->status, item2->beatitude, 1, local_rng.rand(), item2->identified, &myStats->inventory);
			item2->status = static_cast<Status>(std::max(0, item2->status - 2));
			degraded = item2;
		}
		// drop newly created item. To pickup if possible or leave behind if overburdened.
		dropItemMonster(item, this, myStats);
		//messagePlayer(0, "Generated %d!", type);
		if ( myStats->leader_uid != 0 )
		{
			for ( int c = 0; c < MAXPLAYERS; ++c )
			{
				if ( players[c] && players[c]->entity )
				{
					Uint32 playerUid = players[c]->entity->getUID();
					if ( playerUid == myStats->leader_uid
						&& (item1->ownerUid == playerUid || item2->ownerUid == playerUid) )
					{
						steamAchievementClient(c, "BARONY_ACH_RECYCLER");
						break;
					}
				}
			}
		}
		//messagePlayer(0, "%d, %d", item1->ownerUid, item2->ownerUid);
		if ( degraded && degraded->status == BROKEN && local_rng.rand() % 2 == 0 )
		{
			// chance to clear the slot for more items
			list_RemoveNode(degraded->node);
		}
	}

	return;
}
