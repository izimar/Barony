#include "ContentManager.hpp"
#include "Species.hpp"

#include "ClassNames.hpp"
#include "Registry.hpp"
#include "Scripts.hpp"
#include "Scenery.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <utility>
#include <physfs.h>
#include <rapidjson/document.h>

namespace Overhaul
{
namespace
{
Package active;
ItemCheck itemCheck = nullptr;
const std::map<std::string, std::string>* addedItems = nullptr; // definitions of the package being read

bool readBytes(const std::string& path, std::string& bytes, std::string& error)
{
	std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> file(PHYSFS_openRead(path.c_str()), PHYSFS_close);
	if ( !file )
	{
		error = path + " is missing or unreadable";
		return false;
	}
	const auto length = PHYSFS_fileLength(file.get());
	if ( length <= 0 || length >= 65536 )
	{
		error = path + " must be 1 to 65535 bytes";
		return false;
	}
	bytes.assign(static_cast<size_t>(length), '\0');
	if ( PHYSFS_readBytes(file.get(), &bytes[0], length) != length
		|| bytes.find('\0') != std::string::npos )
	{
		error = path + " invalid text file";
		return false;
	}
	return true;
}

bool validKeys(const rapidjson::Value& value, int depth)
{
	if ( depth > 32 ) { return false; }
	if ( value.IsArray() )
	{
		for ( const auto& item : value.GetArray() )
		{
			if ( !validKeys(item, depth + 1) ) { return false; }
		}
	}
	else if ( value.IsObject() )
	{
		std::set<std::string> keys;
		for ( const auto& item : value.GetObject() )
		{
			const std::string key = item.name.GetString();
			if ( key.size() != item.name.GetStringLength() || !keys.insert(key).second
				|| !validKeys(item.value, depth + 1) ) { return false; }
		}
	}
	return true;
}

bool readObject(const std::string& path, rapidjson::Document& doc, std::string& error, std::string* raw = nullptr)
{
	std::string bytes;
	if ( !readBytes(path, bytes, error) ) { return false; }
	if ( doc.Parse<rapidjson::kParseValidateEncodingFlag | rapidjson::kParseIterativeFlag>(bytes.c_str()).HasParseError()
		|| !doc.IsObject() || !validKeys(doc, 0) )
	{
		error = path + " invalid JSON, duplicate key or depth over 32 at byte " + std::to_string(doc.GetErrorOffset());
		return false;
	}
	if ( raw ) { *raw = std::move(bytes); }
	return true;
}

bool versionOne(const rapidjson::Document& doc)
{
	return doc.HasMember("version") && doc["version"].IsInt() && doc["version"].GetInt() == 1;
}

// Count the fields actually consumed so adding a setting never requires updating a magic count.
class Fields
{
	const rapidjson::Document& doc;
	std::string& error;
	size_t consumed;
public:
	Fields(const rapidjson::Document& doc, std::string& error, size_t metadata = 2)
		: doc(doc), error(error), consumed(metadata) {}

	void integer(const char* key, int& value, int low, int high, bool optional = false)
	{
		if ( !error.empty() || (optional && !doc.HasMember(key)) ) { return; }
		if ( !doc.HasMember(key) || !doc[key].IsInt()
			|| doc[key].GetInt() < low || doc[key].GetInt() > high )
		{
			error = std::string(key) + " must be an integer from " + std::to_string(low) + " to " + std::to_string(high);
			return;
		}
		value = doc[key].GetInt();
		++consumed;
	}

	void choice(const char* key, std::string& value, const char* first, const char* second)
	{
		if ( !error.empty() ) { return; }
		if ( !doc.HasMember(key) || (doc[key] != first && doc[key] != second) )
		{
			error = std::string(key) + " must be " + first + " or " + second;
			return;
		}
		value = doc[key].GetString();
		++consumed;
	}

