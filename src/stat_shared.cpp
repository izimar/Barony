/*-------------------------------------------------------------------------------

BARONY
File: stat.cpp
Desc: shared functions for the Stat struct within editor.exe and barony.exe

Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
See LICENSE for details.

-------------------------------------------------------------------------------*/


#include "main.hpp"
#include "content/Species.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "items.hpp"
#include "prng.hpp"

// Constructor
Stat::Stat(Sint32 sprite) :
	sneaking(MISC_FLAGS[1]),
	allyItemPickup(MISC_FLAGS[2]),
	allyClass(MISC_FLAGS[3]),
	playerRace(MISC_FLAGS[4]),
	playerPolymorphStorage(MISC_FLAGS[5]),
	playerSummonLVLHP(MISC_FLAGS[6]),
	playerSummonSTRDEXCONINT(MISC_FLAGS[7]),
	playerSummonPERCHR(MISC_FLAGS[8]),
	playerSummon2LVLHP(MISC_FLAGS[9]),
	playerSummon2STRDEXCONINT(MISC_FLAGS[10]),
	playerSummon2PERCHR(MISC_FLAGS[11]),
	monsterIsCharmed(MISC_FLAGS[12]),
	playerShapeshiftStorage(MISC_FLAGS[13]),
	monsterTinkeringStatus(MISC_FLAGS[14]),
	monsterMimicLockedBy(MISC_FLAGS[14]),
	monsterDemonHasBeenExorcised(MISC_FLAGS[15]),
	bleedInflictedBy(MISC_FLAGS[17]),
	burningInflictedBy(MISC_FLAGS[18]),
	monsterNoDropItems(MISC_FLAGS[19]),
	monsterForceAllegiance(MISC_FLAGS[20])
{
	this->type = NOTHING;
	strcpy(this->name, "");
	strcpy(this->obituary, Language::get(1500));
	this->defending = false;
	this->poisonKiller = 0;
	this->burningInflictedBy = 0;
	this->bleedInflictedBy = 0;
	this->killer = KilledBy::UNKNOWN;
	this->killer_monster = NOTHING;
	this->killer_uid = 0;
	this->killer_item = WOODEN_SHIELD;
	this->killer_name = "";
	this->sex = static_cast<sex_t>(local_rng.rand() % 2);
	this->stat_appearance = 0;
	this->HP = 10;
	this->MAXHP = 10;
	this->OLDHP = this->HP;
	this->MP = 10;
	this->MAXMP = 10;
	this->STR = 0;
	this->DEX = 0;
	this->CON = 0;
	this->INT = 0;
	this->PER = 0;
	this->CHR = 0;
	this->EXP = 0;
	this->LVL = 1;
	this->GOLD = 0;
	this->HUNGER = 800;

	//random variables to add to base
	this->RANDOM_LVL = 0;
	this->RANDOM_GOLD = 0;
	this->RANDOM_STR = 0;
	this->RANDOM_DEX = 0;
	this->RANDOM_CON = 0;
	this->RANDOM_INT = 0;
	this->RANDOM_PER = 0;
	this->RANDOM_CHR = 0;
	this->RANDOM_MAXHP = 0;
	this->RANDOM_HP = 0;
	this->RANDOM_MAXMP = 0;
	this->RANDOM_MP = 0;
	int c;
	for ( c = 0; c < std::max<int>(NUMPROFICIENCIES, NUMEFFECTS); c++ )
	{
		if ( c < NUMPROFICIENCIES )
		{
			this->PROFICIENCIES[c] = 0;
		}
		if ( c < NUMEFFECTS )
		{
			this->EFFECTS[c] = 0;
		}
		if ( c < NUMEFFECTS )
		{
			this->EFFECTS_TIMERS[c] = 0;
			this->EFFECTS_ACCRETION_TIME[c] = 0;
		}
	}

	for ( c = 0; c < ITEM_SLOT_NUM; c = c + ITEM_SLOT_NUMPROPERTIES )
	{
		this->EDITOR_ITEMS[c] = 0;
		this->EDITOR_ITEMS[c + 1] = 0;
		this->EDITOR_ITEMS[c + 2] = 10;
		this->EDITOR_ITEMS[c + 3] = 1;
		this->EDITOR_ITEMS[c + 4] = 1;
		this->EDITOR_ITEMS[c + 5] = 100;
		this->EDITOR_ITEMS[c + 6] = 0;
	}
	for ( c = 0; c < 32; c++ )
	{
		this->MISC_FLAGS[c] = 0;
	}

	for ( c = 0; c < NUMSTATS; c++ )
	{
		this->PLAYER_LVL_STAT_BONUS[c] = -1;
	}

	for ( c = 0; c < NUMSTATS * 2; c++ )
	{
		this->PLAYER_LVL_STAT_TIMER[c] = 0;
	}

	this->leader_uid = 0;
	this->FOLLOWERS.first = NULL;
	this->FOLLOWERS.last = NULL;
	this->inventory.first = NULL;
	this->inventory.last = NULL;
	this->void_chest_inventory.first = NULL;
	this->void_chest_inventory.last = NULL;
	this->helmet = NULL;
	this->breastplate = NULL;
	this->gloves = NULL;
	this->shoes = NULL;
	this->shield = NULL;
	this->weapon = NULL;
	this->cloak = NULL;
	this->amulet = NULL;
	this->ring = NULL;
	this->mask = NULL;
#if defined(USE_FMOD) || defined(USE_OPENAL)
	this->monster_sound = nullptr;
#endif
	this->monster_idlevar = 1;
	this->magic_effects.first = NULL;
	this->magic_effects.last = NULL;

	if ( multiplayer != CLIENT )
	{
		setDefaultMonsterStats(this, (int)sprite);
	}
}

