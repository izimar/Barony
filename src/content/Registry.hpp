#pragma once

#include <map>
#include <set>
#include <string>
#include <rapidjson/document.h>

// The shared part of the content registry: each definition of a numbered category keeps the slot
// that ids.lock.json gives it, so saves and peers agree. It knows nothing about any category.
//
// ids.lock.json: { "version": 1, "<category>": { "<id>": <slot> } }
// Entries are never removed or renumbered. One without a definition keeps its slot reserved.
namespace Overhaul
{
namespace Registry
{
struct Category
{
	const char* name;
	int first; // the slots reserved for added content
	int count;
};

// definitions is keyed "category/id". Fills slots with the number of every definition of the category.
inline bool assign(const Category& category, const std::map<std::string, std::string>& definitions,
	const rapidjson::Value& lock, std::map<std::string, int>& slots, std::string& error)
{
	std::map<std::string, int> locked;
	if ( lock.IsObject() && lock.HasMember(category.name) )
	{
		const auto& entries = lock[category.name];
		if ( !entries.IsObject() ) { error = std::string("ids.lock.json ") + category.name + " must be an object"; return false; }
		std::set<int> used;
		for ( const auto& entry : entries.GetObject() )
		{
			const std::string id = entry.name.GetString();
			if ( !entry.value.IsInt() || entry.value.GetInt() < category.first
				|| entry.value.GetInt() >= category.first + category.count || !used.insert(entry.value.GetInt()).second )
			{
				error = "ids.lock.json " + std::string(category.name) + "/" + id + " needs its own number from "
					+ std::to_string(category.first) + " to " + std::to_string(category.first + category.count - 1);
				return false;
			}
			locked[id] = entry.value.GetInt();
		}
	}
	const std::string prefix = std::string(category.name) + "/";
	for ( auto it = definitions.lower_bound(prefix);
		it != definitions.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it )
	{
		const std::string id = it->first.substr(prefix.size());
		const auto found = locked.find(id);
		if ( found == locked.end() )
		{
			error = it->first + " has no number in ids.lock.json; run Validate-Content.ps1 to assign one";
			return false;
		}
		slots[id] = found->second;
	}
	return true;
}
}
}