	bool complete()
	{
		if ( error.empty() && doc.MemberCount() != consumed ) { error = "unexpected property"; }
		return error.empty();
	}
};

bool wholeNumber(const rapidjson::Value& value, int low, int high)
{
	return value.IsInt() && value.GetInt() >= low && value.GetInt() <= high;
}

template<size_t N>
int indexOf(const char* const (&names)[N], const char* name)
{
	for ( size_t i = 0; i < N; ++i )
	{
		if ( !std::strcmp(names[i], name) ) { return static_cast<int>(i); }
	}
	return -1;
}

// An object of named integers: every key must be one of names.
template<size_t N, class Store>
bool readNumbers(const rapidjson::Value& object, const char* const (&names)[N], const char* what,
	int low, int high, Store store, std::string& error)
{
	if ( !object.IsObject() ) { error = std::string(what) + " must be an object"; return false; }
	for ( const auto& member : object.GetObject() )
	{
		const int index = indexOf(names, member.name.GetString());
		if ( index < 0 ) { error = std::string("unknown ") + what + " " + member.name.GetString(); return false; }
		if ( !wholeNumber(member.value, low, high) )
		{
			error = std::string(member.name.GetString()) + " must be an integer from "
				+ std::to_string(low) + " to " + std::to_string(high);
			return false;
		}
		store(index, member.value.GetInt());
	}
	return true;
}

bool identifier(const std::string& name)
{
	return !name.empty() && name.front() >= 'a' && name.front() <= 'z'
		&& name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
}

bool readStartingItem(const rapidjson::Value& value, StartingItem& item, std::string& error)
{
	if ( !value.IsObject() || !value.HasMember("item") || !value["item"].IsString() )
	{
		error = "each entry of items needs an item name";
		return false;
	}
	item.item = value["item"].GetString();
	if ( itemCheck && !itemCheck(item.item) && !(addedItems && addedItems->count("equipment/" + item.item)) )
	{
		error = "unknown item " + item.item;
		return false;
	}
	for ( const auto& member : value.GetObject() )
	{
		const std::string key = member.name.GetString();
		const auto& v = member.value;
		bool ok = true;
		if ( key == "item" ) {}
		else if ( key == "status" )
		{
			ok = v.IsString() && indexOf(itemStatusNames, v.GetString()) >= 0;
			if ( ok ) { item.status = v.GetString(); }
		}
		else if ( key == "count" ) { ok = wholeNumber(v, 1, 100); if ( ok ) { item.count = v.GetInt(); } }
		else if ( key == "appearance" ) { ok = wholeNumber(v, 0, 999); if ( ok ) { item.appearance = v.GetInt(); } }
		else if ( key == "hotbar" ) { ok = wholeNumber(v, 0, 9); if ( ok ) { item.hotbar = v.GetInt(); } }
		else if ( key == "equip" ) { ok = v.IsBool(); if ( ok ) { item.equip = v.GetBool(); } }
		else { error = "unexpected item property " + key; return false; }
		if ( !ok ) { error = "invalid " + key + " for " + item.item; return false; }
	}
	return true;
}

bool readText(const rapidjson::Value& value, std::string& out, size_t limit, bool lines)
{
	if ( !value.IsString() || !value.GetStringLength() || value.GetStringLength() > limit ) { return false; }
	out = value.GetString();
	return out.size() == value.GetStringLength() && std::all_of(out.begin(), out.end(),
		[lines](char c) { return (c >= ' ' && c <= '~') || (lines && c == '\n'); });
}

// An object with exactly these integers, or some of them when every is false.
template<size_t N>
bool readGroup(const rapidjson::Value& value, const char* const (&names)[N], const char* what,
	int low, int high, int* const (&out)[N], bool every, std::string& error)
{
	if ( !readNumbers(value, names, what, low, high, [&](int i, int n) { *out[i] = n; }, error) ) { return false; }
	if ( every && value.MemberCount() != N ) { error = std::string("every ") + what + " is required"; return false; }
	return true;
}

bool readRatings(const rapidjson::Value& value, ClassDefinition& next, std::string& error)
{
	if ( !value.IsObject() ) { error = "ratings must be an object"; return false; }
	for ( const auto& member : value.GetObject() )
	{
		const std::string key = member.name.GetString();
		const auto& v = member.value;
		if ( key == "survival" || key == "complexity" )
		{
			if ( !wholeNumber(v, 1, 5) ) { error = key + " must be an integer from 1 to 5"; return false; }
			(key == "survival" ? next.survival : next.complexity) = v.GetInt();
			continue;
		}
		const int attribute = indexOf(attributeNames, key.c_str());
		if ( attribute < 0 || !v.IsString() || indexOf(ratingNames, v.GetString()) < 0 )
		{
			error = "invalid rating " + key;
			return false;
		}
		next.ratings[attribute] = v.GetString();
	}
	return true;
}

bool readSpells(const rapidjson::Value& value, ClassDefinition& next, std::string& error)
{
	if ( !value.IsArray() || value.Size() > 16 ) { error = "spells must be a list of at most 16"; return false; }
	for ( const auto& entry : value.GetArray() )
	{
		StartingSpell spell;
		if ( !entry.IsObject() || !entry.HasMember("spell") || !readText(entry["spell"], spell.spell, 63, false)
			|| spell.spell.compare(0, 6, "spell_") || !identifier(spell.spell) )
		{
			error = "each entry of spells needs a spell name such as spell_rally";
			return false;
		}
		unsigned fields = 1;
		if ( entry.HasMember("hotbar") )
		{
			if ( !wholeNumber(entry["hotbar"], 0, 9) ) { error = "invalid hotbar for " + spell.spell; return false; }
			spell.hotbar = entry["hotbar"].GetInt();
			++fields;
		}
		if ( entry.MemberCount() != fields ) { error = "unexpected spell property for " + spell.spell; return false; }
		next.spells.push_back(spell);
	}
	return true;
}

bool readClass(const rapidjson::Document& doc, ClassDefinition& result, std::string& error)
{
	ClassDefinition next;
	std::set<std::string> missing = { "name", "description", "icon", "hp", "mp", "attributes", "skills",
		"items", "growth", "vitals" };
	for ( const auto& member : doc.GetObject() )
	{
		const std::string key = member.name.GetString();
		const auto& value = member.value;
		missing.erase(key);
		if ( key == "version" ) { continue; }
		if ( key == "id" ) { next.id = value.GetString(); }
		else if ( key == "name" )
		{
			if ( !readText(value, next.name, 24, false) || next.name.find('%') != std::string::npos )
			{
				error = "name must be 1 to 24 characters without %";
				return false;
			}
		}
		else if ( key == "description" )
		{
			if ( !readText(value, next.description, 512, true) ) { error = "description must be 1 to 512 characters"; return false; }
		}
		else if ( key == "icon" )
		{
			std::string path;
			if ( !readText(value, path, 128, false) || path.front() == '/' || path.find("..") != std::string::npos
				|| path.size() < 5 || path.compare(path.size() - 4, 4, ".png") )
			{
				error = "icon must be a game image path ending in .png";
				return false;
			}
			next.icon = "/" + path;
		}
		else if ( key == "hp" || key == "mp" )
		{
			const int low = key == "hp" ? 1 : 0;
			if ( !wholeNumber(value, low, 999) )
			{
				error = key + " must be an integer from " + std::to_string(low) + " to 999";
				return false;
			}
			(key == "hp" ? next.hp : next.mp) = value.GetInt();
		}
		else if ( key == "attributes" )
		{
			if ( !readNumbers(value, attributeNames, "attribute", -10, 10,
				[&](int i, int n) { next.attributes[i] = n; }, error) ) { return false; }
		}
		else if ( key == "skills" )
		{
			if ( !readNumbers(value, skillNames, "skill", 0, 100,
				[&](int i, int n) { next.skills[skillNames[i]] = n; }, error) ) { return false; }
		}
		else if ( key == "items" )
		{
			if ( !value.IsArray() || value.Size() > 32 ) { error = "items must be a list of at most 32"; return false; }
			for ( const auto& entry : value.GetArray() )
			{
				next.items.emplace_back();
				if ( !readStartingItem(entry, next.items.back(), error) ) { return false; }
			}
		}
		else if ( key == "growth" )
		{
			int* const out[] = { &next.growth[0], &next.growth[1], &next.growth[2],
				&next.growth[3], &next.growth[4], &next.growth[5] };
			if ( !readGroup(value, attributeNames, "growth weight", 1, 20, out, true, error) ) { return false; }
		}
		else if ( key == "vitals" )
		{
			const char* const names[] = { "hp", "mp", "hp_regen", "mp_regen" };
			int* const out[] = { &next.hpGrowth, &next.mpGrowth, &next.hpRegen, &next.mpRegen };
			if ( !readGroup(value, names, "vital", 1, 5, out, true, error) ) { return false; }
		}
		else if ( key == "rune_cost" && wholeNumber(value, 1, 9999) ) { next.runeCost = value.GetInt(); }
		else if ( key == "cooking" )
		{
			const char* const names[] = { "rations", "torches" };
			int* const out[] = { &next.rationCost, &next.torchCost };
			if ( !readGroup(value, names, "cooking cost", 1, 4, out, false, error) ) { return false; }
		}
		else if ( key == "ratings" )
		{
			if ( !readRatings(value, next, error) ) { return false; }
		}
		else if ( key == "spells" )
		{
			if ( !readSpells(value, next, error) ) { return false; }
		}
		else { error = "unexpected property " + key; return false; }
	}
	if ( !missing.empty() ) { error = "a class needs " + *missing.begin(); return false; }
	for ( int i = 0; i < 6; ++i )
	{
		if ( next.ratings[i].empty() ) { next.ratings[i] = next.growth[i] > 4 ? "good" : "poor"; }
	}
	next.lowerName = next.name;
	for ( char& c : next.lowerName ) { if ( c >= 'A' && c <= 'Z' ) { c += 'a' - 'A'; } }
	result = std::move(next);
	return true;
}

bool readLock(Package& result, rapidjson::Document& lock, std::string& error)
{
	lock.SetObject();
	if ( PHYSFS_exists("content/ids.lock.json") )
	{
		if ( !readObject("content/ids.lock.json", lock, error) ) { return false; }
		if ( !versionOne(lock) || lock.MemberCount() != 1u + (lock.HasMember("classes") ? 1 : 0)
			+ (lock.HasMember("equipment") ? 1 : 0) + (lock.HasMember("spells") ? 1 : 0)
			+ (lock.HasMember("effects") ? 1 : 0) )
		{
			error = "ids.lock.json expects version 1 and known categories";
			return false;
		}
		result.files.insert("ids.lock.json");
	}
	return true;
}

bool readBonuses(const rapidjson::Value& value, ModifierValues& out, std::string& error)
{
	if ( !value.IsObject() ) { error = "bonuses must be an object"; return false; }
	for ( const auto& member : value.GetObject() )
	{
		const int stat = modifierStat(member.name.GetString());
		if ( stat < 0 || !wholeNumber(member.value, -modifierLimit, modifierLimit) )
		{
			error = std::string("invalid bonus ") + member.name.GetString();
			return false;
		}
		out.value[stat] = member.value.GetInt();
	}
	return true;
}

// Every member must be known, and the required ones present.
bool checkMembers(const rapidjson::Document& doc, std::set<std::string> required,
	const std::set<std::string>& optional, std::string& error)
{
	for ( const auto& member : doc.GetObject() )
	{
		const std::string key = member.name.GetString();
		if ( key == "version" || key == "id" || optional.count(key) || required.erase(key) ) { continue; }
		error = "unexpected property " + key;
		return false;
	}
	if ( !required.empty() ) { error = "needs " + *required.begin(); return false; }
	return true;
}

// The ids under category/, in order, with their parsed documents.
template<class Read>
bool eachDefinition(const Package& package, const std::string& category, Read read, std::string& error)
{
	const std::string prefix = category + "/";
	for ( auto it = package.definitions.lower_bound(prefix);
		it != package.definitions.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it )
	{
		rapidjson::Document doc;
		doc.Parse(it->second.c_str());
		if ( !read(it->first.substr(prefix.size()), doc) )
		{
			error = it->first + " " + error;
			return false;
		}
	}
	return true;
}

// The numbers of a list of added item ids.
bool readItemList(const rapidjson::Value& value, const std::map<std::string, int>& slots,
	std::vector<int>& out, std::string& error)
{
	if ( !value.IsArray() || value.Empty() || value.Size() > 32 )
	{
		error = "needs a list of 1 to 32 items";
		return false;
	}
	for ( const auto& entry : value.GetArray() )
	{
		const auto found = entry.IsString() ? slots.find(entry.GetString()) : slots.end();
		if ( found == slots.end() || std::find(out.begin(), out.end(), found->second) != out.end() )
		{
			error = "names an unknown or repeated item";
			return false;
		}
		out.push_back(found->second);
	}
	return true;
}

bool spellName(const std::string& name)
{
	return name.compare(0, 6, "spell_") == 0 && name.size() < 48 && identifier(name);
}

bool readIcon(const rapidjson::Value& value, std::string& icon, std::string& error)
{
	std::string path;
	if ( !readText(value, path, 63, false) || path.front() == '/' || path.find("..") != std::string::npos
		|| path.size() < 5 || path.compare(path.size() - 4, 4, ".png") )
	{
		error = "icon must be a game image path ending in .png";
		return false;
	}
	icon = path;
	return true;
}

// Definitions with a base add a spell and take a number; the rest change a stock spell.
bool loadSpells(Package& result, const rapidjson::Value& lock, std::string& error)
{
	std::map<std::string, std::string> added;
	const auto find = [&](const std::string& id, const rapidjson::Document& doc)
	{
		if ( doc.HasMember("base") ) { added.emplace("spells/" + id, ""); }
		return true;
	};
	std::map<std::string, int> slots;
	if ( !eachDefinition(result, "spells", find, error)
		|| !Registry::assign({ "spells", firstAddedSpell, addedSpellSlots }, added, lock, slots, error) )
	{
		return false;
	}
	const auto spell = [&](const std::string& id, const rapidjson::Document& doc)
	{
		if ( !checkMembers(doc, { "name", "tooltip", "mana" }, { "base", "seconds", "icon", "skill", "script_only" }, error) ) { return false; }
		SpellDefinition next;
		next.id = id;
		next.internalName = "spell_" + id;
		if ( !spellName(next.internalName) ) { error = "uses a too long spell id"; return false; }
		if ( doc.HasMember("base") )
		{
			if ( !readText(doc["base"], next.base, 47, false) || !spellName(next.base) )
			{
				error = "base must name a stock spell such as spell_trolls_blood";
				return false;
			}
			next.number = slots.at(id);
		}
		if ( !readText(doc["name"], next.name, 48, false) || next.name.find('%') != std::string::npos )
		{
			error = "name must be 1 to 48 characters without %";
			return false;
		}
		if ( !readText(doc["tooltip"], next.tooltip, 256, true) || next.tooltip.find('%') != std::string::npos )
		{
			error = "tooltip must be 1 to 256 characters without %";
			return false;
		}
		if ( !wholeNumber(doc["mana"], next.base == "spell_rally" ? 0 : 1, 200) ) { error = "mana must be from 1 to 200"; return false; }
		next.mana = doc["mana"].GetInt();
		if ( doc.HasMember("seconds") )
		{
			if ( !wholeNumber(doc["seconds"], 1, 600) ) { error = "seconds must be from 1 to 600"; return false; }
			next.seconds = doc["seconds"].GetInt();
		}
		if ( doc.HasMember("skill") )
		{
			if ( !wholeNumber(doc["skill"], 0, 100) ) { error = "skill must be from 0 to 100"; return false; }
			next.skill = doc["skill"].GetInt();
		}
		if ( doc.HasMember("script_only") )
		{
			if ( !doc["script_only"].IsBool() || next.base != "spell_trolls_blood" )
			{
				error = "script_only is true or false and needs the base spell_trolls_blood";
				return false;
			}
			next.scriptOnly = doc["script_only"].GetBool();
		}
		if ( doc.HasMember("icon") && !readIcon(doc["icon"], next.icon, error) ) { return false; }
		result.spells.push_back(std::move(next));
		return true;
	};
	return eachDefinition(result, "spells", spell, error);
}

// Status effects that scripts set with unit:set_status.
bool loadEffects(Package& result, const rapidjson::Value& lock, std::string& error)
{
	std::map<std::string, int> slots;
	if ( !Registry::assign({ "effects", firstAddedEffect, addedEffectSlots }, result.definitions, lock, slots, error) )
	{
		return false;
	}
	const auto effect = [&](const std::string& id, const rapidjson::Document& doc)
	{
		if ( !checkMembers(doc, { "name", "tooltip", "icon" }, {}, error) ) { return false; }
		EffectDefinition next;
		next.id = id;
		next.number = slots.at(id);
		if ( std::any_of(std::begin(speciesEffectNames), std::end(speciesEffectNames),
			[&id](const char* known) { return id == known; }) )
		{
			error = "uses the name of a stock effect";
			return false;
		}
		if ( !readText(doc["name"], next.name, 48, false) || next.name.find('%') != std::string::npos )
		{
			error = "name must be 1 to 48 characters without %";
			return false;
		}
		if ( !readText(doc["tooltip"], next.tooltip, 256, true) || next.tooltip.find('%') != std::string::npos )
		{
			error = "tooltip must be 1 to 256 characters without %";
			return false;
		}
		if ( !readIcon(doc["icon"], next.icon, error) ) { return false; }
		result.effects.push_back(std::move(next));
		return true;
	};
	return eachDefinition(result, "effects", effect, error);
}

// Items, the sets made of them and where they are found.
bool loadItems(Package& result, const rapidjson::Value& lock, std::string& error)
{
	std::map<std::string, int> slots;
	if ( !Registry::assign({ "equipment", firstAddedItem, addedItemSlots }, result.definitions, lock, slots, error) )
	{
		return false;
	}
	const auto item = [&](const std::string& id, const rapidjson::Document& doc)
	{
		if ( !checkMembers(doc, { "base", "name", "tooltip", "bonuses" },
			{ "icon", "value", "weight", "attack", "teaches", "casts", "rune" }, error) )
		{
			return false;
		}
		ItemDefinition next;
		next.id = id;
		if ( id.size() > 31 || (itemCheck && itemCheck(id)) ) { error = "uses a reserved or too long item id"; return false; }
		if ( !readText(doc["base"], next.base, 31, false) || (itemCheck && !itemCheck(next.base)) )
		{
			error = "base must name a stock item";
			return false;
		}
		if ( !readText(doc["name"], next.name, 48, false) || next.name.find('%') != std::string::npos )
		{
			error = "name must be 1 to 48 characters without %";
			return false;
		}
		if ( !readText(doc["tooltip"], next.tooltip, 256, true) ) { error = "tooltip must be 1 to 256 characters"; return false; }
		if ( doc.HasMember("icon") )
		{
			std::string path;
			if ( !readText(doc["icon"], path, 63, false) || path.front() == '/' || path.find("..") != std::string::npos
				|| path.size() < 5 || path.compare(path.size() - 4, 4, ".png") )
			{
				error = "icon must be a game image path ending in .png";
				return false;
			}
			next.icon = path;
		}
		for ( const char* key : { "value", "weight" } )
		{
			if ( !doc.HasMember(key) ) { continue; }
			if ( !wholeNumber(doc[key], 0, 100000) ) { error = std::string("invalid ") + key; return false; }
			(key[0] == 'v' ? next.value : next.weight) = doc[key].GetInt();
		}
		if ( doc.HasMember("attack") )
		{
			if ( !wholeNumber(doc["attack"], 0, 999) ) { error = "invalid attack"; return false; }
			next.attack = doc["attack"].GetInt();
		}
		if ( !readBonuses(doc["bonuses"], next.bonuses, error) ) { return false; }
		if ( doc.HasMember("rune") )
		{
			const auto& rule = doc["rune"];
			static const std::set<std::string> effects = { "bonus", "health", "mana", "warning", "discount", "scroll", "digestion", "teleport" };
			if ( !rule.IsObject() || rule.MemberCount() != 3 || !rule.HasMember("gem") || !rule.HasMember("effect")
				|| !rule.HasMember("max_tier") || !wholeNumber(rule["max_tier"], -1, 9999)
				|| !readText(rule["gem"], next.gem, 31, false) || next.gem.find("gem_") != 0
				|| (itemCheck && !itemCheck(next.gem)) || next.base.find("ring_") != 0
				|| !readText(rule["effect"], next.runeEffect, 24, false) || !effects.count(next.runeEffect) )
			{ error = "invalid rune recipe"; return false; }
			next.maxTier = rule["max_tier"].GetInt();
			for ( const auto& entry : result.items )
				if ( entry.second.gem == next.gem ) { error = "duplicate rune gem"; return false; }
		}
		if ( doc.HasMember("teaches") )
		{
			const bool known = readText(doc["teaches"], next.teaches, 47, false)
				&& std::any_of(result.spells.begin(), result.spells.end(), [&next](const SpellDefinition& s) {
					return !s.base.empty() && s.internalName == next.teaches;
				});
			if ( !known || next.base.compare(0, 10, "spellbook_") )
			{
				error = "teaches needs a spellbook base and the name of an added spell";
				return false;
			}
		}
		if ( doc.HasMember("casts") )
		{
			// Only spells the engine can aim without the targeting cursor.
			if ( !readText(doc["casts"], next.casts, 47, false) || next.casts != "spell_void_chest"
				|| next.base.compare(0, 7, "scroll_") )
			{
				error = "casts needs a scroll base and can only name spell_void_chest";
				return false;
			}
		}
		result.items[slots.at(id)] = std::move(next);
		return true;
	};
	const auto set = [&](const std::string& id, const rapidjson::Document& doc)
	{
		SetDefinition next;
		next.id = id;
		if ( id.size() > 48 || !checkMembers(doc, { "name", "pieces", "bonuses" }, {}, error)
			|| !readItemList(doc["pieces"], slots, next.pieces, error) ) { return false; }
		if ( !doc["bonuses"].IsObject() ) { error = "bonuses must be an object"; return false; }
		for ( const auto& step : doc["bonuses"].GetObject() )
		{
			const int count = std::atoi(step.name.GetString());
			if ( count < 1 || count > static_cast<int>(next.pieces.size())
				|| std::to_string(count) != step.name.GetString() )
			{
				error = "bonuses are keyed by a number of pieces";
				return false;
			}
			if ( !readBonuses(step.value, next.bonuses[count], error) ) { return false; }
		}
		result.sets.push_back(std::move(next));
		return true;
	};
	const auto loot = [&](const std::string& id, const rapidjson::Document& doc)
	{
		LootTable next;
		next.id = id;
		if ( !checkMembers(doc, { "chest_percent", "min_floor" },
			{ "items", "set_pieces", "monster_percent", "boss_percent", "bosses", "shop_price" }, error) )
		{
			return false;
		}
		if ( doc.HasMember("set_pieces") )
		{
			if ( !doc["set_pieces"].IsBool() || !doc["set_pieces"].GetBool() || doc.HasMember("items") )
			{
				error = "set_pieces must be true and replaces items";
				return false;
			}
			std::set<int> pieces;
			for ( const auto& owner : result.sets ) { pieces.insert(owner.pieces.begin(), owner.pieces.end()); }
			if ( pieces.empty() ) { error = "set_pieces needs at least one set"; return false; }
			next.items.assign(pieces.begin(), pieces.end());
		}
		else if ( !doc.HasMember("items") ) { error = "needs items or set_pieces"; return false; }
		else if ( !readItemList(doc["items"], slots, next.items, error) ) { return false; }
		for ( const char* key : { "monster_percent", "boss_percent" } )
		{
			if ( !doc.HasMember(key) ) { continue; }
			const double permille = doc[key].IsNumber() ? doc[key].GetDouble() * 10 : -1;
			if ( permille < 0 || permille > 1000 || permille != static_cast<int>(permille) )
			{
				error = std::string(key) + " must be from 0 to 100 in steps of 0.1";
				return false;
			}
			(key[0] == 'm' ? next.monsterPermille : next.bossPermille) = static_cast<int>(permille);
		}
		if ( doc.HasMember("bosses") )
		{
			const auto& list = doc["bosses"];
			if ( !list.IsArray() || list.Empty() || list.Size() > 64 ) { error = "bosses needs 1 to 64 names"; return false; }
			for ( const auto& entry : list.GetArray() )
			{
				std::string name;
				if ( !readText(entry, name, 48, false) || !next.bosses.insert(name).second )
				{
					error = "bosses holds an invalid or repeated name";
					return false;
				}
			}
		}
		if ( doc.HasMember("shop_price") )
		{
			if ( !wholeNumber(doc["shop_price"], 1, 100000) ) { error = "shop_price must be from 1 to 100000"; return false; }
			next.shopPrice = doc["shop_price"].GetInt();
		}
		if ( !wholeNumber(doc["chest_percent"], 0, 100) || !wholeNumber(doc["min_floor"], 0, 100) )
		{
			error = "chest_percent and min_floor must be from 0 to 100";
			return false;
		}
		next.chestPercent = doc["chest_percent"].GetInt();
		next.minFloor = doc["min_floor"].GetInt();
		result.loot.push_back(std::move(next));
		return true;
	};
	return eachDefinition(result, "equipment", item, error) && eachDefinition(result, "sets", set, error)
		&& eachDefinition(result, "loot", loot, error);
}

// Numbers come from ids.lock.json through the registry; everything else is class detail.
bool loadClasses(Package& result, const rapidjson::Value& lock, std::string& error)
{
	std::map<std::string, int> slots;
	if ( !Registry::assign({ "classes", firstAddedClass, addedClassSlots }, result.definitions, lock, slots, error) )
	{
		return false;
	}
	for ( const auto& slot : slots )
	{
		const std::string& id = slot.first;
		const std::string internal = "class_" + id;
		if ( std::find(playerClassInternalNames.begin(), playerClassInternalNames.end(), internal) != playerClassInternalNames.end()
			|| id == "mechanist" || id == "all" || id == "shared" || id == "random" )
		{
			error = "classes/" + id + " uses a reserved class id";
			return false;
		}
		rapidjson::Document doc;
		doc.Parse(result.definitions.at("classes/" + id).c_str());
		if ( !readClass(doc, result.classes[slot.second], error) )
		{
			error = "classes/" + id + " " + error;
			return false;
		}
	}
	for ( const auto& owner : result.abilityOwners )
	{
		if ( !result.definitions.count("classes/" + owner.second) )
		{
			error = "abilities/" + owner.first + " names no defined class " + owner.second;
			return false;
		}
	}
	return true;
}

bool readOwner(const rapidjson::Document& doc, const std::string& id, Package& result)
{
	if ( !doc.HasMember("class") || !doc["class"].IsString() ) { return false; }
	result.abilityOwners[id] = doc["class"].GetString();
	return true;
}

bool readFloorRules(const rapidjson::Document& doc, Package& result, std::string& error)
{
	if ( !checkMembers(doc, { "no_minotaur_floors", "baron_ends_classic_run" }, { "monster_spawn_percent" }, error) ) { return false; }
	const auto& floors = doc["no_minotaur_floors"];
	if ( !floors.IsArray() || floors.Size() > 100 || !doc["baron_ends_classic_run"].IsBool() )
	{
		error = "floor_rules needs a list of floors and a true or false baron_ends_classic_run";
		return false;
	}
	for ( const auto& floor : floors.GetArray() )
	{
		if ( !wholeNumber(floor, 0, 100) ) { error = "floors must be from 0 to 100"; return false; }
		result.noMinotaurFloors.insert(floor.GetInt());
	}
	result.baronEndsClassicRun = doc["baron_ends_classic_run"].GetBool();
	if ( doc.HasMember("monster_spawn_percent") )
	{
		if ( !wholeNumber(doc["monster_spawn_percent"], 100, 200) ) { error = "monster_spawn_percent must be from 100 to 200"; return false; }
		result.monsterSpawnPercent = doc["monster_spawn_percent"].GetInt();
	}
	return true;
}

const std::set<std::string> speciesNames = {
	"human", "rat", "goblin", "slime", "troll", "bat", "spider", "ghoul", "skeleton", "scorpion", "imp",
	"gnome", "demon", "succubus", "mimic", "lich", "minotaur", "devil", "shopkeeper", "kobold", "scarab",
	"crystalgolem", "incubus", "vampire", "shadow", "cockatrice", "insectoid", "goatman", "automaton",
	"lichice", "lichfire", "sentrybot", "spellbot", "gyrobot", "dummybot", "bugbear", "dryad", "myconid",
	"salamander", "gremlin", "revenant_skull", "minimimic", "monster_adorcised_weapon", "flame_elemental",
	"hologram", "moth", "earth_elemental", "duck_small" };

// The index of a voxel model used by enemies, checking the file the first time.
bool enemyModel(Package& result, const rapidjson::Value& value, int& index, std::string& error)
{
	if ( !value.IsString() ) { error = "model files must be text"; return false; }
	const std::string file = value.GetString();
	const auto found = std::find(result.enemyModels.begin(), result.enemyModels.end(), file);
	if ( found != result.enemyModels.end() )
	{
		index = static_cast<int>(found - result.enemyModels.begin());
		return true;
	}
	std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> stream(
		result.files.count(file) && file.compare(0, 12, "game/models/") == 0
			? PHYSFS_openRead(("content/" + file).c_str()) : nullptr, PHYSFS_close);
	PHYSFS_uint32 x, y, z;
	if ( !stream || !PHYSFS_readULE32(stream.get(), &x) || !PHYSFS_readULE32(stream.get(), &y)
		|| !PHYSFS_readULE32(stream.get(), &z) || !x || !y || !z || x > 64 || y > 64 || z > 64
		|| PHYSFS_fileLength(stream.get()) != 780 + x * y * z )
	{
		error = "missing or invalid model " + file;
		return false;
	}
	index = static_cast<int>(result.enemyModels.size());
	result.enemyModels.push_back(file);
	result.enemyModelFiles.insert(file);
	return true;
}

// Adds a sound file of the package, checking it, and returns its index.
bool enemySound(Package& result, const rapidjson::Value& value, int& index, std::string& error)
{
	if ( !value.IsString() ) { error = "sound files must be text"; return false; }
	const std::string file = value.GetString();
	const bool ogg = file.size() > 4 && file.compare(file.size() - 4, 4, ".ogg") == 0;
	const bool wav = file.size() > 4 && file.compare(file.size() - 4, 4, ".wav") == 0;
	std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> stream(
		(ogg || wav) && result.files.count(file) && file.compare(0, 11, "game/sound/") == 0
			? PHYSFS_openRead(("content/" + file).c_str()) : nullptr, PHYSFS_close);
	char magic[4] = {};
	if ( !stream || PHYSFS_fileLength(stream.get()) > 4 * 1024 * 1024
		|| PHYSFS_readBytes(stream.get(), magic, 4) != 4 || std::memcmp(magic, ogg ? "OggS" : "RIFF", 4) )
	{
		error = "missing or invalid sound " + file + " (game/sound/*.ogg or .wav, at most 4 MB)";
		return false;
	}
	if ( result.enemySounds.size() >= 4096 ) { error = "too many variant sounds"; return false; }
	index = static_cast<int>(result.enemySounds.size());
	result.enemySounds.push_back(file); // a list's files stay consecutive, so repeats are kept
	return true;
}

// "spot", "idle" and "death" take a file or a list to pick from; a stock sound number takes one file.
bool readEnemySounds(const rapidjson::Value& value, Package& result, EnemyDefinition& enemy, std::string& error)
{
	if ( !value.IsObject() ) { return false; }
	for ( const auto& member : value.GetObject() )
	{
		const std::string key = member.name.GetString();
		int* const first = key == "spot" ? &enemy.spotSound : key == "idle" ? &enemy.idleSound
			: key == "death" ? &enemy.deathSound : nullptr;
		if ( first )
		{
			int& count = key == "spot" ? enemy.spotSounds : key == "idle" ? enemy.idleSounds : enemy.deathSounds;
			const bool list = member.value.IsArray();
			if ( list && (member.value.Empty() || member.value.Size() > 16) ) { return false; }
			count = list ? static_cast<int>(member.value.Size()) : 1;
			for ( int i = 0; i < count; ++i )
			{
				int index = 0;
				if ( !enemySound(result, list ? member.value[i] : member.value, index, error) ) { return false; }
				if ( !i ) { *first = index; }
			}
			continue;
		}
		const int number = std::atoi(key.c_str());
		int index = 0;
		if ( number < 0 || number >= enemySoundBase || std::to_string(number) != key ) { return false; }
		if ( !enemySound(result, member.value, index, error) ) { return false; }
		enemy.replacedSounds[number] = index;
	}
	return true;
}

// The place of a name in one of the species records' lists, or -1.
template<size_t N> int listedName(const char* const (&names)[N], const rapidjson::Value& value)
{
	for ( size_t i = 0; value.IsString() && i < N; ++i )
	{
		if ( !std::strcmp(names[i], value.GetString()) ) { return static_cast<int>(i); }
	}
	return -1;
}

bool knownItemName(const std::string& item)
{
	return !itemCheck || itemCheck(item) || (addedItems && addedItems->count("equipment/" + item));
}

bool triple(const rapidjson::Value& value, float low, float high, float (&out)[3])
{
	if ( !value.IsArray() || value.Size() != 3 ) { return false; }
	for ( int i = 0; i < 3; ++i )
	{
		if ( !value[i].IsNumber() || value[i].GetFloat() < low || value[i].GetFloat() > high ) { return false; }
		out[i] = value[i].GetFloat();
	}
	return true;
}

bool readAdjust(const rapidjson::Value& value, ModelAdjust& adjust)
{
	if ( !value.IsObject() ) { return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		if ( key == "offset" && triple(member->value, -32.f, 32.f, adjust.offset) ) {}
		else if ( key == "scale" && triple(member->value, 0.1f, 8.f, adjust.scale) ) {}
		else { return false; }
	}
	return true;
}

// A limb by its number in the species' list, a humanoid limb's name, or "body".
bool readLimbName(const rapidjson::Value& value, int& limb)
{
	static const char* const names[] = { "torso", "right_leg", "left_leg", "right_arm", "left_arm", "weapon",
		"shield", "cloak", "helmet", "mask" };
	if ( value.IsInt() ) { limb = value.GetInt(); return limb >= 0 && limb < 64; }
	if ( !value.IsString() ) { return false; }
	const std::string name = value.GetString();
	if ( name == "body" ) { limb = -1; return true; }
	for ( int i = 0; i < static_cast<int>(sizeof(names) / sizeof(names[0])); ++i )
	{
		if ( name == names[i] ) { limb = i; return true; }
	}
	return false;
}

bool readEnemy(const rapidjson::Value& doc, Package& result, EnemyDefinition& enemy, std::string& error)
{
	static const std::set<std::string> statNames = {
		"hp", "mp", "str", "dex", "con", "int", "per", "chr", "level", "gold" };
	static const std::set<std::string> slots = {
		"weapon", "offhand", "helmet", "breastplate", "gloves", "boots", "cloak", "ring", "amulet", "mask" };
	for ( const auto& member : doc.GetObject() )
	{
		const std::string key = member.name.GetString();
		const auto& value = member.value;
		bool ok = true;
		if ( key == "version" || key == "id" ) {}
		else if ( key == "base" ) { ok = value.IsString(); if ( ok ) { enemy.base = value.GetString(); } }
		else if ( key == "name" )
		{
			ok = value.IsString() && value.GetStringLength() > 0 && value.GetStringLength() < 64;
			if ( ok ) { enemy.name = value.GetString(); }
		}
		else if ( key == "special" ) { ok = value.IsString(); if ( ok ) { enemy.special = value.GetString(); } }
		else if ( key == "replaces" ) { ok = value.IsString(); if ( ok ) { enemy.replaces = value.GetString(); } }
		else if ( key == "bounce" ) { ok = value.IsBool(); if ( ok ) { enemy.bounce = value.GetBool(); } }
		else if ( key == "footsteps" )
		{
			// In the order of the MONSTER_FOOTSTEP_ numbers.
			static const char* const steps[] = { "none", "stomp", "skeleton", "leather", "boots" };
			ok = false;
			for ( int i = 0; value.IsString() && i < 5; ++i )
			{
				if ( std::string(value.GetString()) == steps[i] ) { enemy.footsteps = i; ok = true; }
			}
		}
		else if ( key == "radius" ) { ok = wholeNumber(value, 1, 7); if ( ok ) { enemy.radius = value.GetInt(); } }
		else if ( key == "size" )
		{
			ok = value.IsNumber() && value.GetDouble() >= 0.5 && value.GetDouble() <= 3.0;
			if ( ok ) { enemy.size = value.GetDouble(); }
		}
		else if ( key == "glow" )
		{
			ok = value.IsArray() && value.Size() == 3;
			for ( int i = 0; ok && i < 3; ++i )
			{
				ok = value[i].IsNumber() && value[i].GetDouble() >= 0.0 && value[i].GetDouble() <= 0.5;
				if ( ok ) { enemy.glow[i] = value[i].GetDouble(); }
			}
		}
		else if ( key == "spawn" )
		{
			ok = value.IsObject();
			if ( ok )
			{
				for ( const auto& roll : value.GetObject() )
				{
					const std::string name = roll.name.GetString();
					if ( name == "percent" && wholeNumber(roll.value, 0, 100) ) { enemy.spawnPercent = roll.value.GetInt(); }
					else if ( name == "min_floor" && wholeNumber(roll.value, 0, 99) ) { enemy.minFloor = roll.value.GetInt(); }
					else { ok = false; }
				}
			}
		}
		else if ( key == "stats" )
		{
			ok = value.IsObject();
			if ( ok )
			{
				for ( const auto& stat : value.GetObject() )
				{
					const std::string name = stat.name.GetString();
					const bool skill = name.compare(0, 6, "skill_") == 0 && std::any_of(std::begin(speciesSkillNames),
						std::end(speciesSkillNames), [&name](const char* known) { return name.substr(6) == known; });
					if ( (statNames.count(name) && wholeNumber(stat.value, -100, 9999))
						|| (skill && wholeNumber(stat.value, 0, 100)) )
					{
						enemy.stats[stat.name.GetString()] = stat.value.GetInt();
					}
					else { ok = false; }
				}
			}
		}
		else if ( key == "equipment" )
		{
			ok = value.IsObject();
			if ( ok )
			{
				for ( const auto& slot : value.GetObject() )
				{
					if ( slots.count(slot.name.GetString()) && slot.value.IsString()
						&& knownItemName(slot.value.GetString()) )
					{
						enemy.equipment[slot.name.GetString()] = slot.value.GetString();
					}
					else { ok = false; }
				}
			}
		}
		else if ( key == "inventory" )
		{
			ok = value.IsArray() && value.Size() <= 20;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				ok = value[i].IsString() && knownItemName(value[i].GetString());
				if ( ok ) { enemy.inventory.push_back(value[i].GetString()); }
			}
		}
		else if ( key == "models" )
		{
			ok = value.IsObject();
			if ( ok )
			{
				for ( const auto& model : value.GetObject() )
				{
					const int number = std::atoi(model.name.GetString());
					int index = 0;
					if ( number <= 0 || std::to_string(number) != model.name.GetString() ) { ok = false; break; }
					if ( !enemyModel(result, model.value, index, error) ) { return false; }
					enemy.models[number] = index;
				}
			}
		}
		else if ( key == "looks" )
		{
			ok = value.IsObject() && value.MemberCount() <= 16;
			for ( auto look = ok ? value.MemberBegin() : value.MemberEnd(); ok && look != value.MemberEnd(); ++look )
			{
				std::map<int, int> models;
				ok = look->value.IsObject();
				for ( auto model = ok ? look->value.MemberBegin() : look->value.MemberEnd(); ok && model != look->value.MemberEnd(); ++model )
				{
					const int number = std::atoi(model->name.GetString());
					int index = 0;
					if ( number <= 0 || std::to_string(number) != model->name.GetString() ) { ok = false; break; }
					if ( !enemyModel(result, model->value, index, error) ) { return false; }
					models[number] = index;
				}
				if ( ok ) { enemy.looks.emplace_back(look->name.GetString(), models); }
			}
		}
		else if ( key == "sex" )
		{
			const std::string sex = value.IsString() ? value.GetString() : "";
			ok = sex == "male" || sex == "female";
			if ( ok ) { enemy.sex = sex == "male" ? 0 : 1; }
		}
		else if ( key == "grave" ) { ok = value.IsBool(); if ( ok ) { enemy.grave = value.GetBool(); } }
		else if ( key == "frames" )
		{
			ok = value.IsObject() && value.MemberCount() == 4 && value.HasMember("idle")
				&& value.HasMember("walk") && value.HasMember("rest") && value.HasMember("attack")
				&& value["attack"].IsArray() && value["attack"].Size() == 5;
			std::vector<const rapidjson::Value*> files;
			if ( ok )
			{
				files.push_back(&value["idle"]);
				files.push_back(&value["walk"]);
				for ( rapidjson::SizeType i = 0; i < 5; ++i ) { files.push_back(&value["attack"][i]); }
				files.push_back(&value["rest"]);
			}
			for ( const auto* file : files )
			{
				int index = 0;
				if ( !enemyModel(result, *file, index, error) ) { return false; }
				enemy.frames.push_back(index);
			}
		}
		else if ( key == "parts" )
		{
			ok = value.IsObject() && value.MemberCount() == enemyParts;
			for ( int i = 0; ok && i < enemyParts; ++i )
			{
				const auto part = value.FindMember(enemyPartNames[i]);
				int index = 0;
				if ( part == value.MemberEnd() ) { ok = false; break; }
				if ( !enemyModel(result, part->value, index, error) ) { return false; }
				enemy.parts.push_back(index);
			}
		}
		else if ( key == "adjust" )
		{
			ok = value.IsObject();
			for ( auto part = ok ? value.MemberBegin() : value.MemberEnd(); ok && part != value.MemberEnd(); ++part )
			{
				const std::string name = part->name.GetString();
				const int number = std::atoi(name.c_str());
				ok = ((number > 0 && std::to_string(number) == name) || name == "helmet" || name == "mask"
					|| std::find(std::begin(enemyPartNames), std::end(enemyPartNames), name) != std::end(enemyPartNames))
					&& readAdjust(part->value, enemy.adjust[name]);
			}
		}
		else if ( key == "walk" )
		{
			ok = value.IsObject();
			for ( auto step = ok ? value.MemberBegin() : value.MemberEnd(); ok && step != value.MemberEnd(); ++step )
			{
				const std::string name = step->name.GetString();
				ok = (name == "speed" || name == "swing") && step->value.IsNumber()
					&& step->value.GetDouble() >= 0.1 && step->value.GetDouble() <= 4.0;
				if ( ok ) { (name == "speed" ? enemy.walkSpeed : enemy.walkSwing) = step->value.GetDouble(); }
			}
		}
		else if ( key == "remove" )
		{
			ok = value.IsArray() && value.Size() <= 64;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				int limb = 0;
				ok = readLimbName(value[i], limb);
				if ( ok ) { enemy.removed.insert(limb); }
			}
		}
		else if ( key == "attach" )
		{
			ok = value.IsArray() && value.Size() <= 16;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				const auto& entry = value[i];
				ok = entry.IsObject() && entry.HasMember("to") && entry.HasMember("model");
				if ( !ok ) { break; }
				EnemyAttachment attachment;
				rapidjson::Document fit;
				fit.SetObject();
				for ( const auto& member : entry.GetObject() )
				{
					const std::string name = member.name.GetString();
					if ( name == "to" ) { ok = ok && readLimbName(member.value, attachment.limb); }
					else if ( name == "offset" || name == "scale" )
					{
						fit.AddMember(rapidjson::Value(name.c_str(), fit.GetAllocator()),
							rapidjson::Value(member.value, fit.GetAllocator()), fit.GetAllocator());
					}
					else if ( name != "model" ) { ok = false; }
				}
				if ( ok && fit.MemberCount() ) { ok = readAdjust(fit, attachment.fit); }
				if ( !ok ) { break; }
				if ( !enemyModel(result, entry["model"], attachment.model, error) ) { return false; }
				enemy.attachments.push_back(attachment);
			}
		}
		else if ( key == "mounts" )
		{
			if ( !readMounts(value, enemy.mounts, error) ) { return false; }
			ok = true;
		}
		else if ( key == "poses" )
		{
			if ( !readPoses(value, enemy.poses, error) ) { return false; }
			ok = true;
		}
		else if ( key == "smite_weak" || key == "boss" )
		{
			ok = value.IsBool();
			if ( ok ) { (key == "boss" ? enemy.boss : enemy.smiteWeak) = value.GetBool(); }
		}
		else if ( key == "sight" ) { ok = wholeNumber(value, 0, 4096); if ( ok ) { enemy.sight = value.GetInt(); } }
		else if ( key == "charm_difficulty" )
		{
			ok = wholeNumber(value, 0, 666);
			if ( ok ) { enemy.charmDifficulty = value.GetInt(); }
		}
		else if ( key == "immune" || key == "spell_immune" )
		{
			const bool spells = key == "spell_immune";
			ok = value.IsArray() && value.Size() <= 256;
			(spells ? enemy.ownSpellImmunities : enemy.ownImmunities) = true;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				const int number = spells ? listedName(speciesSpellNames, value[i]) : listedName(speciesEffectNames, value[i]);
				ok = number >= 0;
				if ( !ok ) { break; }
				if ( spells ) { enemy.spellImmune |= 1u << number; }
				else { enemy.immune.insert(number); }
			}
		}
		else if ( key == "damage_taken" )
		{
			ok = value.IsObject();
			for ( auto taken = ok ? value.MemberBegin() : value.MemberEnd(); ok && taken != value.MemberEnd(); ++taken )
			{
				const int type = listedName(speciesDamageNames, taken->name);
				ok = type >= 0 && taken->value.IsNumber() && taken->value.GetDouble() >= 0.0
					&& taken->value.GetDouble() <= 10.0;
				if ( ok ) { enemy.damageTaken[type] = taken->value.GetDouble(); }
			}
		}
		else if ( key == "xp" )
		{
			ok = value.IsObject();
			for ( auto rule = ok ? value.MemberBegin() : value.MemberEnd(); ok && rule != value.MemberEnd(); ++rule )
			{
				const std::string name = rule->name.GetString();
				const bool number = name == "kill" || name == "extra";
				ok = number ? wholeNumber(rule->value, 0, 100000)
					: (name == "no_kill_xp" || name == "no_follower_xp" || name == "no_victor_xp") && rule->value.IsBool();
				if ( ok ) { enemy.xp[name] = number ? rule->value.GetInt() : rule->value.GetBool(); }
			}
		}
		else if ( key == "loot" )
		{
			ok = value.IsArray() && value.Size() <= 16;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				const auto& entry = value[i];
				ok = entry.IsObject() && entry.HasMember("items") && entry["items"].IsArray()
					&& !entry["items"].Empty() && entry["items"].Size() <= 32
					&& entry.MemberCount() == (entry.HasMember("percent") ? 2u : 1u);
				if ( !ok ) { break; }
				EnemyDrop drop;
				for ( const auto& item : entry["items"].GetArray() )
				{
					ok = ok && item.IsString() && knownItemName(item.GetString());
					if ( ok ) { drop.items.push_back(item.GetString()); }
				}
				if ( entry.HasMember("percent") )
				{
					const double permille = entry["percent"].IsNumber() ? entry["percent"].GetDouble() * 10 : -1;
					ok = ok && permille >= 0 && permille <= 1000 && permille == static_cast<int>(permille);
					if ( ok ) { drop.permille = static_cast<int>(permille); }
				}
				enemy.loot.push_back(std::move(drop));
			}
		}
		else if ( key == "sounds" )
		{
			if ( !readEnemySounds(value, result, enemy, error) )
			{
				if ( error.empty() ) { error = "invalid sounds"; }
				return false;
			}
			ok = true;
		}
		else { ok = false; }
		if ( !ok ) { error = "invalid " + key; return false; }
	}
	if ( !speciesNames.count(enemy.base) ) { error = "base needs a stock species name"; return false; }
	if ( !enemy.parts.empty() && enemy.base != "skeleton" && enemy.base != "shadow" )
	{
		error = "parts are only for skeleton and shadow bases";
		return false;
	}
	if ( !enemy.frames.empty() && enemy.base != "ghoul" )
	{
		error = "frames are only for the ghoul base";
		return false;
	}
	if ( enemy.grave && enemy.frames.empty() )
	{
		error = "grave needs frames";
		return false;
	}
	return true;
}

