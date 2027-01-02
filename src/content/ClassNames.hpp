#pragma once
#include <string>
#include <vector>

// The compiled classes, in Class enum order. Also used by the standalone content loader.
static const std::vector<std::string> playerClassInternalNames = {
	"class_barbarian",
	"class_warrior",
	"class_healer",
	"class_rogue",
	"class_wanderer",
	"class_cleric",
	"class_merchant",
	"class_wizard",
	"class_arcanist",
	"class_joker",
	"class_sexton",
	"class_ninja",
	"class_monk",
	"class_conjurer",
	"class_accursed",
	"class_mesmer",
	"class_brewer",
	"class_machinist",
	"class_punisher",
	"class_shaman",
	"class_hunter",
	"class_bard",
	"class_sapper",
	"class_scion",
	"class_hermit",
	"class_paladin"
};

// Class numbers from here on belong to classes that definitions add; see Registry.hpp.
constexpr int firstAddedClass = 26;
// Item numbers reserved for added content, well above the stock items so that
// upstream additions do not move ours. Matches Validate-Content.ps1.
constexpr int firstAddedItem = 600;
constexpr int addedItemSlots = 64;
// Spell numbers for added spells, after the stock spells. They travel as one byte.
constexpr int firstAddedSpell = 226;
constexpr int addedSpellSlots = 16;
// Status effect numbers for added effects, after the stock ones and below NUMEFFECTS.
constexpr int firstAddedEffect = 136;
constexpr int addedEffectSlots = 24;
constexpr int addedClassSlots = 14; // ends below the 40 classes the compendium's ids allow
