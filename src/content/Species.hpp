#pragma once

#include <string>
#include <vector>
#include "AttackData.hpp"
class Entity;
class Stat;
class BaronyRNG;

// The stock species' starting numbers: definitions/species/*.json, compiled in. A content
// package replaces a species' whole record with a definitions/species file of the same ID.
class Item;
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

// A species' name (which 0), plural (1), injury word (2) or the death message for those it kills
// (3) from the record's "names": the literal text if it gives any, else the language line. False
// when the record has none.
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
XpRules xpRules(const Stat& stat); // its variant's, else its species'

// A tinkering bot's stats at one rank (0 decrepit to 3 excellent), from the record's "ranks".
// -1 leaves the stat alone.
struct RankStats
{
	int level = -1, hp = -1, con = -1, per = -1;
};
const RankStats& rankStats(int type, int rank);

// The EFF_ constants in stat.hpp, in order, as records name them.
constexpr const char* speciesEffectNames[] = {
	"asleep", "poisoned", "stunned", "confused", "drunk", "invisible", "blind", "greasy", "messy", "fast",
	"paralyzed", "levitating", "telepath", "vomiting", "bleeding", "slow", "magicresist", "magicreflect",
	"vampiricaura", "shrine_red_buff", "shrine_green_buff", "shrine_blue_buff", "hp_regen", "mp_regen",
	"pacify", "polymorph", "knockback", "withdrawal", "potion_str", "shapeshift", "webbed", "fear",
	"magicamplify", "disoriented", "shadow_tagged", "trolls_blood", "flutter", "dash", "distracted_cooldown",
	"mimic_locked", "rooted", "nausea_protection", "con_bonus", "pwr", "agility", "rally", "marigold",
	"ensemble_flute", "ensemble_lyre", "ensemble_drum", "ensemble_lute", "ensemble_horn", "lift",
	"guard_spirit", "guard_body", "divine_guard", "nimbleness", "greater_might", "counsel", "sturdiness",
	"bless_food", "pinpoint", "penance", "sacred_path", "detect_enemy", "blood_ward", "true_blood",
	"divine_zeal", "maximise", "minimise", "weakness", "incoherence", "overcharge", "envenom_weapon",
	"magic_grease", "command", "mimic_void", "curse_flesh", "numbing_bolt", "delay_pain", "seek_creature",
	"taboo", "courage", "cowardice", "spores", "abundance", "greater_abundance", "preserve", "mist_form",
	"force_shield", "lighten_load", "attract_items", "return_item", "demesne_door", "reflector_shield", "dizzy",
	"spin", "critical_spell", "magic_well", "static", "absorb_magic", "flame_cloak", "dusted",
	"noise_visibility", "ration_spicy", "ration_sour", "ration_bitter", "ration_hearty", "ration_herbal",
	"ration_sweet", "growth", "thorns", "bladevines", "bastion_mushroom", "bastion_roots", "foci_light_peace",
	"foci_light_justice", "foci_light_providence", "foci_light_purity", "foci_light_sanctuary", "stasis",
	"hp_mp_regen", "disrupted", "frost", "magicians_armor", "project_spirit", "defy_flesh", "pinpoint_damage",
	"salamander_heart", "divine_fire", "healing_word", "holy_fire", "sigil", "sanctuary", "ducked"
};
// The record's "immune", "smite_weak" and "boss".
bool immuneTo(int type, int effect);
bool smiteWeak(int type);
bool isBoss(int type);

// The same for one monster, whose variant may say otherwise.
bool immuneTo(const Stat& stat, int effect);
bool smiteWeak(const Stat& stat);
bool isBoss(const Stat& stat);
double damageTaken(const Stat& stat, int damageType);
double sightRange(const Stat& stat);

// The species a map editor sprite stands for, from the built-in records' "sprites"; 0 if none.
int editorMonster(int sprite);

// The head model of a female, from the record's "female_model"; 0 if it has none.
int femaleModel(int type);
// The head a player of this race wears: "player_head" in the species record.
struct PlayerHead
{
	std::vector<int> male, female; // by appearance; a number past the end takes the first
	int filtered = 0;              // under the arachnophobia filter
	struct Frame { int below = 0, model = 0; };
	std::vector<Frame> frames;     // while the attack frame is not zero
	struct While { int effect = 0; std::vector<int> strengths; int male = 0, female = 0; };
	std::vector<While> during;     // while an effect has one of these strengths
	std::vector<int> also;         // further models that count as a player's head
};
const PlayerHead& playerHead(int type);
bool playerHeadModel(int sprite);