// A replacement for a stock species' record. Its sprites stay the built-in ones.
bool speciesStat(const std::string& name)
{
	return std::find(std::begin(speciesStatNames), std::end(speciesStatNames), name) != std::end(speciesStatNames);
}

// Spotting and idle sound numbers, with optional named variants of them.
bool validSounds(const rapidjson::Value& value, bool variants)
{
	if ( !value.IsObject() ) { return false; }
	for ( auto member = value.MemberBegin(); member != value.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const bool ok = key == "spot" || key == "idle" ? wholeNumber(member->value, -1, 100000)
			: key == "spot_count" || key == "idle_count" ? wholeNumber(member->value, 1, 100)
			: variants && validSounds(member->value, false);
		if ( !ok ) { return false; }
	}
	return true;
}

// A list of gib groups: "count" or "models" (one model number or "self" each).
bool validGibs(const rapidjson::Value& groups)
{
	if ( !groups.IsArray() || groups.Size() > 16 ) { return false; }
	const auto model = [](const rapidjson::Value& value)
	{
		return wholeNumber(value, 0, 100000) || (value.IsString() && std::string(value.GetString()) == "self")
			|| (value.IsObject() && value.MemberCount() == 1 && value.HasMember("offset") && wholeNumber(value["offset"], 0, 1000));
	};
	for ( const auto& group : groups.GetArray() )
	{
		if ( !group.IsObject() || group.HasMember("count") == group.HasMember("models") ) { return false; }
		for ( auto member = group.MemberBegin(); member != group.MemberEnd(); ++member )
		{
			const std::string key = member->name.GetString();
			const rapidjson::Value& value = member->value;
			bool ok = key == "count" ? wholeNumber(value, 1, 40) : key == "model" ? model(value)
				: key == "poof" || key == "level_pitch" ? value.IsBool()
				: key == "models" && value.IsArray() && value.Size() >= 1 && value.Size() <= 40;
			if ( ok && key == "models" )
			{
				for ( const auto& each : value.GetArray() ) { ok = ok && model(each); }
			}
			if ( !ok ) { return false; }
		}
	}
	return true;
}

