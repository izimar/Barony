#pragma once

// Internal to the floor settings readers: FloorKit.cpp and Nodes.cpp.
#include "Scenery.hpp"
#include <rapidjson/document.h>
#include <string>

namespace Overhaul {
namespace FloorKit {
// Reads one object. The first problem is kept, and leftover members are an error.
class Reader
{
	const rapidjson::Value& value;
	const std::string where;
	std::string& error;
	size_t used = 0;
public:
	Reader(const rapidjson::Value& value, const std::string& where, std::string& error)
		: value(value), where(where), error(error)
	{
		if ( error.empty() && !value.IsObject() ) { error = where + " must be an object"; }
	}
	void fail(const std::string& what) { if ( error.empty() ) { error = where + "." + what; } }
	const rapidjson::Value* find(const char* key, bool required)
	{
		if ( !error.empty() ) { return nullptr; }
		const auto it = value.FindMember(key);
		if ( it == value.MemberEnd() )
		{
			if ( required ) { fail(std::string(key) + " is missing"); }
			return nullptr;
		}
		++used;
		return &it->value;
	}
	void integer(const char* key, int& result, int low, int high, bool required = true)
	{
		const auto* v = find(key, required);
		if ( !v ) { return; }
		if ( !v->IsInt() || v->GetInt() < low || v->GetInt() > high )
		{
			fail(std::string(key) + " must be an integer from " + std::to_string(low) + " to " + std::to_string(high));
			return;
		}
		result = v->GetInt();
	}
	void number(const char* key, double& result, double low, double high, bool required = true)
	{
		const auto* v = find(key, required);
		if ( !v ) { return; }
		if ( !v->IsNumber() || v->GetDouble() < low || v->GetDouble() > high ) { fail(std::string(key) + " is out of range"); return; }
		result = v->GetDouble();
	}
	void name(const char* key, std::string& result, bool required = true)
	{
		const auto* v = find(key, required);
		if ( v && !isName(*v) ) { fail(std::string(key) + " must be 1 to 32 lowercase letters, digits or underscores"); }
		else if ( v ) { result = v->GetString(); }
	}
	void flag(const char* key, bool& result)
	{
		const auto* v = find(key, false);
		if ( v && !v->IsBool() ) { fail(std::string(key) + " must be true or false"); }
		else if ( v ) { result = v->GetBool(); }
	}
	void model(const char* key, int& result)
	{
		integer(key, result, Scenery::lit, Scenery::glowing + Scenery::maxModels - 1);
	}
	const rapidjson::Value* array(const char* key, bool required, size_t limit)
	{
		const auto* v = find(key, required);
		if ( v && (!v->IsArray() || v->Empty() || v->Size() > limit) )
		{
			fail(std::string(key) + " must be a list of 1 to " + std::to_string(limit));
			return nullptr;
		}
		return v;
	}
	static bool isName(const rapidjson::Value& v)
	{
		if ( !v.IsString() || !v.GetStringLength() || v.GetStringLength() > 32 ) { return false; }
		const std::string text = v.GetString();
		return text.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos;
	}
	void done() { if ( error.empty() && used != value.MemberCount() ) { error = where + " has an unexpected property"; } }
};
}
}