// The record's "water_walking" and "lava_walking": true, or the skins of the head models that do.
bool walksOnWater(int type, int sprite);
bool walksOnLava(int type, int sprite);

// The record's "collision" names, in the order of speciesCollisionNames: what the species'
// creatures pass over or through. Read on the host and on clients.
enum class Collides { OverPits, ThroughCreatures, ThroughColliders, OverFurniture, MissilesPass, NoGround,
	SightPasses, ThroughEveryone };
constexpr const char* speciesCollisionNames[] = { "over_pits", "through_creatures", "through_colliders",
	"over_furniture", "missiles_pass", "no_ground", "sight_passes", "through_everyone" };
bool collides(int type, Collides what);

// The record's "ally_gear": what a player's follower of the species wears.
struct AllyGear
{
	bool hats = true, helms = true, gloves = false, breastplates = true;
	bool hoods = false;        // takes a hood it is told to, though it wears no other hat
	bool rangedThrows = false; // a ranged ally uses thrown weapons
	std::vector<std::string> rangedPotions; // and these potions
	bool rangedDrinks(int itemType) const;
};
const AllyGear& allyGear(int type);

// The record's "traits" names, in the order of speciesTraitNames: how the species is treated
// by what hits it.
enum class Trait { IgnoresHitAlerts, HuntingPrey, SmallTarget, NoFlanking };
constexpr const char* speciesTraitNames[] = { "ignores_hit_alerts", "hunting_prey", "small_target", "no_flanking" };
bool hasTrait(int type, Trait trait);

// The record's "walks_through": species whose creatures a player of this one walks through.
// Those in "walks_through_unallied" only when the two species are not allies.
bool walksThrough(int type, int other, bool allied);

// The record's "inventory_drop_one_in": each carried item is left behind only one time in this many.
// 0 when every item is.
int inventoryDropOneIn(int type);

// The record's "spell_immune" names, in the order of speciesSpellNames.
enum class SpellImmunity { StealWeapon, Polymorph, DemonIllusion, Disarm, DemonTaunt };
constexpr const char* speciesSpellNames[] = { "steal_weapon", "polymorph", "demon_illusion", "disarm", "demon_taunt" };
bool spellImmune(int type, SpellImmunity spell);
bool spellImmune(const Stat& stat, SpellImmunity spell);
int charmDifficulty(int type);  // "charm_difficulty"; 666 never
int charmDifficulty(const Stat& stat);
bool polymorphsInto(int type);  // unless "polymorph_into" is false
bool equipsItems(int type);     // unless "equips_items" is false: what polymorph hands gear between

// The record's "never_hostile", "hostile_to_players" and "calmed_by_masks" (item names).
bool neverHostile(int type);
bool hostileToPlayers(int type);
bool calmedByMask(int type, int mask);
// Its "player_race": how a player of this species stands with another monster. The last argument
// is what stands where the record says nothing.
bool raceIsEnemy(int race, int other, bool bySwornTable);
bool raceIsFriend(int race, int other, bool otherwise);

// The record's "wields" (categories "weapon", "armor", "magicstaff", "thrown", "quiver", "shield",
// or item names), "wears_no" (armor "hat", "helm" or "shield"), "wields_any_class",
// "wants_wielded_items" and "wants_class_items".
bool wieldsItems(int type);
bool wields(int type, const Item& item);
bool wieldsAnyClass(int type);
bool wantsClassItems(int type);
bool wantsWieldedItems(int type);

// The record's "weapon_switching": the monster takes a melee weapon up close and, with "ranged", a
// ranged one away from its target. "keeps_spellbook" leaves a held spellbook be, "stows" names an
// item put away when there is no melee weapon, "unless_named" the start of names it does not apply to.
struct WeaponSwitching
{
	bool switches = false, ranged = false, keepsSpellbook = false;
	std::string stows, unlessNamed;
};
const WeaponSwitching& weaponSwitching(int type);

// The record's "attack_poses"; see AttackData.hpp.
const std::vector<Attacks::Rule>& attackPoses(int type);