bool validDeath(const rapidjson::Value& death)
{
	if ( !death.IsObject() || !death.HasMember("gibs") ) { return false; }
	for ( auto member = death.MemberBegin(); member != death.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& value = member->value;
		bool ok = false;
		if ( key == "gibs" ) { ok = validGibs(value); }
		else if ( key == "variants" || key == "blood_by_skin" )
		{
			ok = value.IsObject();
			for ( auto entry = ok ? value.MemberBegin() : value.MemberEnd(); ok && entry != value.MemberEnd(); ++entry )
			{
				ok = key == "variants" ? validGibs(entry->value) : wholeNumber(entry->value, 0, 100000);
			}
		}
		else if ( key == "blood" ) { ok = value.IsBool() || wholeNumber(value, 0, 100000); }
		else if ( key == "leaf_pile" ) { ok = value.IsBool(); }
		else if ( key == "sound_everyone" ) { ok = wholeNumber(value, 0, 100000); }
		else if ( key == "smoke" ) { ok = value.IsNumber() && value.GetDouble() > 0.0 && value.GetDouble() <= 8.0; }
		else if ( key == "splinters" )
		{
			ok = value.IsObject() && value.MemberCount() == 2 && value.HasMember("count") && value.HasMember("model")
				&& wholeNumber(value["count"], 1, 40) && wholeNumber(value["model"], 0, 100000);
		}
		else if ( key == "sound" || key == "also_sound" || key == "arachnophobia_sound" )
		{
			ok = value.IsArray() && value.Size() == 3 && wholeNumber(value[0], 0, 100000) && wholeNumber(value[1], 1, 100)
				&& wholeNumber(value[2], 0, 255);
		}
		if ( !ok ) { return false; }
	}
	return true;
}

