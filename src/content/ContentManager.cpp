#include "ContentManager.hpp"

#include "ClassNames.hpp"
#include "Scripts.hpp"
#include "MonsterSkins.hpp"
#include "Scenery.hpp"
#include <algorithm>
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

bool readStartingItem(const rapidjson::Value& value, StartingItem& item, std::string& error)
{
	if ( !value.IsObject() || !value.HasMember("item") || !value["item"].IsString() )
	{
		error = "each entry of items needs an item name";
		return false;
	}
	item.item = value["item"].GetString();
	if ( itemCheck && !itemCheck(item.item) ) { error = "unknown item " + item.item; return false; }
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

bool readClass(const rapidjson::Document& doc, ClassDefinition& result, std::string& error)
{
	ClassDefinition next;
	bool hp = false, mp = false, attributes = false, skills = false, items = false;
	for ( const auto& member : doc.GetObject() )
	{
		const std::string key = member.name.GetString();
		const auto& value = member.value;
		if ( key == "version" || key == "id" ) { continue; }
		if ( key == "hp" || key == "mp" )
		{
			const int low = key == "hp" ? 1 : 0;
			if ( !wholeNumber(value, low, 999) )
			{
				error = key + " must be an integer from " + std::to_string(low) + " to 999";
				return false;
			}
			(key == "hp" ? next.hp : next.mp) = value.GetInt();
			(key == "hp" ? hp : mp) = true;
		}
		else if ( key == "attributes" )
		{
			attributes = true;
			if ( !readNumbers(value, attributeNames, "attribute", -10, 10,
				[&](int i, int n) { next.attributes[i] = n; }, error) ) { return false; }
		}
		else if ( key == "skills" )
		{
			skills = true;
			if ( !readNumbers(value, skillNames, "skill", 0, 100,
				[&](int i, int n) { next.skills[skillNames[i]] = n; }, error) ) { return false; }
		}
		else if ( key == "items" )
		{
			items = true;
			if ( !value.IsArray() || value.Size() > 32 ) { error = "items must be a list of at most 32"; return false; }
			for ( const auto& entry : value.GetArray() )
			{
				next.items.emplace_back();
				if ( !readStartingItem(entry, next.items.back(), error) ) { return false; }
			}
		}
		else if ( key == "cooking" )
		{
			const char* const costs[] = { "rations", "torches" };
			if ( !readNumbers(value, costs, "cooking cost", 1, 4,
				[&](int i, int n) { (i ? next.torchCost : next.rationCost) = n; }, error) ) { return false; }
		}
		else { error = "unexpected property " + key; return false; }
	}
	if ( !hp || !mp || !attributes || !skills || !items )
	{
		error = "a class needs hp, mp, attributes, skills and items";
		return false;
	}
	result = std::move(next);
	return true;
}

bool identifier(const std::string& name)
{
	return !name.empty() && name.front() >= 'a' && name.front() <= 'z'
		&& name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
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
	if ( key == "classes/captain" || key == "classes/cook" ) { ok = readClass(doc, result.classes[id], error); }
	else if ( key == "items/scroll_magicmapping" )
	{
		Fields fields(doc, error);
		fields.integer("scroll_magic_mapping_base_radius", result.mappingBase, 0, 46340, true);
		fields.integer("scroll_magic_mapping_radius_per_beatitude", result.mappingBonus, 0, 46340, true);
		ok = fields.complete();
	}
	else if ( key == "abilities/rally" )
	{
		if ( !doc.HasMember("class") || doc["class"] != "captain" ) { error = path + " expected class captain"; return false; }
		Fields fields(doc, error, 3);
		fields.integer("captain_rally_cost", result.rally.cost, 1, 100);
		fields.integer("captain_rally_seconds", result.rally.seconds, 1, 120);
		fields.integer("captain_rally_ac", result.rally.ac, 0, 100);
		fields.integer("captain_rally_mp_interval", result.rally.mp_interval, 1, 60);
		ok = fields.complete();
		result.nativeAbilities.insert(id);
	}
	else if ( key == "abilities/commanding_presence" )
	{
		if ( !doc.HasMember("class") || doc["class"] != "captain" ) { error = path + " expected class captain"; return false; }
		Fields fields(doc, error, 3);
		fields.integer("captain_presence_divisor", result.presenceDivisor, 1, 100);
		ok = fields.complete();
		result.nativeAbilities.insert(id);
	}
	else if ( key == "abilities/double_strength" )
	{
		if ( !doc.HasMember("class") || doc["class"] != "cook" ) { error = path + " expected class cook"; return false; }
		Fields fields(doc, error, 3);
		fields.integer("cook_double_percent", result.doublePercent, 0, 100);
		ok = fields.complete();
		result.nativeAbilities.insert(id);
	}
	else if ( category == "abilities" )
	{
		error = "behavior belongs in lua/ as on(...); only rally, commanding_presence and double_strength are settings";
		ok = false;
	}
	if ( !ok ) { error = path + " " + error; }
	return ok;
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
		|| !manifest.HasMember("content_schema") || !manifest["content_schema"].IsInt() || manifest["content_schema"].GetInt() != 7
		|| !manifest.HasMember("requires_engine_api") || !manifest["requires_engine_api"].IsInt() || manifest["requires_engine_api"].GetInt() != 5
		|| !manifest.HasMember("enabled") || !manifest["enabled"].IsBool() || !manifest["enabled"].GetBool() )
	{
		error = "Incompatible content.json (expected enabled v5.0.2 package, schema 7, API 5)";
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
	for ( const std::string id : { "captain", "cook" } )
	{
		if ( !result.definitions.count("classes/" + id) ) { error = "Missing class " + id; return false; }
	}
	const std::string prefix = "game/models/monster_skins/";
	auto skin = result.files.lower_bound(prefix);
	if ( skin != result.files.end() && skin->compare(0, prefix.size(), prefix) == 0 )
	{
		for ( int i = 0; i < MonsterSkins::count; ++i )
		{
			const auto file = MonsterSkins::path(i);
			std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> stream(
				PHYSFS_openRead(("content/" + file).c_str()), PHYSFS_close);
			PHYSFS_uint32 x, y, z;
			if ( !result.files.count(file) || !stream
				|| !PHYSFS_readULE32(stream.get(), &x) || !PHYSFS_readULE32(stream.get(), &y)
				|| !PHYSFS_readULE32(stream.get(), &z)
				|| !x || !y || !z || x > 64 || y > 64 || z > 64
				|| PHYSFS_fileLength(stream.get()) != 780 + x * y * z )
			{
				error = "Missing or invalid monster skin " + file;
				return false;
			}
		}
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
		const PHYSFS_uint32 limit = Scenery::maxSize;
		if ( count > Scenery::maxModels || !result.files.count(file) || !stream
			|| !PHYSFS_readULE32(stream.get(), &x) || !PHYSFS_readULE32(stream.get(), &y)
			|| !PHYSFS_readULE32(stream.get(), &z)
			|| !x || !y || !z || x > limit || y > limit || z > limit
			|| PHYSFS_fileLength(stream.get()) != 780 + x * y * z )
		{
			error = "Missing or invalid scenery " + file;
			return false;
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
	if ( classId < 0 || classId >= static_cast<int>(playerClassInternalNames.size()) ) { return nullptr; }
	const auto found = active.classes.find(playerClassInternalNames[classId].substr(6));
	return found == active.classes.end() ? nullptr : &found->second;
}

std::map<std::string, ClassDefinition> defaultClasses()
{
	auto item = [](const char* name, const char* status, int count, int appearance, int hotbar, bool equip) {
		return StartingItem{ name, status, count, appearance, hotbar, equip };
	};
	ClassDefinition captain;
	captain.attributes[0] = captain.attributes[1] = captain.attributes[5] = 1;
	captain.attributes[3] = -2;
	captain.attributes[4] = -1;
	captain.skills = { { "leadership", 40 }, { "ranged", 25 }, { "sword", 25 }, { "polearm", 50 },
		{ "shield", 25 }, { "unarmed", 10 } };
	captain.items = {
		item("steel_halberd", "serviceable", 1, 0, 0, true),
		item("bronze_shield", "serviceable", 1, 1, 1, true),
		item("leather_helm", "worn", 1, 0, -1, true),
		item("iron_breastpiece", "serviceable", 1, 0, -1, true),
		item("leather_boots", "worn", 1, 0, -1, true),
		item("food_bread", "serviceable", 1, 0, -1, false),
		item("food_fish", "serviceable", 1, 0, -1, false),
	};
	ClassDefinition cook;
	cook.attributes[2] = cook.attributes[3] = 1;
	cook.skills = { { "alchemy", 50 }, { "appraisal", 20 }, { "unarmed", 10 } };
	cook.items = {
		item("tool_frying_pan", "excellent", 1, 0, 0, true),
		item("scroll_food", "excellent", 3, 0, 1, false),
		item("potion_juice", "excellent", 2, 3, 2, false),
	};
	cook.rationCost = cook.torchCost = 2;
	return { { "captain", captain }, { "cook", cook } };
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
