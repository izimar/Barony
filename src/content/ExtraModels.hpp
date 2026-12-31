#pragma once

#include <map>
#include <string>

// Package model indices are assigned at startup and differ with the active package.
namespace Overhaul { namespace ExtraModels {
inline std::map<std::string, int>& indices()
{
	static std::map<std::string, int> value;
	return value;
}

inline int find(const std::string& path)
{
	const auto it = indices().find(path);
	return it == indices().end() ? -1 : it->second;
}
} }