// "name", "plural" and "injury", each a language line or the text itself.
bool validNames(const rapidjson::Value& names, bool top)
{
	if ( !names.IsObject() ) { return false; }
	for ( auto member = names.MemberBegin(); member != names.MemberEnd(); ++member )
	{
		const std::string key = member->name.GetString();
		const rapidjson::Value& value = member->value;
		const bool ok = key == "name" || key == "plural" || key == "injury" || key == "obituary"
			? wholeNumber(value, 0, 100000) || (value.IsString() && value.GetStringLength() > 0 && value.GetStringLength() < 64)
			: key == "arachnophobia" && top && validNames(value, false);
		if ( !ok ) { return false; }
	}
	return true;
}

bool validSpecies(const rapidjson::Value& record, bool inRoll, std::string& error)
{
	for ( const auto& member : record.GetObject() )
	{
		const std::string key = member.name.GetString();
		const auto& value = member.value;
		bool ok = false;
		if ( speciesStat(key) )
		{
			ok = wholeNumber(value, -1000, 100000) || (value.IsString() && speciesStat(value.GetString()));
		}
		else if ( key.compare(0, 6, "skill_") == 0 )
		{
			ok = wholeNumber(value, 0, 100) && std::find(std::begin(speciesSkillNames), std::end(speciesSkillNames),
				key.substr(6)) != std::end(speciesSkillNames);
		}
		else if ( key.compare(0, 5, "slot_") == 0 )
		{
			std::string slot = key.substr(5);
			if ( slot.size() > 7 && slot.compare(slot.size() - 7, 7, "_chance") == 0 ) { slot.resize(slot.size() - 7); }
			ok = wholeNumber(value, 0, 100) && std::find(std::begin(speciesSlotNames), std::end(speciesSlotNames),
				slot) != std::end(speciesSlotNames);
		}
		else if ( inRoll ) {} // a roll only changes numbers
		else if ( key == "version" || key == "id" || key == "sprites" ) { ok = true; }
		else if ( key == "sounds" ) { ok = validSounds(value, true); }
		else if ( key == "death" ) { ok = validDeath(value); }
		else if ( key == "names" ) { ok = validNames(value, true); }
		else if ( key == "wields_any_class" || key == "wants_class_items" || key == "wants_wielded_items" ) { ok = value.IsBool(); }
		else if ( key == "wields" || key == "wears_no" )
		{
			ok = value.IsArray() && value.Size() <= 64 && std::all_of(value.Begin(), value.End(),
				[](const rapidjson::Value& name) { return name.IsString() && name.GetStringLength() < 64; });
		}
		else if ( key == "never_hostile" || key == "hostile_to_players" ) { ok = value.IsBool(); }
		else if ( key == "calmed_by_masks" )
		{
			ok = value.IsArray() && value.Size() <= 16 && std::all_of(value.Begin(), value.End(),
				[](const rapidjson::Value& mask) { return mask.IsString() && mask.GetStringLength() < 64; });
		}
		else if ( key == "player_race" )
		{
			ok = value.IsObject();
			for ( auto entry = ok ? value.MemberBegin() : value.MemberEnd(); ok && entry != value.MemberEnd(); ++entry )
			{
				const std::string part = entry->name.GetString();
				if ( part == "humans_hostile" ) { ok = entry->value.IsBool(); continue; }
				ok = (part == "spares" || part == "attacks" || part == "friends" || part == "not_friends"
					|| part == "friends_if_allied")
					&& entry->value.IsArray() && std::all_of(entry->value.Begin(), entry->value.End(), [](const rapidjson::Value& other)
					{
						return other.IsString() && speciesNames.count(other.GetString());
					});
			}
		}
		else if ( key == "charm_difficulty" ) { ok = wholeNumber(value, 0, 666); }
		else if ( key == "polymorph_into" || key == "equips_items" ) { ok = value.IsBool(); }
		else if ( key == "spell_immune" )
		{
			ok = value.IsArray() && std::all_of(value.Begin(), value.End(), [](const rapidjson::Value& name)
			{
				return name.IsString() && std::any_of(std::begin(speciesSpellNames), std::end(speciesSpellNames),
					[&name](const char* known) { return !strcmp(known, name.GetString()); });
			});
		}
		else if ( key == "inventory_drop_one_in" ) { ok = wholeNumber(value, 0, 1000); }
		else if ( key == "attack_poses" ) { ok = Attacks::parse(value, nullptr); }
		else if ( key == "tactics" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				const rapidjson::Value& entry = member.value;
				const std::string text = entry.IsString() ? entry.GetString() : "";
				if ( name == "hunts_players" ) { return text == "always" || text == "between_specials"; }
				if ( name == "retreat" ) { return text == "always" || text == "never"; }
				if ( name == "backs_away" ) { return text == "never" || text == "not_during_special"; }
				if ( name == "presses_webbed" || name == "circles"
					|| name == "smashes"
					|| name == "spares_obstacles"
					|| name == "ignores_furniture"
					|| name == "quiet"
					|| name == "flies_after_leader"
					|| name == "follows_closely" ) { return entry.IsBool(); }
				if ( name == "brave_when_led" ) { return !text.empty() && text.size() < 64; }
				if ( name == "chase_distance" ) { return wholeNumber(entry, 1, 4096); }
				return (name == "any_range_stances" || name == "no_melee_stances") && entry.IsArray() && entry.Size() <= 16
					&& std::all_of(entry.Begin(), entry.End(), [](const rapidjson::Value& stance)
					{
						return stance.IsString() && stance.GetStringLength() < 32;
					});
			});
		}
		else if ( key == "senses" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				const rapidjson::Value& entry = member.value;
				if ( name == "looks" )
				{
					return entry.IsString() && (!strcmp(entry.GetString(), "never") || !strcmp(entry.GetString(), "when_led"));
				}
				if ( name == "light_bonus" ) { return wholeNumber(entry, -1000, 1000); }
				if ( name == "wander_radius" ) { return wholeNumber(entry, 1, 128); }
				return (name == "sees_in_dark" || name == "wide_view" || name == "bodies_block_sight"
					|| name == "conspicuous" || name == "quarter_turns" || name == "short_rests") && entry.IsBool();
			});
		}
		else if ( key == "looting" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				return member.value.IsBool() && (name == "recycles" || name == "devours" || name == "hoards" || name == "replaces_cursed" || name == "wants_jewels_unled" || name == "takes_offered" || name == "carries_one" || name == "keeps_hats");
			});
		}
		else if ( key == "follower" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				if ( name == "tier" ) { return wholeNumber(member.value, 0, 3); }
				if ( name == "not_by" || name == "leads" )
				{
					return member.value.IsArray() && member.value.Size() <= 64
						&& std::all_of(member.value.Begin(), member.value.End(), [](const rapidjson::Value& species)
						{
							return species.IsString() && species.GetStringLength() < 64;
						});
				}
				return (name == "takes_food" || name == "uses_world" || name == "takes_items" || name == "joins_legends"
					|| name == "joins_friends" || name == "charmed_by_rose" || name == "uncounted" || name == "leads_any_friend")
					&& member.value.IsBool();
			});
		}
		else if ( key == "windup_dex" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				return (name == "melee1" || name == "melee2" || name == "melee3") && wholeNumber(member.value, -100, 100);
			});
		}
		else if ( key == "shooting" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				if ( name == "distance" )
				{
					return wholeNumber(member.value, 1, 4096)
						|| (member.value.IsString() && !strcmp(member.value.GetString(), "sight"));
				}
				return name == "variants" && member.value.IsObject() && std::all_of(member.value.MemberBegin(),
					member.value.MemberEnd(), [](const auto& variant)
				{
					const rapidjson::Value& range = variant.value;
					return range.IsObject() && range.HasMember("distance") && wholeNumber(range["distance"], 1, 4096)
						&& (!range.HasMember("strafing_distance") || wholeNumber(range["strafing_distance"], 1, 4096));
				});
			});
		}
		else if ( key == "weapon_switching" )
		{
			ok = value.IsObject() && std::all_of(value.MemberBegin(), value.MemberEnd(), [](const auto& member)
			{
				const std::string name = member.name.GetString();
				return name == "ranged" || name == "keeps_spellbook" ? member.value.IsBool()
					: (name == "stows" || name == "unless_named") && member.value.IsString()
						&& member.value.GetStringLength() < 64;
			});
		}
		else if ( key == "water_walking" || key == "lava_walking" )
		{
			ok = value.IsBool() || (value.IsArray() && value.Size() <= 32 && std::all_of(value.Begin(), value.End(),
				[](const rapidjson::Value& skin) { return skin.IsString() && skin.GetStringLength() < 64; }));
		}
		else if ( key == "female_model" ) { ok = wholeNumber(value, 1, 100000); }
		else if ( key == "player_head" )
		{
			auto model = [](const rapidjson::Value& number) { return wholeNumber(number, 1, 100000); };
			auto models = [&model](const rapidjson::Value& list)
			{
				return model(list) || (list.IsArray() && !list.Empty() && list.Size() <= 64 && std::all_of(list.Begin(), list.End(), model));
			};
			ok = value.IsObject() && value.HasMember("male");
			for ( auto entry = value.IsObject() ? value.MemberBegin() : rapidjson::Value::ConstMemberIterator(); ok && entry != value.MemberEnd(); ++entry )
			{
				const std::string name = entry->name.GetString();
				const rapidjson::Value& field = entry->value;
				if ( name == "male" || name == "female" || name == "also" ) { ok = models(field); }
				else if ( name == "filtered" ) { ok = model(field); }
				else if ( name == "frames" )
				{
					ok = field.IsArray() && field.Size() <= 16 && std::all_of(field.Begin(), field.End(), [&model](const rapidjson::Value& frame)
					{
						return frame.IsObject() && frame.MemberCount() == 2 && frame.HasMember("below") && wholeNumber(frame["below"], 1, 100000)
							&& frame.HasMember("model") && model(frame["model"]);
					});
				}
				else if ( name == "while" )
				{
					ok = field.IsArray() && field.Size() <= 16 && std::all_of(field.Begin(), field.End(), [&model](const rapidjson::Value& state)
					{
						return state.IsObject() && state.MemberCount() == 3u + state.HasMember("female")
							&& state.HasMember("effect") && state["effect"].IsString()
							&& std::any_of(std::begin(speciesEffectNames), std::end(speciesEffectNames),
								[&state](const char* known) { return std::string(known) == state["effect"].GetString(); })
							&& state.HasMember("strength") && state["strength"].IsArray() && state["strength"].Size() <= 32
							&& std::all_of(state["strength"].Begin(), state["strength"].End(),
								[](const rapidjson::Value& strength) { return wholeNumber(strength, 1, 255); })
							&& state.HasMember("male") && model(state["male"]) && (!state.HasMember("female") || model(state["female"]));
					});
				}
				else { ok = false; }
			}
		}
		else if ( key == "smite_weak" || key == "boss" ) { ok = value.IsBool(); }
		else if ( key == "walks_through" || key == "walks_through_unallied" )
		{
			ok = value.IsArray() && value.Size() <= 64 && std::all_of(value.Begin(), value.End(),
				[](const rapidjson::Value& name) { return name.IsString(); });
		}
		else if ( key == "ally_gear" )
		{
			ok = value.IsObject();
			for ( auto it = ok ? value.MemberBegin() : decltype(value.MemberBegin())(); ok && it != value.MemberEnd(); ++it )
			{
				const std::string name = it->name.GetString();
				if ( name == "ranged_drinks" )
				{
					ok = it->value.IsArray() && it->value.Size() <= 64 && std::all_of(it->value.Begin(), it->value.End(),
						[](const rapidjson::Value& item) { return item.IsString(); });
				}
				else
				{
					ok = (name == "hats" || name == "helms" || name == "gloves" || name == "breastplates" || name == "hoods"
						|| name == "ranged_throws") && it->value.IsBool();
				}
			}
		}
		else if ( key == "traits" )
		{
			ok = value.IsArray() && value.Size() <= 16 && std::all_of(value.Begin(), value.End(), [](const rapidjson::Value& name)
			{
				return name.IsString() && std::any_of(std::begin(speciesTraitNames), std::end(speciesTraitNames),
					[&name](const char* known) { return std::string(known) == name.GetString(); });
			});
		}
		else if ( key == "collision" )
		{
			ok = value.IsArray() && value.Size() <= 16 && std::all_of(value.Begin(), value.End(), [](const rapidjson::Value& name)
			{
				return name.IsString() && std::any_of(std::begin(speciesCollisionNames), std::end(speciesCollisionNames),
					[&name](const char* known) { return std::string(known) == name.GetString(); });
			});
		}
		else if ( key == "immune" )
		{
			ok = value.IsArray() && value.Size() <= 256;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				ok = value[i].IsString() && std::any_of(std::begin(speciesEffectNames), std::end(speciesEffectNames),
					[&](const char* name) { return std::string(name) == value[i].GetString(); });
			}
		}
		else if ( key == "ranks" )
		{
			ok = value.IsArray() && value.Size() == 4;
			for ( rapidjson::SizeType rank = 0; ok && rank < value.Size(); ++rank )
			{
				ok = value[rank].IsObject();
				for ( auto stat = ok ? value[rank].MemberBegin() : value[rank].MemberEnd(); ok && stat != value[rank].MemberEnd(); ++stat )
				{
					const std::string name = stat->name.GetString();
					ok = (name == "level" || name == "hp" || name == "con" || name == "per") && wholeNumber(stat->value, 0, 100000);
				}
			}
		}
		else if ( key == "xp" )
		{
			ok = value.IsObject();
			for ( auto rule = ok ? value.MemberBegin() : value.MemberEnd(); ok && rule != value.MemberEnd(); ++rule )
			{
				const std::string name = rule->name.GetString();
				ok = name == "kill" || name == "extra" ? wholeNumber(rule->value, 0, 100000)
					: (name == "no_kill_xp" || name == "no_follower_xp" || name == "no_victor_xp") && rule->value.IsBool();
			}
		}
		else if ( key == "sleep" )
		{
			ok = value.IsObject() && value.MemberCount() == 3 && value.HasMember("one_in") && value.HasMember("turns")
				&& value.HasMember("extra") && wholeNumber(value["one_in"], 0, 100000) && wholeNumber(value["turns"], 0, 100000)
				&& wholeNumber(value["extra"], 1, 100000);
		}
		else if ( key == "models" )
		{
			ok = value.IsArray() && value.Size() <= 256;
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i ) { ok = wholeNumber(value[i], 1, 100000); }
		}
		else if ( key == "enemies" || key == "allies" )
		{
			ok = value.IsArray();
			for ( rapidjson::SizeType i = 0; ok && i < value.Size(); ++i )
			{
				ok = value[i].IsString() && (speciesNames.count(value[i].GetString())
					|| std::string(value[i].GetString()) == "crab");
			}
		}
		else if ( key == "sight" ) { ok = wholeNumber(value, 0, 4096); }
		else if ( key == "blood" )
		{
			ok = value.IsString() && std::find(std::begin(speciesBloodNames), std::end(speciesBloodNames),
				std::string(value.GetString())) != std::end(speciesBloodNames);
		}
		else if ( key == "damage_taken" )
		{
			ok = value.IsObject();
			if ( ok )
			{
				for ( auto taken = value.MemberBegin(); taken != value.MemberEnd(); ++taken )
				{
					ok = ok && taken->value.IsNumber() && taken->value.GetDouble() >= 0.0 && taken->value.GetDouble() <= 10.0
						&& std::find(std::begin(speciesDamageNames), std::end(speciesDamageNames),
							std::string(taken->name.GetString())) != std::end(speciesDamageNames);
				}
			}
		}
		else if ( key == "sex" )
		{
			ok = value.IsString() && (std::string(value.GetString()) == "male"
				|| std::string(value.GetString()) == "female" || std::string(value.GetString()) == "random");
		}
		else if ( key == "appearance" )
		{
			ok = wholeNumber(value, 0, 100000) || (value.IsString() && std::string(value.GetString()) == "random")
				|| (value.IsObject() && value.MemberCount() == 1 && value.HasMember("below")
					&& wholeNumber(value["below"], 1, 100000));
		}
		else if ( key == "name" ) { ok = value.IsString() && value.GetStringLength() < 64; }
		else if ( key == "keep_type" || key == "clear_inventory" || key == "clear_followers" || key == "levitating" )
		{
			ok = value.IsTrue();
		}
		else if ( key == "tinkering_status" ) { ok = value.IsString() && std::string(value.GetString()) == "decrepit"; }
		else if ( key == "roll" )
		{
			ok = value.IsObject() && value.MemberCount() == 4 && value.HasMember("sides") && value.HasMember("under")
				&& value.HasMember("then") && value.HasMember("else") && wholeNumber(value["sides"], 1, 1000)
				&& wholeNumber(value["under"], 0, 1000) && value["then"].IsObject() && value["else"].IsObject();
			if ( ok && (!validSpecies(value["then"], true, error) || !validSpecies(value["else"], true, error)) )
			{
				return false;
			}
		}
		if ( !ok ) { error = "invalid " + key; return false; }
	}
	return true;
}

