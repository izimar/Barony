#pragma once

#include <algorithm>
#include <cstring>
#include <map>
#include <string>

// Stat bonuses on a unit, keyed by what set them. Scripts set them on the host, the engine
// reads them in its stat functions, and clients are sent only the totals.
namespace Overhaul
{
// MOD_MAGIC_RESIST is percent less magic damage, MOD_MP_REGEN percent faster MP regeneration.
// MOD_MAX_HP and MOD_MAX_MP raise the maximums while the modifier lasts.
// MOD_PHYS_RESIST is percent less damage from anything but magic.
// MOD_MOVE_SPEED, MOD_HP_REGEN and MOD_RANGED_DAMAGE are percentages on players: faster walking,
// faster natural HP regeneration and more damage with ranged and thrown weapons.
// MOD_HEALING is percent more health from healing spells and potions, not food or regeneration.
enum ModifierStat { MOD_AC, MOD_STR, MOD_DEX, MOD_CON, MOD_INT, MOD_PER, MOD_CHR,
	MOD_MAGIC_RESIST, MOD_MP_REGEN, MOD_MAX_HP, MOD_MAX_MP, MOD_PHYS_RESIST,
	MOD_MOVE_SPEED, MOD_HP_REGEN, MOD_RANGED_DAMAGE, MOD_HEALING, MOD_COUNT };

inline int modifierStat(const char* name) // -1 if unknown
{
	const char* const names[MOD_COUNT] = { "ac", "str", "dex", "con", "int", "per", "chr",
		"magic_resist", "mp_regen", "max_hp", "max_mp", "phys_resist",
		"move_speed", "hp_regen", "ranged_damage", "healing" };
	for ( int i = 0; i < MOD_COUNT; ++i )
	{
		if ( !std::strcmp(names[i], name) ) { return i; }
	}
	return -1;
}

struct ModifierValues
{
	int value[MOD_COUNT] = {};
};

constexpr int modifierLimit = 999; // per source and for each total
constexpr size_t modifierSources = 64;

class Modifiers
{
	struct Source
	{
		ModifierValues values;
		int ticks = 0; // remaining, 0 lasts until cleared
	};
	std::map<std::string, Source> sources;
	ModifierValues totals;
	ModifierValues sent;

	void sum()
	{
		totals = sumOf("");
	}
	ModifierValues sumOf(const char* prefix) const
	{
		ModifierValues result;
		for ( const auto& source : sources )
		{
			if ( source.first.compare(0, std::strlen(prefix), prefix) ) { continue; }
			for ( int i = 0; i < MOD_COUNT; ++i ) { result.value[i] += source.second.values.value[i]; }
		}
		for ( int& value : result.value ) { value = std::max(-modifierLimit, std::min(modifierLimit, value)); }
		return result;
	}

public:
	// Replaces whatever this source set before. False if the unit has too many sources.
	bool set(const std::string& source, const ModifierValues& values, int ticks = 0)
	{
		if ( !sources.count(source) && sources.size() >= modifierSources ) { return false; }
		sources[source] = { values, ticks };
		sum();
		return true;
	}
	void clear(const std::string& source)
	{
		if ( sources.erase(source) ) { sum(); }
	}
	void advance() // one game tick
	{
		bool expired = false;
		for ( auto it = sources.begin(); it != sources.end(); )
		{
			if ( it->second.ticks && !--it->second.ticks )
			{
				it = sources.erase(it);
				expired = true;
			}
			else { ++it; }
		}
		if ( expired ) { sum(); }
	}
	void reset() { *this = Modifiers(); }

	int total(ModifierStat stat) const { return totals.value[stat]; }
	int total(ModifierStat stat, const char* prefix) const { return sumOf(prefix).value[stat]; }

	// Sync. The host sends when the totals change and repeats nonzero totals now and then,
	// for a client that was not ready for the earlier packet.
	bool changed() const { return std::memcmp(totals.value, sent.value, sizeof(totals.value)) != 0; }
	bool any() const
	{
		return std::any_of(std::begin(totals.value), std::end(totals.value), [](int v) { return v != 0; });
	}
	void markSent() { sent = totals; }
	const ModifierValues& values() const { return totals; }
	void assign(const ModifierValues& received) { totals = received; } // client only
};

// "MODS", version, player, then each total as a big-endian 16-bit number.
namespace ModifierPacket
{
constexpr unsigned char version = 6;
constexpr int size = 6 + 2 * MOD_COUNT;

inline void write(unsigned char* data, int player, const ModifierValues& values)
{
	std::memcpy(data, "MODS", 4);
	data[4] = version;
	data[5] = static_cast<unsigned char>(player);
	for ( int i = 0; i < MOD_COUNT; ++i )
	{
		const unsigned value = static_cast<unsigned>(values.value[i]) & 0xFFFF;
		data[6 + 2 * i] = static_cast<unsigned char>(value >> 8);
		data[7 + 2 * i] = static_cast<unsigned char>(value & 0xFF);
	}
}

inline bool read(const unsigned char* data, int length, int players, int& player, ModifierValues& values)
{
	if ( length != size || data[4] != version || data[5] >= players ) { return false; }
	player = data[5];
	for ( int i = 0; i < MOD_COUNT; ++i )
	{
		const int value = (data[6 + 2 * i] << 8) | data[7 + 2 * i];
		values.value[i] = value >= 0x8000 ? value - 0x10000 : value;
	}
	return true;
}
}
}