// The record's "shooting": how close the monster must be to fire. "distance" replaces what the weapon
// would give, "variants" (by monster_d_type) apply armed or not, "strafing_distance" while strafing.
struct Shooting
{
	int distance = 0; // 0: by weapon; -1: as far as it sees
	struct Variant { std::string name; int distance = 0, strafing = 0; };
	std::vector<Variant> variants;
};
const Shooting& shooting(int type);

// The record's "windup_dex": extra dexterity to move by during melee windup 1, 2 or 3.
int windupDex(int type, int windup);

// The record's "tactics": how a monster closes, keeps its distance and flees.
struct Tactics
{
	enum Retreat { RetreatWhenHurt, AlwaysRetreat, NeverRetreat };
	enum BackAway { BacksAway, NeverBacksAway, StandsDuringSpecial };
	Retreat retreat = RetreatWhenHurt;
	BackAway backAway = BacksAway; // from a ranged weapon's target that comes close
	bool pressesWebbed = false;    // no retreat from a webbed target
	std::string braveWhenLed;      // gnome_type ending that does not flee while it has a leader
	int chaseDistance = 16;        // how near it walks up to fight hand to hand
	bool circles = false;          // moves around its target while it has a strafe direction
	bool smashes = false;          // breaks through doors, furniture, boulders and the like
	bool sparesObstacles = false;  // does not attack breakable scenery in its way
	bool ignoresFurniture = false; // sees past furniture and breakable scenery
	bool quiet = false;            // no spotting or idle calls
	enum Hunt { DoesNotHunt, AlwaysHunts, HuntsBetweenSpecials };
	Hunt huntsPlayers = DoesNotHunt; // tracks players down wherever they are
	bool fliesAfterLeader = false; // follows its leader in a straight line
	bool followsClosely = false;   // and at half the usual distance
	std::vector<std::string> anyRangeStances; // special attacks begun from any distance
	std::vector<std::string> noMeleeStances;  // stances it does not swing from
};
const Tactics& tactics(int type);

// The record's "senses": what a monster notices and how it looks about and wanders while idle.
struct Senses
{
	enum Looks { LooksAround, NeverLooks, LooksWhenLed };
	bool seesInDark = false;       // light and invisibility make no difference
	bool wideView = false;         // the wide vision cone at all times
	bool bodiesBlockSight = false; // other creatures hide its prey
	bool conspicuous = false;      // as a target: seen from further and wider
	int lightBonus = 0;            // added to how far off a lit target shows
	Looks looks = LooksAround;
	bool quarterTurns = false;     // turns only to the four directions
	int wanderRadius = 0;          // tiles from where it stands; 0: anywhere
	bool shortRests = false;       // moves off again almost at once
};
const Senses& senses(int type);

// The record's "looting": what a monster does with what lies about.
struct Looting
{
	bool recycles = false; // takes what it cannot wield, unless offered it
	bool devours = false; // eats what it picks up
	bool hoards = false; // keeps what it swaps out
	bool replacesCursed = false; // puts away cursed gear
	bool wantsJewelsUnled = false; // picks up jewels while it has no leader
	bool takesOffered = false; // takes anything handed to it
	bool carriesOne = false; // carries a single stack
	bool keepsHats = false; // will not swap a hat for a helmet
};
const Looting& looting(int type);

// The record's "follower": the monster as a player's ally.
struct Follower
{
	int tier = 0;           // how much leadership its commands ask for, 0 to 3
	bool takesFood = false; // can be told to eat
	bool usesWorld = false; // can be told to use things
	bool takesItems = false; // can be told to pick things up, unless summoned
	// recruiting, of this monster:
	bool joinsLegends = false;  // follows any player with the leadership capstone
	bool joinsFriends = false;  // follows any friendly player
	bool charmedByRose = false; // follows whoever wears the mouth rose
	bool uncounted = false;     // takes no place among a leader's followers
	std::vector<std::string> notBy; // player bodies joinsLegends and joinsFriends do not count for
	// and by a player who has this body:
	std::vector<std::string> leads; // the monsters it can recruit
	bool leadsAnyFriend = false;    // and every friendly one
};
const Follower& follower(int type);

// Gibs, blood and sound from the record's "death", then removes the monster.
void die(Entity& monster, int type);
}