bool loadSpecies(const Package& result, std::string& error)
{
	for ( const auto& entry : result.definitions )
	{
		if ( entry.first.compare(0, 8, "species/") ) { continue; }
		rapidjson::Document doc;
		doc.Parse(entry.second.c_str());
		const std::string species = entry.first.substr(8);
		if ( !speciesNames.count(species) && species != "crab" ) { error = entry.first + " needs a stock species name"; return false; }
		if ( !validSpecies(doc, false, error) ) { error = entry.first + " " + error; return false; }
	}
	return true;
}

// Replacements for the stock attack poses.
bool loadAnimations(Package& result, std::string& error)
{
	for ( const auto& entry : result.definitions )
	{
		if ( entry.first.compare(0, 11, "animations/") ) { continue; }
		rapidjson::Document doc;
		doc.Parse(entry.second.c_str());
		if ( entry.first != "animations/humanoid" ) { error = entry.first + ": the only animation set is humanoid"; return false; }
		if ( doc.MemberCount() != 3 || !doc.HasMember("poses") ) { error = entry.first + " needs poses"; return false; }
		if ( !readPoses(doc["poses"], result.poses, error) ) { error = entry.first + " " + error; return false; }
	}
	return true;
}

// Replacements for the stock limb attachments.
bool loadBodies(Package& result, std::string& error)
{
	for ( const auto& entry : result.definitions )
	{
		if ( entry.first.compare(0, 7, "bodies/") ) { continue; }
		const std::string species = entry.first.substr(7);
		rapidjson::Document doc;
		doc.Parse(entry.second.c_str());
		// crab is the spider's body under the arachnophobia filter.
		if ( !speciesNames.count(species) && species != "crab" ) { error = entry.first + " needs a stock species name"; return false; }
		const unsigned parts = doc.HasMember("mounts") + doc.HasMember("limbs") + doc.HasMember("motion") + doc.HasMember("rig")
			+ doc.HasMember("headgear") + doc.HasMember("held")
			+ doc.HasMember("models");
		if ( !parts || doc.MemberCount() != 2 + parts ) { error = entry.first + " needs mounts, limbs, motion, rig, headgear, held or models"; return false; }
		if ( (doc.HasMember("mounts") && !readMounts(doc["mounts"], result.mounts[species], error))
			|| (doc.HasMember("limbs") && !readLimbs(doc["limbs"], result.limbs[species], error))
			|| (doc.HasMember("motion") && !readMotion(doc["motion"], result.motions[species], error))
			|| (doc.HasMember("rig") && !readRig(doc["rig"], result.rigs[species], error))
			|| (doc.HasMember("headgear") && !readHeadgear(doc["headgear"], result.headgear[species], error))
			|| (doc.HasMember("held") && !readHeld(doc["held"], result.held[species], error))
			|| (doc.HasMember("models") && !readModels(doc["models"], result.models[species], error)) )
		{
			error = entry.first + " " + error;
			return false;
		}
	}
	return true;
}