// The numbers are in definitions/species/.
void setDefaultMonsterStats(Stat* stats, int sprite)
{
	Overhaul::applySpecies(*stats, sprite);
}

bool isMonsterStatsDefault(Stat& myStats)
{
	Stat baseStats(myStats.type + 1000);
	if ( baseStats.HP == myStats.HP
		&& baseStats.MP == myStats.MP
		&& baseStats.RANDOM_HP == myStats.RANDOM_HP
		&& baseStats.RANDOM_MP == myStats.RANDOM_MP
		&& baseStats.MAXHP == myStats.MAXHP
		&& baseStats.MAXMP == myStats.MAXMP
		&& baseStats.RANDOM_MAXHP == myStats.RANDOM_MAXHP
		&& baseStats.RANDOM_MAXMP == myStats.RANDOM_MAXMP
		&& baseStats.STR == myStats.STR
		&& baseStats.DEX == myStats.DEX
		&& baseStats.CON == myStats.CON
		&& baseStats.INT == myStats.INT
		&& (baseStats.PER == myStats.PER || (baseStats.PER == -3 && myStats.type == HUMAN)) // increased human PER from -3 to 0.
		&& baseStats.CHR == myStats.CHR
		&& baseStats.LVL == myStats.LVL
		&& baseStats.RANDOM_LVL == myStats.RANDOM_LVL
		&& baseStats.RANDOM_STR == myStats.RANDOM_STR
		&& baseStats.RANDOM_DEX == myStats.RANDOM_DEX
		&& baseStats.RANDOM_CON == myStats.RANDOM_CON
		&& baseStats.RANDOM_INT == myStats.RANDOM_INT
		&& baseStats.RANDOM_PER == myStats.RANDOM_PER
		&& baseStats.RANDOM_CHR == myStats.RANDOM_CHR )
	{
		for ( int i = 0; i < 112; ++i )
		{
			if ( baseStats.EDITOR_ITEMS[i] != myStats.EDITOR_ITEMS[i] )
			{
				return false;
			}
		}
		return true;
	}

	return false;
}

void Stat::setAttribute(std::string key, std::string value)
{
	attributes[key] = value;
}