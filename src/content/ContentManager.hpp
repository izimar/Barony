#pragma once

#include "FloorKit.hpp"
#include "Nodes.hpp"
#include "PropSkins.hpp"
#include "Modifiers.hpp"
#include "AnimationData.hpp"
#include "BodyData.hpp"
#include "MotionData.hpp"
#include "RigData.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Overhaul
{
struct StartingItem
{
	std::string item;                   // internal item name
	std::string status = "serviceable"; // see itemStatusNames
	int count = 1;
	int appearance = 0;
	int hotbar = -1;    // hotbar slot from 0, -1 for none
	bool equip = false; // worn or wielded at the start
};

// Index order matches the engine's PRO_ numbers, STATUS values and attributes.
constexpr const char* skillNames[] = { "lockpicking", "stealth", "trading", "appraisal", "thaumaturgy",
	"leadership", "mysticism", "sorcery", "ranged", "sword", "mace", "axe", "polearm", "shield",
	"unarmed", "alchemy" };
constexpr const char* attributeNames[] = { "str", "dex", "con", "int", "per", "chr" };
constexpr const char* itemStatusNames[] = { "broken", "decrepit", "worn", "serviceable", "excellent" };

struct StartingSpell
{
	std::string spell; // internal spell name, such as spell_rally
	int hotbar = -1;
};

constexpr const char* ratingNames[] = { "bad", "poor", "average", "decent", "good" };

struct ClassDefinition
{
	std::string id;
	std::string name;        // shown in menus
	std::string lowerName;   // used in sentences, like the stock class names
	std::string description;
	std::string icon;        // "/items/images/x.png", a leading slash marks a game path
	int survival = 3;        // menu stars, 1 to 5
	int complexity = 3;
	std::string ratings[6];  // menu stat ratings, from the growth weights unless given
	int growth[6] = {};      // level-up weights per attribute
	int hpGrowth = 3;
	int mpGrowth = 3;
	int hpRegen = 3;
	int mpRegen = 3;
	std::vector<StartingSpell> spells;
	bool hasSpell(const std::string& spell) const;
	int hp = 30;
	int mp = 20;
	int attributes[6] = {};
	std::map<std::string, int> skills;
	std::vector<StartingItem> items; // given in this order
	int runeCost = 0; // magic scrap per craft, zero disables the extra ring and forge
	int rationCost = 4;              // cooking costs, checked by the client that cooks
	int torchCost = 4;
};

// An added item behaves like its base item, apart from what is listed here.
struct ItemDefinition
{
	std::string id;      // also its internal item name
	std::string base;    // stock item that gives the slot, category, models and icons
	std::string name;    // identified name
	std::string tooltip; // description lines
	std::string icon;    // game image path, empty to use the base item's
	int value = -1;      // gold, -1 for the base item's
	int weight = -1;     // -1 for the base item's
	int attack = -1;     // weapon damage before blessing and condition, -1 for the base item's
	std::string gem, runeEffect;
	int maxTier = 0;
	ModifierValues bonuses; // applied while worn
	std::string teaches;    // spellbooks: the added spell it teaches
	std::string casts;      // scrolls: the stock spell reading it casts
};

// A new spell built from a stock one, or new numbers for a stock spell.
struct SpellDefinition
{
	std::string id;           // its internal spell name without the spell_ prefix
	std::string internalName; // "spell_<id>"
	std::string base;         // stock spell that gives the behavior, empty to change a stock spell
	std::string name;
	std::string tooltip;
	std::string icon;         // game image path, empty to use the base spell's
	int number = 0;           // added spells only
	int mana = 0;
	int seconds = 0;          // how long its effect lasts, 0 for the base spell's
	int skill = -1;           // skill needed to learn it, -1 for the base spell's
	bool scriptOnly = false;  // reaches whom its base does, but only scripts act on them
};

// A status effect that only scripts set. It shows an icon with its strength and does nothing else.
struct EffectDefinition
{
	std::string id;
	std::string name;
	std::string tooltip;
	std::string icon; // game image path
	int number = 0;
};

struct SetDefinition
{
	std::string id;
	std::vector<int> pieces;               // item numbers
	std::map<int, ModifierValues> bonuses; // by pieces worn; every step reached applies
};

// Extra items found in chests, on monsters and in shops. Each use picks one at random.
struct LootTable
{
	std::string id;
	int chestPercent = 0;
	int minFloor = 0;
	std::vector<int> items; // item numbers
	int monsterPermille = 0; // chance, in thousandths, that a dying monster drops one
	int bossPermille = 0;    // the same for the monsters named in bosses
	std::set<std::string> bosses; // monster type names or special NPC names
	int shopPrice = 0;       // if set, shops stock one and these items cost this much
};

// The limb slots of a humanoid model set, for base species whose limbs change with equipment.
constexpr const char* enemyPartNames[] = { "head", "torso", "right_leg", "left_leg", "right_arm",
	"right_arm_bent", "left_arm", "left_arm_bent", "sword", "polearm", "hidden_blade", "hidden_blade_bent" };
constexpr int enemyParts = sizeof(enemyPartNames) / sizeof(enemyPartNames[0]);

// Sound numbers from here on are Package::enemySounds. Stock numbers are far below.
constexpr int enemySoundBase = 20000;

// A new creature built on a stock species: its body, animation and behavior, with its own
// numbers, gear and looks.
struct ModelAdjust
{
	float offset[3] = { 0.f, 0.f, 0.f }; // voxels, added to the part's pivot
	float scale[3] = { 1.f, 1.f, 1.f };
};

// A model a monster can be shown holding in place of an item's own, named by monster_look.
// Read natively because every peer draws it. Angles are in radians.
struct HeldLook
{
	ModelAdjust fit;               // offset and scale, in the holding limb's space
	float turn = 0.f, tilt = 0.f, roll = 0.f; // about the model's own middle
	bool followArm = false;        // rigidly part of the arm, not held by the hand
};

// An extra model a variant wears on one of its limbs, drawn moving with it.
struct EnemyAttachment
{
	int limb = -1;   // position in the species' limbs, -1 for the body itself
	int model = 0;   // index in Package::enemyModels
	ModelAdjust fit; // from the limb's pivot
};

// One of the items, at this chance in thousandths, when a variant dies.
struct EnemyDrop
{
	std::vector<std::string> items; // stock or added item names
	int permille = 1000;
};

struct EnemyDefinition
{
	std::string id;
	std::string base;    // stock species name, such as "goblin"
	std::string name;    // shown in game, empty to keep the base's
	std::string special; // if set, replaces this named stock monster and no ordinary one
	int spawnPercent = 0; // chance that a naturally spawned base monster is this instead
	int minFloor = 0;
	// Another species whose place this takes: it keeps that species' numbers and never sleeps.
	std::string replaces;
	std::map<std::string, int> stats;
	std::map<std::string, std::string> equipment; // slot to item
	std::vector<std::string> inventory;
	std::vector<EnemyDrop> loot;
	int radius = 0;                  // minimum collision half-width, 0 for the base's
	double size = 1.0;               // how large it is drawn, standing on the same floor
	bool bounce = true; // a slime variant: false draws it without squash, stretch or hop
	int footsteps = -1; // what walking sounds like, a MONSTER_FOOTSTEP_ number; -1 for the base's
	std::map<int, int> models;       // stock model number to index in Package::enemyModels
	// Other bodies a script can give it, by name: used in place of "models" where they have a number.
	std::vector<std::pair<std::string, std::map<int, int>>> looks;
	std::vector<int> parts;          // by enemyPartNames, indices into enemyModels; empty if unused
	std::map<std::string, ModelAdjust> adjust; // by stock model number or part name
	double walkSpeed = 1.0, walkSwing = 1.0;   // multiples of the base's
	Poses poses;                     // attack poses that replace the base's
	Mounts mounts;                   // limb attachments that replace the base's
	std::set<int> removed;           // limbs it goes without, numbered as EnemyAttachment::limb
	std::vector<EnemyAttachment> attachments;

	// What it has in place of its species record's numbers; -1 or empty keeps the species'.
	int smiteWeak = -1, boss = -1, sight = -1, charmDifficulty = -1;
	bool ownImmunities = false, ownSpellImmunities = false;
	std::set<int> immune;                // EFF_ numbers
	unsigned spellImmune = 0;            // bits by SpellImmunity
	std::map<int, double> damageTaken;   // by DamageTableType
	std::map<std::string, int> xp;       // the species record's "xp" names

	// Its own sounds, as indices in Package::enemySounds. replacedSounds maps stock sound numbers.
	std::map<int, int> replacedSounds;
	int spotSound = -1, spotSounds = 0, idleSound = -1, idleSounds = 0, deathSound = -1, deathSounds = 0;
	// Whole-body models drawn instead of the base's body and limbs: idle, walk, five attack
	// frames and resting. Indices into enemyModels; empty if unused.
	std::vector<int> frames;
	bool grave = false;              // sleeps where a gravestone stood until disturbed
	int sex = -1;                    // 0 male, 1 female, -1 as the species rolls
	// The light it gives off by itself, as red, green and blue added to how it is lit.
	double glow[3] = { 0.0, 0.0, 0.0 };
};

// Read natively because clients show these or the engine draws with them.
// Lua reads the same files for the behavior.
struct RallySettings
{
	int cost = 20;
	int seconds = 10;
	int ac = 3;
	int mp_interval = 2;
};

struct HornSettings
{
	int cooldown = 600; // seconds
	int hp = 40, hpPerLevel = 4;
	int strength = 2, strengthPerTen = 4, dexterity = 3, dexterityPerTwenty = 3, constitution = 2, constitutionPerTen = 3;
	int skill = 20, fullSkillLevel = 30;
	int ironLevel = 10, steelLevel = 20;
	int sound = -1;   // in enemySounds
	std::string soundFile;
};

struct Package
{
	// All paths are package-relative with forward slashes. Lookups never open arbitrary paths.
	std::set<std::string> files;
	std::map<std::string, std::string> definitionKeys;
	std::map<std::string, std::string> patches;
	std::set<std::string> nativeAbilities;
	std::map<std::string, std::string> abilityOwners; // setting id to class id
	const std::string* findData(const std::string& reference) const;

	// A definition is indexed by category/id, independent of organizational subfolders.
	std::map<std::string, std::string> definitions;
	std::map<std::string, std::string> scripts;
	std::map<std::string, FloorKit::Kit> floorKits; // by level set
	std::map<std::string, Nodes::Def> floorNodes;   // reward nodes, by id
	std::string root;
	std::string digest = std::string(64, '0');
	std::map<int, ClassDefinition> classes; // added classes by class number
	std::map<int, ItemDefinition> items;    // added items by item number
	std::vector<SetDefinition> sets;
	std::vector<EnemyDefinition> enemies;  // by id; the position is the number sent to clients
	std::vector<std::string> enemyModels;  // package paths of the models they use
	std::set<std::string> enemyModelFiles; // the same, for lookup: these replace no stock model
	std::vector<std::string> enemySounds;  // package paths; played as enemySoundBase plus the index
	Poses poses; // definitions/animations: replacements for stock attack poses
	std::map<std::string, Mounts> mounts; // definitions/bodies: by species
	std::map<std::string, std::vector<LimbSpec>> limbs;
	std::map<std::string, Motion> motions;
	std::map<std::string, Rig> rigs;
	std::map<std::string, Headgear> headgear;
	std::map<std::string, Held> held;
	std::map<std::string, Models> models;
	std::vector<LootTable> loot;
	PropSkinRules propSkins; // dungeons/prop_skins
	std::vector<SpellDefinition> spells;
	std::vector<EffectDefinition> effects;
	std::map<std::string, HeldLook> heldLooks; // by the package path of the model
	// Floor rules, from dungeons/floor_rules: main dungeon floors where no minotaur hunts, and
	// whether a classic mode run still ends at Baron Herx instead of going on to Baphomet.
	std::set<int> noMinotaurFloors;
	bool baronEndsClassicRun = true;
	// Potion copies, from items/potion_duplication: a copy always succeeds, with this much of
	// the original's strength. Zero keeps the stock chance to fail.
	int duplicatePotency = 0;
	int duplicatePotencyPerSkill = 0;
	// Tinkering, from progression/tinkering: how much likelier each action is to teach, and the
	// least chance it has below basic skill.
	int tinkeringRate = 100;
	int tinkeringNovice = 0;
	// Whether new characters can be of the base game's classes, from progression/class_choice.
	bool baseClasses = true;
	RallySettings rally;
	HornSettings horn;
	int presenceDivisor = 8;
	int doublePercent = 5;
	int mappingBase = 16;
	int mappingBonus = 8;
	int monsterSpawnPercent = 100; // randomly placed monsters, from dungeons/floor_rules
};

// Published only after the entire package validates. No disk reads during class selection.
const Package& package();
// Without knownItem, item names in class definitions are not checked.
using ItemCheck = bool (*)(const std::string&);
bool mount(const std::string& root, std::string& error, ItemCheck knownItem = nullptr);
// Null for compiled classes and for numbers without a class.
const ClassDefinition* classDefinition(int classId);
const SpellDefinition* spellDefinition(const std::string& internalName); // null if not defined
bool classExists(int classId); // compiled or added; empty slots are hidden everywhere
bool classSelectable(int classId); // open to new characters; existing ones keep any class that exists
int defaultClass(); // the first selectable class
std::string classInternalName(int classId); // "class_<id>", empty without a class
int classNumber(const std::string& internalName); // -1 if unknown
bool isPackagePath(const std::string& path);
}