// Which props to draw otherwise, and where. See docs/ABILITIES.md.
bool readPropSkins(const rapidjson::Document& doc, Package& result, std::string& error)
{
	if ( !checkMembers(doc, { "floors", "camp_radius", "camp_pieces", "camp_anchors", "keep_pieces", "skins" }, {}, error) ) { return false; }
	PropSkinRules& rules = result.propSkins;
	const auto names = [&](const rapidjson::Value& list, std::set<std::string>& out) {
		if ( !list.IsArray() || list.Size() > 64 ) { return false; }
		for ( const auto& name : list.GetArray() )
		{
			if ( !name.IsString() || !name.GetStringLength() ) { return false; }
			out.insert(name.GetString());
		}
		return true;
	};
	const auto& floors = doc["floors"];
	const auto& skins = doc["skins"];
	if ( !floors.IsArray() || floors.Size() > 100 || !wholeNumber(doc["camp_radius"], 0, 32)
		|| !names(doc["camp_pieces"], rules.campPieces) || !names(doc["camp_anchors"], rules.campAnchors)
		|| !names(doc["keep_pieces"], rules.keepPieces) || !skins.IsArray() || skins.Size() > 128 )
	{
		error = "has an invalid floor, camp or skin list";
		return false;
	}
	for ( const auto& floor : floors.GetArray() )
	{
		if ( !wholeNumber(floor, 0, 100) ) { error = "floors must be from 0 to 100"; return false; }
		rules.floors.insert(floor.GetInt());
	}
	rules.campRadius = doc["camp_radius"].GetInt();
	for ( const auto& entry : skins.GetArray() )
	{
		PropSkinRules::Skin skin;
		if ( !entry.IsObject() || entry.MemberCount() != 3 || !entry.HasMember("prop") || !entry["prop"].IsString()
			|| !entry.HasMember("where") || !(entry["where"] == "camp" || entry["where"] == "floor")
			|| !entry.HasMember("variants") || !entry["variants"].IsArray() || !entry["variants"].Size()
			|| entry["variants"].Size() > 16 )
		{
			error = "each skin needs prop, where (camp or floor) and variants";
			return false;
		}
		skin.prop = entry["prop"].GetString();
		skin.camp = entry["where"] == "camp";
		for ( const auto& choice : entry["variants"].GetArray() )
		{
			PropSkinRules::Variant variant;
			if ( !choice.IsObject() || !choice.HasMember("weight") || !wholeNumber(choice["weight"], 1, 1000)
				|| choice.MemberCount() != (choice.HasMember("model") ? 2u : 1u) )
			{
				error = "each variant needs a weight from 1 to 1000 and at most a model";
				return false;
			}
			variant.weight = choice["weight"].GetInt();
			if ( choice.HasMember("model") )
			{
				variant.model = choice["model"].IsString() ? choice["model"].GetString() : "";
				if ( variant.model.compare(0, 18, "game/models/skins/") || !result.files.count(variant.model) )
				{
					error = "names a skin model that is not in game/models/skins";
					return false;
				}
			}
			skin.variants.push_back(std::move(variant));
		}
		rules.skins.push_back(std::move(skin));
	}
	return true;
}

bool loadPropSkins(Package& result, std::string& error)
{
	const auto entry = result.definitions.find("dungeons/prop_skins");
	if ( entry == result.definitions.end() ) { return true; }
	rapidjson::Document doc;
	doc.Parse(entry->second.c_str());
	if ( readPropSkins(doc, result, error) ) { return true; }
	error = "dungeons/prop_skins " + error;
	return false;
}

bool loadEnemies(Package& result, std::string& error)
{
	// definitions is sorted by category/id, so every peer numbers them alike.
	for ( const auto& entry : result.definitions )
	{
		if ( entry.first.compare(0, 8, "enemies/") ) { continue; }
		rapidjson::Document doc;
		doc.Parse(entry.second.c_str());
		EnemyDefinition enemy;
		enemy.id = entry.first.substr(8);
		if ( speciesNames.count(enemy.id) ) { error = entry.first + " cannot use a stock species name"; return false; }
		if ( !readEnemy(doc, result, enemy, error) ) { error = entry.first + " " + error; return false; }
		result.enemies.push_back(std::move(enemy));
	}
	return true;
}

bool readDefinition(const std::string& path, const std::string& category, const std::string& id,
	Package& result, std::string& error)
{
	const auto key = category + "/" + id;
	if ( !result.definitions.emplace(key, "").second )
	{
		error = "Duplicate definition " + key;
		return false;
	}
	rapidjson::Document doc;
	result.definitionKeys.emplace(path, key);
	if ( !readObject("content/" + path, doc, error, &result.definitions.at(key)) ) { return false; }
	if ( !versionOne(doc) || !doc.HasMember("id") || doc["id"] != id.c_str() )
	{
		error = path + " expected version 1 and matching id";
		return false;
	}
	bool ok = true;
	if ( category == "classes" || category == "equipment" || category == "sets" || category == "loot"
		|| category == "spells" || category == "effects" || category == "enemies"
		|| category == "species" || category == "animations"
		|| category == "bodies" || key == "dungeons/prop_skins" )
	{
		// read once every file is known
	}
	else if ( key == "items/scroll_magicmapping" )
	{
		Fields fields(doc, error);
		fields.integer("scroll_magic_mapping_base_radius", result.mappingBase, 0, 46340, true);
		fields.integer("scroll_magic_mapping_radius_per_beatitude", result.mappingBonus, 0, 46340, true);
		ok = fields.complete();
	}
	else if ( key == "items/potion_duplication" )
	{
		Fields fields(doc, error);
		fields.integer("potency_percent", result.duplicatePotency, 1, 100);
		fields.integer("potency_percent_per_skill", result.duplicatePotencyPerSkill, 0, 100);
		ok = fields.complete();
	}
	else if ( key == "dungeons/floor_rules" )
	{
		ok = readFloorRules(doc, result, error);
	}
	else if ( key == "progression/tinkering" )
	{
		Fields fields(doc, error);
		fields.integer("learn_rate_percent", result.tinkeringRate, 100, 1000);
		fields.integer("novice_chance_percent", result.tinkeringNovice, 0, 100);
		ok = fields.complete();
	}
	else if ( key == "progression/class_choice" )
	{
		ok = checkMembers(doc, { "base_classes" }, {}, error);
		if ( ok && !doc["base_classes"].IsBool() ) { error = "base_classes must be true or false"; ok = false; }
		if ( ok ) { result.baseClasses = doc["base_classes"].GetBool(); }
	}
	else if ( key == "abilities/rally" )
	{
		if ( !readOwner(doc, id, result) ) { error = path + " expected a class"; return false; }
		Fields fields(doc, error, 3);
		fields.integer("captain_rally_cost", result.rally.cost, 1, 100);
		fields.integer("captain_rally_seconds", result.rally.seconds, 1, 120);
		fields.integer("captain_rally_ac", result.rally.ac, 0, 100);
		fields.integer("captain_rally_mp_interval", result.rally.mp_interval, 1, 60);
		ok = fields.complete();
		result.nativeAbilities.insert(id);
	}
	else if ( key == "abilities/horn_of_gondor" )
	{
		if ( !readOwner(doc, id, result) ) { error = path + " expected a class"; return false; }
		auto& horn = result.horn;
		Fields fields(doc, error, 4); // version, id, class and the sound
		fields.integer("horn_cooldown_seconds", horn.cooldown, 1, 3600);
		fields.integer("horn_soldier_hp", horn.hp, 1, 999);
		fields.integer("horn_soldier_hp_per_level", horn.hpPerLevel, 0, 100);
		fields.integer("horn_soldier_str", horn.strength, 0, 100);
		fields.integer("horn_soldier_str_per_10_levels", horn.strengthPerTen, 0, 100);
		fields.integer("horn_soldier_dex", horn.dexterity, 0, 100);
		fields.integer("horn_soldier_dex_per_20_levels", horn.dexterityPerTwenty, 0, 100);
		fields.integer("horn_soldier_con", horn.constitution, 0, 100);
		fields.integer("horn_soldier_con_per_10_levels", horn.constitutionPerTen, 0, 100);
		fields.integer("horn_soldier_skill", horn.skill, 0, 100);
		fields.integer("horn_soldier_full_skill_level", horn.fullSkillLevel, 2, 999);
		fields.integer("horn_iron_level", horn.ironLevel, 1, 999);
		fields.integer("horn_steel_level", horn.steelLevel, 1, 999);
		ok = fields.complete();
		if ( ok )
		{
			ok = doc.HasMember("horn_sound") && doc["horn_sound"].IsString();
			if ( ok ) { horn.soundFile = doc["horn_sound"].GetString(); } // read once the game files are listed
			else { error = "horn_sound must be a sound file in game/sound/"; }
		}
		result.nativeAbilities.insert(id);
	}
	else if ( key == "abilities/commanding_presence" )
	{
		if ( !readOwner(doc, id, result) ) { error = path + " expected a class"; return false; }
		Fields fields(doc, error, 3);
		fields.integer("captain_presence_divisor", result.presenceDivisor, 1, 100);
		ok = fields.complete();
		result.nativeAbilities.insert(id);
	}
	else if ( key == "abilities/double_strength" )
	{
		if ( !readOwner(doc, id, result) ) { error = path + " expected a class"; return false; }
		Fields fields(doc, error, 3);
		fields.integer("cook_double_percent", result.doublePercent, 0, 100);
		ok = fields.complete();
		result.nativeAbilities.insert(id);
	}
	else if ( category == "dungeons" && doc.HasMember("kit") )
	{
		ok = FloorKit::read(doc["kit"], result.floorKits[id], error);
		if ( ok && doc.MemberCount() != 3 ) { error = "unexpected property beside kit"; ok = false; }
	}
	else if ( category == "dungeons" && doc.HasMember("node") )
	{
		ok = Nodes::read(doc["node"], result.floorNodes[id], error);
		if ( ok && doc.MemberCount() != 3 ) { error = "unexpected property beside node"; ok = false; }
	}
	else if ( category == "abilities" )
	{
		error = "behavior belongs in lua/ as on(...); only rally, horn_of_gondor, commanding_presence and double_strength are settings";
		ok = false;
	}
	if ( !ok ) { error = path + " " + error; }
	return ok;
}

// A held model's fit: offset and scale like an enemy's "adjust", and turn, tilt and roll in turns.
bool readHeldLook(const std::string& model, Package& result, std::string& error)
{
	HeldLook look;
	const std::string path = model.substr(0, model.rfind('.')) + ".json";
	if ( result.files.count(path) )
	{
		rapidjson::Document doc;
		if ( !readObject("content/" + path, doc, error) ) { return false; }
		const auto three = [](const rapidjson::Value& value, float* out, float limit)
		{
			if ( !value.IsArray() || value.Size() != 3 ) { return false; }
			for ( int i = 0; i < 3; ++i )
			{
				if ( !value[i].IsNumber() || std::fabs(value[i].GetDouble()) > limit ) { return false; }
				out[i] = static_cast<float>(value[i].GetDouble());
			}
			return true;
		};
		bool ok = versionOne(doc);
		for ( auto member = doc.MemberBegin(); ok && member != doc.MemberEnd(); ++member )
		{
			const std::string key = member->name.GetString();
			const rapidjson::Value& value = member->value;
			float* const angle = key == "turn" ? &look.turn : key == "tilt" ? &look.tilt
				: key == "roll" ? &look.roll : nullptr;
			if ( angle )
			{
				ok = value.IsNumber() && std::fabs(value.GetDouble()) <= 1.0;
				if ( ok ) { *angle = static_cast<float>(value.GetDouble() * 6.283185307179586); }
			}
			else if ( key == "offset" ) { ok = three(value, look.fit.offset, 64.f); }
			else if ( key == "scale" ) { ok = three(value, look.fit.scale, 8.f); }
			else if ( key == "follow_arm" ) { ok = value.IsBool(); if ( ok ) { look.followArm = value.GetBool(); } }
			else { ok = key == "version"; }
		}
		if ( !ok ) { error = "Invalid held model fit " + path; return false; }
	}
	result.heldLooks[model] = look;
	return true;
}

bool gameAsset(const std::string& path, const std::string& category)
{
	static const std::set<std::string> roots = {
		"books", "data", "images", "items", "lang", "maps", "models", "music", "sound"
	};
	static const std::set<std::string> extensions = {
		"json", "txt", "png", "bmp", "jpg", "tga", "vox", "lmp", "ogg", "wav", "mp3", "ttf"
	};
	const auto dot = path.rfind('.');
	if ( !roots.count(category) || dot == std::string::npos || !extensions.count(path.substr(dot + 1)) ) { return false; }
	const std::string first = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
	if ( path.find_first_not_of(first + "/. -") != std::string::npos ) { return false; }
	for ( auto slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1) )
	{
		if ( first.find(path[slash + 1]) == std::string::npos ) { return false; }
	}
	return true;
}

