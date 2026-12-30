#pragma once
class Entity;
class Stat;
class BaronyRNG;

// The stock species' starting numbers: definitions/species/*.json, compiled in. A content
// package replaces a species' whole record with a definitions/species file of the same ID.
namespace Overhaul
{
// Keys a record may set, shared by the loader's validation and the code that applies them.
constexpr const char* speciesStatNames[] = { "hp", "maxhp", "oldhp", "mp", "maxmp", "str", "dex",
	"con", "int", "per", "chr", "exp", "lvl", "gold", "hunger", "random_str", "random_dex",
	"random_con", "random_int", "random_per", "random_chr", "random_lvl", "random_gold",
	"random_hp", "random_maxhp", "random_mp", "random_maxmp" };
// By PRO_ number.
constexpr const char* speciesSkillNames[] = { "lockpicking", "stealth", "trading", "appraisal",
	"thaumaturgy", "leadership", "mysticism", "sorcery", "ranged", "sword", "mace", "axe",
	"polearm", "shield", "unarmed", "alchemy" };
// Map editor item slots, in the order of the ITEM_SLOT_ offsets.
constexpr const char* speciesSlotNames[] = { "helm", "weapon", "shield", "armor", "boots", "ring",
	"amulet", "cloak", "mask", "gloves", "inv_1", "inv_2", "inv_3", "inv_4", "inv_5", "inv_6" };

constexpr const char* speciesBloodNames[] = { "none", "red", "green", "slime", "shadow", "bone" };
constexpr const char* speciesDamageNames[] = { "sword", "mace", "axe", "polearm", "ranged", "magic",
	"unarmed" };

// sprite is an editor sprite number, or 1000 plus a species number.
void applySpecies(Stat& stats, int sprite);

// Fills gibtype, damagetables and sightranges. Call again when the content package changes.
void loadSpeciesTables();

// Sets a monster's spotting and idle sounds. variant names an object in the record's "sounds"
// whose members override the others.
void applySounds(Entity& monster, Stat* stats, int type, const char* variant = nullptr);

// A species' name (which 0), plural (1) or injury word (2) from the record's "names": the literal
// text if it gives any, else the language line. False when the record has none.
bool speciesWord(int type, int which, bool arachnophobia, const char*& text, int& line);

// The record's "sleep": whether a new monster rolls to start asleep (one in "one_in"; no roll
// without one), and for how many ticks.
bool rollsAsleep(BaronyRNG& rng, int type);
int sleepTurns(BaronyRNG& rng, int type);

// What killing a species is worth, from the record's "xp", and who gets none.
struct XpRules
{
	int kill = 10, extra = 0; // kill, plus a roll below extra
	bool noKillXp = false;     // killing it gives nothing
	bool noFollowerXp = false; // as a follower it shares in nothing
	bool noVictorXp = false;   // its own kills earn it nothing
};
const XpRules& xpRules(int type);

// A tinkering bot's stats at one rank (0 decrepit to 3 excellent), from the record's "ranks".
// -1 leaves the stat alone.
struct RankStats
{
	int level = -1, hp = -1, con = -1, per = -1;
};
const RankStats& rankStats(int type, int rank);

// Gibs, blood and sound from the record's "death", then removes the monster.
void die(Entity& monster, int type);
}