bool discover(const std::string& dir, const std::string& category, int depth,
	Package& result, std::string& error)
{
	const std::string base = "content/" + dir;
	const bool game = dir.compare(0, 4, "game") == 0;
	const bool lua = dir.compare(0, 3, "lua") == 0;
	const bool patch = dir.compare(0, 7, "patches") == 0;
	if ( !PHYSFS_exists(base.c_str()) && !depth ) { return true; }
	std::unique_ptr<char*, decltype(&PHYSFS_freeList)> names(PHYSFS_enumerateFiles(base.c_str()), PHYSFS_freeList);
	if ( !names || depth > 12 ) { error = "Cannot enumerate or too deep " + dir; return false; }
	for ( auto entry = names.get(); *entry; ++entry )
	{
		const std::string name(*entry);
		const auto path = dir + "/" + name;
		PHYSFS_Stat info;
		if ( !PHYSFS_stat(("content/" + path).c_str(), &info) ) { error = "Cannot inspect " + path; return false; }
		if ( info.filetype == PHYSFS_FILETYPE_DIRECTORY && (game || identifier(name)) )
		{
			if ( !discover(path, depth ? category : name, depth + 1, result, error) ) { return false; }
			continue;
		}
		if ( info.filetype == PHYSFS_FILETYPE_REGULAR && name == ".gitkeep" && !info.filesize ) { continue; }
		if ( info.filetype != PHYSFS_FILETYPE_REGULAR || !depth )
		{
			error = "Invalid content path " + path;
			return false;
		}
		result.files.insert(path);
		if ( game )
		{
			if ( !gameAsset(path, category) ) { error = "Invalid game asset " + path; return false; }
			continue;
		}
		const auto id = name.substr(0, name.find('.'));
		if ( !identifier(id)
			|| name != id + (lua ? ".lua" : ".json") )
		{
			error = "Invalid content path " + path;
			return false;
		}
		if ( lua )
		{
			if ( !readBytes("content/" + path, result.scripts[path], error) ) { return false; }
		}
		else if ( patch )
		{
			rapidjson::Document doc;
			if ( !readObject("content/" + path, doc, error, &result.patches[path]) ) { return false; }
		}
		else if ( !readDefinition(path, category, id, result, error) ) { return false; }
	}
	return true;
}

bool readPackage(Package& result, std::string& error)
{
	rapidjson::Document manifest;
	if ( !readObject("content/content.json", manifest, error) ) { return false; }
	if ( manifest.MemberCount() != 6
		|| !manifest.HasMember("id") || manifest["id"] != "barony-overhaul"
		|| !manifest.HasMember("version") || !manifest["version"].IsString() || !manifest["version"].GetStringLength()
		|| !manifest.HasMember("base_game") || manifest["base_game"] != "5.0.2"
		|| !manifest.HasMember("content_schema") || !manifest["content_schema"].IsInt() || manifest["content_schema"].GetInt() != 17
		|| !manifest.HasMember("requires_engine_api") || !manifest["requires_engine_api"].IsInt() || manifest["requires_engine_api"].GetInt() != 17
		|| !manifest.HasMember("enabled") || !manifest["enabled"].IsBool() || !manifest["enabled"].GetBool() )
	{
		error = "Incompatible content.json (expected enabled v5.0.2 package, schema 17, API 17)";
		return false;
	}
	rapidjson::Document globals;
	const std::string path = "content/game/data/gameplaymodifiers.json";
	if ( !readObject(path, globals, error) ) { return false; }
	if ( !versionOne(globals) ) { error = path + " expected version 1"; return false; }
	if ( globals.MemberCount() != 1 ) { error = path + " unexpected property"; return false; }
	result.files.insert("content.json");
	for ( const char* dir : { "definitions", "lua", "patches", "game" } )
	{
		if ( !discover(dir, "", 0, result, error) ) { return false; }
	}
	addedItems = &result.definitions;
	rapidjson::Document lock;
	if ( !readLock(result, lock, error) || !loadSpells(result, lock, error)
		|| !loadEffects(result, lock, error) || !loadItems(result, lock, error)
		|| !loadClasses(result, lock, error) ) { return false; }
	if ( !result.baseClasses && result.classes.empty() )
	{
		error = "progression/class_choice leaves no class to play";
		return false;
	}
	if ( !loadEnemies(result, error) || !loadSpecies(result, error)
		|| !loadAnimations(result, error)
		|| !loadBodies(result, error) || !loadPropSkins(result, error) ) { return false; }
	if ( !result.horn.soundFile.empty()
		&& !enemySound(result, rapidjson::Value(rapidjson::StringRef(result.horn.soundFile.c_str())), result.horn.sound, error) )
	{
		return false;
	}
	const std::string scenery = "game/models/scenery/";
	int count = 0;
	for ( auto file = result.files.lower_bound(scenery); file != result.files.end()
		&& file->compare(0, scenery.size(), scenery) == 0; ++file ) { ++count; }
	for ( int i = 0; i < count; ++i )
	{
		// Slots are contiguous, so a gap or stray name also ends up here.
		const auto file = Scenery::path(i);
		std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> stream(
			PHYSFS_openRead(("content/" + file).c_str()), PHYSFS_close);
		PHYSFS_uint32 x, y, z;
		if ( count > Scenery::maxModels || !result.files.count(file) || !stream
			|| !PHYSFS_readULE32(stream.get(), &x) || !PHYSFS_readULE32(stream.get(), &y)
			|| !PHYSFS_readULE32(stream.get(), &z)
			|| !Scenery::validFile(x, y, z, PHYSFS_fileLength(stream.get())) )
		{
			error = "Missing or invalid scenery " + file;
			return false;
		}
	}
	int extraModelCount = 0;
	for ( const std::string prefix : { "game/models/abilities/", "game/models/player_races/", "game/models/held/", "game/models/skins/" } )
	{
		for ( auto file = result.files.lower_bound(prefix); file != result.files.end()
			&& file->compare(0, prefix.size(), prefix) == 0; ++file )
		{
			if ( prefix == "game/models/held/" )
			{
				if ( file->size() > 5 && file->compare(file->size() - 5, 5, ".json") == 0 ) { continue; }
				if ( !readHeldLook(*file, result, error) ) { return false; }
			}
			std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> stream(
				PHYSFS_openRead(("content/" + *file).c_str()), PHYSFS_close);
			PHYSFS_uint32 x = 0, y = 0, z = 0;
			if ( ++extraModelCount > 256 || file->size() <= prefix.size() + 4
				|| file->compare(file->size() - 4, 4, ".vox") != 0 || !stream
				|| !PHYSFS_readULE32(stream.get(), &x) || !PHYSFS_readULE32(stream.get(), &y)
				|| !PHYSFS_readULE32(stream.get(), &z)
				|| !x || !y || !z || x > 128 || y > 128 || z > 128
				|| PHYSFS_fileLength(stream.get()) != 780 + x * y * z )
			{
				error = "Invalid package model " + *file;
				return false;
			}
		}
	}
	for ( const auto& kit : result.floorKits )
	{
		const std::string base = "game/maps/" + kit.first;
		const auto& rules = kit.second;
		for ( const auto& node : rules.nodes )
		{
			if ( !result.floorNodes.count(node) ) { error = "Floor kit " + kit.first + " names an unknown node " + node; return false; }
		}
		std::vector<std::string> maps{ base + ".lmp" };
		// A maze kit's maps and the size each one must be, 0 for any.
		std::map<std::string, std::pair<int, int>> sizes;
		if ( const auto* maze = rules.maze.get() )
		{
			const auto add = [&](const std::string& name, int width, int height)
			{
				maps.push_back(base + "/" + name + ".lmp");
				sizes[maps.back()] = { width, height };
			};
			add("frame", 0, 0);
			for ( const auto& part : maze->parts ) { add(part.id, 0, 0); }
			for ( const auto& room : maze->settings.rooms ) { add(room.role, maze->settings.roomWidth, maze->settings.roomHeight); }
			for ( int side = 0; side < 4 && !maze->door.empty(); ++side ) { add(maze->door + "_" + std::to_string(side), 1, 1); }
			if ( !maze->key.empty() ) { add(maze->key, 1, 1); }
			for ( const auto& art : maze->art ) { if ( !art.stamp.empty() ) { add(art.stamp, 1, 1); } }
		}
		for ( const auto& piece : kit.second.pieces )
		{
			for ( int turn = 0; turn < 4; ++turn )
			{
				const auto map = base + "/" + piece.id + "_" + std::to_string(turn);
				maps.push_back(map + ".lmp");
				if ( piece.lit ) { maps.push_back(map + "_lit.lmp"); }
			}
		}
		for ( const auto& map : maps )
		{
			if ( !result.files.count(map) ) { error = "Missing floor kit map " + map; return false; }
			// The size follows the format's name and the map's own name and author.
			std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> stream(PHYSFS_openRead(("content/" + map).c_str()), PHYSFS_close);
			char format[14];
			PHYSFS_uint32 width, height;
			if ( !stream || PHYSFS_readBytes(stream.get(), format, sizeof(format)) != sizeof(format) || std::memcmp(format, "BARONY LMPV", 11)
				|| !PHYSFS_seek(stream.get(), sizeof(format) + 64) || !PHYSFS_readULE32(stream.get(), &width) || !PHYSFS_readULE32(stream.get(), &height) )
			{
				error = "Floor kit map " + map + " is not a current Barony map";
				return false;
			}
			if ( const auto* maze = rules.maze.get() )
			{
				const auto size = sizes.find(map);
				if ( size != sizes.end() && size->second.first && (width != static_cast<PHYSFS_uint32>(size->second.first) || height != static_cast<PHYSFS_uint32>(size->second.second)) )
				{
					error = "Floor kit map " + map + " must be " + std::to_string(size->second.first) + " by " + std::to_string(size->second.second) + " tiles";
					return false;
				}
				if ( map == base + "/frame.lmp" && (width < static_cast<PHYSFS_uint32>(maze->x + maze->settings.width)
					|| height < static_cast<PHYSFS_uint32>(maze->y + maze->settings.height)) )
				{
					error = "Floor kit map " + map + " is smaller than its maze";
					return false;
				}
				continue;
			}
			const PHYSFS_uint32 cell = rules.cell, across = rules.levelWidth(), down = rules.levelHeight();
			if ( &map == &maps.front() ? width < across || height < down : width != cell || height != cell )
			{
				error = "Floor kit map " + map + (&map == &maps.front() ? " must be at least " + std::to_string(across) + " by " + std::to_string(down)
					: " must be " + std::to_string(cell) + " by " + std::to_string(cell)) + " tiles";
				return false;
			}
		}
	}
	Scripting::Session check;
	return check.load(result, nullptr, error);
}
}

const std::string* Package::findData(const std::string& reference) const
{
	const auto path = definitionKeys.find(reference);
	const auto def = definitions.find(path != definitionKeys.end() ? path->second : reference);
	if ( def != definitions.end() ) { return &def->second; }
	const auto patch = patches.find(reference);
	return patch != patches.end() ? &patch->second : nullptr;
}

const Package& package() { return active; }

const ClassDefinition* classDefinition(int classId)
{
	const auto found = active.classes.find(classId);
	return found == active.classes.end() ? nullptr : &found->second;
}

const SpellDefinition* spellDefinition(const std::string& internalName)
{
	for ( const auto& spell : active.spells )
	{
		if ( spell.internalName == internalName ) { return &spell; }
	}
	return nullptr;
}

bool classExists(int classId)
{
	return (classId >= 0 && classId < static_cast<int>(playerClassInternalNames.size()))
		|| classDefinition(classId);
}

bool classSelectable(int classId)
{
	return active.baseClasses ? classExists(classId) : classDefinition(classId) != nullptr;
}

int defaultClass()
{
	return active.baseClasses || active.classes.empty() ? 0 : active.classes.begin()->first;
}

std::string classInternalName(int classId)
{
	if ( classId >= 0 && classId < static_cast<int>(playerClassInternalNames.size()) )
	{
		return playerClassInternalNames[classId];
	}
	const auto* definition = classDefinition(classId);
	return definition ? "class_" + definition->id : "";
}

int classNumber(const std::string& internalName)
{
	for ( size_t i = 0; i < playerClassInternalNames.size(); ++i )
	{
		if ( playerClassInternalNames[i] == internalName ) { return static_cast<int>(i); }
	}
	for ( const auto& added : active.classes )
	{
		if ( "class_" + added.second.id == internalName ) { return added.first; }
	}
	return -1;
}

bool ClassDefinition::hasSpell(const std::string& spell) const
{
	return std::any_of(spells.begin(), spells.end(),
		[&spell](const StartingSpell& entry) { return entry.spell == spell; });
}

bool isPackagePath(const std::string& path)
{
	return !active.root.empty() && (path == active.root || path == active.root + "/game");
}

bool mount(const std::string& root, std::string& error, ItemCheck knownItem)
{
	error.clear();
	itemCheck = knownItem;
	Package next;
	if ( !root.empty() )
	{
		next.root = root;
		const char* digest = std::getenv("BARONY_CONTENT_SHA256");
		next.digest = digest ? digest : "";
		if ( !PHYSFS_mount(root.c_str(), "content", 0) )
		{
			error = "Cannot mount " + root;
			return false;
		}
		if ( !readPackage(next, error) || !PHYSFS_mount((root + "/game").c_str(), nullptr, 0) )
		{
			if ( error.empty() ) { error = "Cannot mount " + root + "/game"; }
			PHYSFS_unmount(root.c_str());
			return false;
		}
	}
	active = std::move(next);
	return true;
}
}
