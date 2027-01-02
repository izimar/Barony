#include "Scripts.hpp"
#include "ClassNames.hpp"
#include "BuiltinScripts.inc"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
#include <rapidjson/document.h>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

namespace Overhaul
{
namespace Scripting
{
namespace
{
constexpr size_t memoryLimit = 16 * 1024 * 1024;
constexpr int instructionLimit = 100000; // per script load and per handler call
constexpr size_t handlerLimit = 256;
constexpr size_t timerLimit = 1024;
constexpr int attackWaitLimit = 100; // ticks an action may wait for an attack
const char* const actType = "barony.act";
constexpr int amountLimit = 999;
constexpr int damageLimit = 1000000;
constexpr int minutesLimit = 100;
constexpr int strengthLimit = 2;
constexpr int alliesLimit = 128;
constexpr int holdLimit = 60 * 50; // ticks: one minute
constexpr int durationLimit = 1000000;
constexpr size_t sourceLength = 64;
constexpr int soundLimit = enemySoundBase; // stock sound numbers; higher ones are a variant's own files
const char* const unitType = "barony.unit";

struct EventType
{
	const char* name;
	const char* filters[3];
};
const EventType eventTypes[] = {
	{ "run_start", { "class" } },
	{ "update", { "class" } },
	{ "equipment_changed", { "class" } },
	{ "before_consume", { "class", "item", "category" } },
	{ "spell_cast", { "class", "spell" } },
	{ "before_durability_loss", { "class", "item", "set" } },
	{ "before_damage", { "class", "type" } },
	{ "consume", { "class", "item", "category" } },
	{ "spell_hit", { "class", "spell" } },
	{ "meal_buff", { "class", "item" } },
	{ "monster_attack", { "monster", "variant" } },
	{ "monster_think", { "monster", "variant" } },
	{ "monster_recover", { "monster", "variant" } },
	{ "monster_strike", { "monster", "variant" } },
	{ "monster_spawn", { "monster", "variant" } },
	{ "monster_look", { "monster", "variant" } },
	{ "monster_sound", { "monster", "variant" } },
	{ "monster_damaged", { "monster", "variant" } },
	{ "monster_target", { "monster", "variant" } },
	{ "player_heal", { "class" } },
	{ "ally_support", { "class" } },
};

struct Handler
{
	std::string event, id;
	std::vector<std::pair<std::string, std::string>> filters;
	int priority = 0;
	int function = LUA_NOREF;
	bool disabled = false;
};

struct Timer
{
	uint64_t due = 0;
	int interval = 0; // ticks between calls, 0 to call once
	int function = LUA_NOREF;
};

// A coroutine driving one monster.
struct Action
{
	uint64_t serial = 0;
	lua_State* thread = nullptr;
	int reference = LUA_NOREF;
	bool forAttack = false; // waiting for an attack, not for time
	bool running = false;
	bool holding = false, posed = false;
	uint64_t due = 0;
};

struct ActHandle
{
	uint32_t unit;
	uint64_t serial;
};
}

// Lua errors unwind with longjmp. Functions that can raise keep no C++ objects with
// destructors alive at that point, and every entry into Lua goes through lua_pcall.
struct Session::State
{
	const Package* source = nullptr;
	World* world = nullptr;
	lua_State* lua = nullptr;
	size_t used = 0;
	std::vector<Handler> handlers;
	std::map<lua_Integer, Timer> timers; // by handle, so ties run in creation order
	lua_Integer nextTimer = 1;
	uint64_t now = 0; // ticks since the scripts loaded
	std::map<uint32_t, Action> actions; // by unit
	uint64_t nextAction = 1;
	bool skipAttack = false;
	int running = 0; // calls into scripts under way
	const std::string* code = nullptr; // the script being loaded
	const std::string* loading = nullptr; // script being loaded, null once frozen
	rapidjson::Document scratch;

	~State() { if ( lua ) { lua_close(lua); } }
};

namespace
{
using State = Session::State;

void* allocate(void* ud, void* ptr, size_t oldSize, size_t newSize)
{
	auto& used = *static_cast<size_t*>(ud);
	if ( !ptr ) { oldSize = 0; } // Lua can pass a type tag for new allocations.
	if ( !newSize )
	{
		used -= oldSize;
		std::free(ptr);
		return nullptr;
	}
	if ( newSize > memoryLimit - used + oldSize ) { return nullptr; }
	void* result = std::realloc(ptr, newSize);
	if ( result ) { used = used - oldSize + newSize; }
	return result;
}

void interrupt(lua_State* L, lua_Debug*)
{
	luaL_error(L, "instruction limit exceeded");
}

State& self(lua_State* L)
{
	return *static_cast<State*>(lua_touserdata(L, lua_upvalueindex(1)));
}

void pushFunction(lua_State* L, State& state, lua_CFunction function)
{
	lua_pushlightuserdata(L, &state);
	lua_pushcclosure(L, function, 1);
}

void pushValue(lua_State* L, const rapidjson::Value& value)
{
	luaL_checkstack(L, 4, "definition depth");
	if ( value.IsObject() )
	{
		lua_createtable(L, 0, value.MemberCount());
		for ( auto it = value.MemberBegin(); it != value.MemberEnd(); ++it )
		{
			pushValue(L, it->value);
			lua_setfield(L, -2, it->name.GetString());
		}
	}
	else if ( value.IsArray() )
	{
		lua_createtable(L, value.Size(), 0);
		for ( rapidjson::SizeType i = 0; i < value.Size(); ++i )
		{
			pushValue(L, value[i]);
			lua_rawseti(L, -2, i + 1);
		}
	}
	else if ( value.IsBool() ) { lua_pushboolean(L, value.GetBool()); }
	else if ( value.IsInt64() ) { lua_pushinteger(L, value.GetInt64()); }
	else if ( value.IsNumber() ) { lua_pushnumber(L, value.GetDouble()); }
	else if ( value.IsString() ) { lua_pushlstring(L, value.GetString(), value.GetStringLength()); }
	else { lua_pushnil(L); }
}

// content.get(reference): a private copy of a definition or patch object.
int contentGet(lua_State* L)
{
	State& state = self(L);
	const char* reference = luaL_checkstring(L, 1);
	const std::string* json = state.source->findData(reference);
	if ( !json ) { return luaL_error(L, "missing data reference %s", reference); }
	state.scratch.Parse(json->c_str());
	pushValue(L, state.scratch);
	return 1;
}

bool knownClass(const Package& package, const char* name)
{
	for ( const auto& internal : playerClassInternalNames )
	{
		if ( internal.compare(6, std::string::npos, name) == 0 ) { return true; }
	}
	for ( const auto& added : package.classes )
	{
		if ( added.second.id == name ) { return true; }
	}
	return false;
}

// on(event, handler) or on(event, filter, handler [, priority])
int subscribe(lua_State* L)
{
	State& state = self(L);
	if ( !state.loading ) { return luaL_error(L, "on() is only allowed while scripts load"); }
	const char* name = luaL_checkstring(L, 1);
	const EventType* type = nullptr;
	for ( const auto& candidate : eventTypes )
	{
		if ( !std::strcmp(candidate.name, name) ) { type = &candidate; }
	}
	if ( !type ) { return luaL_error(L, "unknown event %s", name); }

	const int function = lua_isfunction(L, 2) ? 2 : 3;
	luaL_checktype(L, function, LUA_TFUNCTION);
	if ( function == 3 )
	{
		luaL_checktype(L, 2, LUA_TTABLE);
		lua_pushnil(L);
		while ( lua_next(L, 2) )
		{
			if ( lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TSTRING )
			{
				return luaL_error(L, "%s filters must be name = \"text\"", name);
			}
			const char* key = lua_tostring(L, -2);
			bool known = false;
			for ( const char* filter : type->filters )
			{
				known = known || (filter && !std::strcmp(filter, key));
			}
			if ( !known ) { return luaL_error(L, "%s has no filter %s", name, key); }
			if ( !std::strcmp(key, "class") && !knownClass(*state.source, lua_tostring(L, -1)) )
			{
				return luaL_error(L, "unknown class %s", lua_tostring(L, -1));
			}
			lua_pop(L, 1);
		}
	}
	const int priority = static_cast<int>(luaL_optinteger(L, function + 1, 0));
	if ( state.handlers.size() >= handlerLimit ) { return luaL_error(L, "too many handlers"); }
	lua_pushvalue(L, function);
	const int reference = luaL_ref(L, LUA_REGISTRYINDEX);

	// Nothing below raises a Lua error.
	state.handlers.emplace_back();
	Handler& handler = state.handlers.back();
	handler.event = name;
	handler.id = *state.loading + " #" + std::to_string(state.handlers.size()) + " " + name;
	handler.priority = priority;
	handler.function = reference;
	if ( function == 3 )
	{
		lua_pushnil(L);
		while ( lua_next(L, 2) )
		{
			handler.filters.emplace_back(lua_tostring(L, -2), lua_tostring(L, -1));
			lua_pop(L, 1);
		}
	}
	return 0;
}

// set_timeout(ticks, function) and set_interval(ticks, function). Returns a handle.
template<bool Repeats>
int setTimer(lua_State* L)
{
	State& state = self(L);
	if ( state.loading ) { return luaL_error(L, "timers can only be started from a handler"); }
	const lua_Integer ticks = luaL_checkinteger(L, 1);
	luaL_argcheck(L, ticks >= 1 && ticks <= durationLimit, 1, "invalid duration");
	luaL_checktype(L, 2, LUA_TFUNCTION);
	if ( state.timers.size() >= timerLimit ) { return luaL_error(L, "too many timers"); }
	lua_pushvalue(L, 2);
	const int function = luaL_ref(L, LUA_REGISTRYINDEX);
	const lua_Integer handle = state.nextTimer++;
	state.timers[handle] = { state.now + ticks, Repeats ? static_cast<int>(ticks) : 0, function };
	lua_pushinteger(L, handle);
	return 1;
}

// clear_timeout(handle) and clear_interval(handle). A spent or nil handle does nothing.
int clearTimer(lua_State* L)
{
	State& state = self(L);
	if ( lua_isnoneornil(L, 1) ) { return 0; }
	const auto found = state.timers.find(luaL_checkinteger(L, 1));
	if ( found != state.timers.end() )
	{
		luaL_unref(L, LUA_REGISTRYINDEX, found->second.function);
		state.timers.erase(found);
	}
	return 0;
}

uint32_t checkUnit(lua_State* L, State& state, int index, UnitState& out)
{
	const uint32_t id = *static_cast<uint32_t*>(luaL_checkudata(L, index, unitType));
	if ( !state.world || !state.world->unit(id, out) ) { luaL_error(L, "unit no longer exists"); }
	return id;
}

// unit:method(amount). Amounts are rounded down and cannot be negative.
template<void (World::*Apply)(uint32_t, int)>
int unitMethod(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const double amount = std::floor(luaL_checknumber(L, 2));
	if ( !(amount >= 0 && amount <= amountLimit) )
	{
		return luaL_error(L, "amount must be from 0 to %d", amountLimit);
	}
	(state.world->*Apply)(id, static_cast<int>(amount));
	return 0;
}

int checkSlot(lua_State* L, int index)
{
	const char* const name = luaL_checkstring(L, index);
	for ( int i = 0; i < static_cast<int>(sizeof(slotNames) / sizeof(slotNames[0])); ++i )
	{
		if ( !std::strcmp(name, slotNames[i]) ) { return i; }
	}
	return luaL_error(L, "unknown slot %s", name);
}

SlotState readSlot(lua_State* L, State& state)
{
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	SlotState slot;
	state.world->slot(id, checkSlot(L, 2), slot);
	return slot;
}

int equipped(lua_State* L)
{
	lua_pushboolean(L, readSlot(L, self(L)).filled);
	return 1;
}

int slotEnabled(lua_State* L)
{
	lua_pushboolean(L, readSlot(L, self(L)).enabled);
	return 1;
}

// unit:slot_open(slot): empty, and the map lets a spawn roll fill it.
int slotOpen(lua_State* L)
{
	const SlotState slot = readSlot(L, self(L));
	lua_pushboolean(L, !slot.filled && slot.enabled);
	return 1;
}

// unit:holds(slot, kind): "ranged", "melee" or an item category.
int holds(lua_State* L)
{
	const SlotState slot = readSlot(L, self(L));
	const char* const kind = luaL_checkstring(L, 3);
	lua_pushboolean(L, slot.filled && (!std::strcmp(kind, "ranged") ? slot.ranged
		: !std::strcmp(kind, "melee") ? slot.melee : !std::strcmp(kind, slot.category) || !std::strcmp(kind, slot.name)));
	return 1;
}

lua_Integer field(lua_State* L, int table, const char* name, lua_Integer otherwise, lua_Integer low, lua_Integer high)
{
	lua_getfield(L, table, name);
	lua_Integer value = otherwise;
	if ( !lua_isnil(L, -1) )
	{
		int whole = 0;
		value = lua_tointegerx(L, -1, &whole);
		if ( !whole || value < low || value > high ) { luaL_error(L, "invalid item %s", name); }
	}
	lua_pop(L, 1);
	return value;
}

// { item = name, status, beatitude, count, look, identified, droppable }
ItemSpec readItem(lua_State* L, int table)
{
	luaL_checktype(L, table, LUA_TTABLE);
	ItemSpec spec;
	lua_getfield(L, table, "item");
	if ( lua_type(L, -1) != LUA_TSTRING ) { luaL_error(L, "an item needs a name"); }
	spec.item = lua_tostring(L, -1); // stays referenced by the table
	lua_pop(L, 1);
	spec.status = static_cast<int>(field(L, table, "status", 3, 0, 4));
	spec.beatitude = static_cast<int>(field(L, table, "beatitude", 0, -100, 100));
	spec.count = static_cast<int>(field(L, table, "count", 1, 0, 1000));
	lua_getfield(L, table, "look");
	spec.undroppable = lua_type(L, -1) == LUA_TSTRING && !std::strcmp(lua_tostring(L, -1), "undroppable");
	lua_pop(L, 1);
	if ( !spec.undroppable ) { spec.look = static_cast<uint32_t>(field(L, table, "look", 0, 0, 0xFFFFFFFFll)); }
	lua_getfield(L, table, "droppable");
	if ( !lua_isnil(L, -1) ) { spec.droppable = lua_toboolean(L, -1) != 0 ? 1 : 0; }
	lua_pop(L, 1);
	lua_getfield(L, table, "identified");
	spec.identified = lua_toboolean(L, -1) != 0;
	lua_pop(L, 1);
	return spec;
}

int giveTo(lua_State* L, int slot, int table)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const ItemSpec spec = readItem(L, table);
	if ( !state.world->giveItem(id, slot, spec) ) { return luaL_error(L, "cannot give item %s", spec.item); }
	return 0;
}

int equip(lua_State* L) { return giveTo(L, checkSlot(L, 2), 3); }
int give(lua_State* L) { return giveTo(L, -1, 2); }

int setDroppable(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	state.world->setDroppable(id, checkSlot(L, 2), lua_toboolean(L, 3) != 0);
	return 0;
}

int hasRangedWeapon(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushboolean(L, state.world->hasRangedWeapon(id));
	return 1;
}

int giveQuiver(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	state.world->giveQuiver(id, lua_toboolean(L, 2) != 0);
	return 0;
}

int randomLook(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	checkUnit(L, state, 1, unused);
	lua_pushinteger(L, state.world->randomLook());
	return 1;
}

int pushItemName(lua_State* L, const char* name)
{
	if ( !name ) { return luaL_error(L, "no such item"); }
	lua_pushstring(L, name);
	return 1;
}

int itemAfter(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	checkUnit(L, state, 1, unused);
	const char* const name = luaL_checkstring(L, 2);
	const lua_Integer offset = luaL_checkinteger(L, 3);
	return pushItemName(L, state.world->itemAfter(name, static_cast<int>(offset)));
}

int levelItem(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const category = luaL_checkstring(L, 2);
	const int low = static_cast<int>(luaL_checkinteger(L, 3));
	const int high = static_cast<int>(luaL_checkinteger(L, 4));
	return pushItemName(L, state.world->levelItem(id, category, low, high));
}

int itemWithinValue(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const category = luaL_checkstring(L, 2);
	const int low = static_cast<int>(luaL_checkinteger(L, 3));
	const int high = static_cast<int>(luaL_checkinteger(L, 4));
	return pushItemName(L, state.world->itemWithinValue(id, category, low, high));
}

int bookLook(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	checkUnit(L, state, 1, unused);
	const char* const title = luaL_checkstring(L, 2);
	lua_pushinteger(L, state.world->bookLook(title));
	return 1;
}

int hasLeader(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushboolean(L, state.world->hasLeader(id));
	return 1;
}

void pushUnit(lua_State* L, uint32_t id);

int pushUnitOrNil(lua_State* L, uint32_t id)
{
	if ( id ) { pushUnit(L, id); }
	else { lua_pushnil(L); }
	return 1;
}

int leader(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	return pushUnitOrNil(L, state.world->leader(id));
}

// unit:afflict(effect, ticks [, source])
int afflict(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const effect = luaL_checkstring(L, 2);
	const int ticks = static_cast<int>(luaL_checkinteger(L, 3));
	const uint32_t source = lua_isnoneornil(L, 4) ? 0 : checkUnit(L, state, 4, unused);
	state.world->afflict(id, effect, ticks, source);
	return 0;
}
// unit:strengthen(effect, strength, ticks, source); false if it did not take
int strengthen(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const effect = luaL_checkstring(L, 2);
	const int strength = static_cast<int>(luaL_checkinteger(L, 3));
	const int ticks = static_cast<int>(luaL_checkinteger(L, 4));
	const uint32_t source = lua_isnoneornil(L, 5) ? 0 : checkUnit(L, state, 5, unused);
	lua_pushboolean(L, state.world->strengthen(id, effect, strength, ticks, source));
	return 1;
}
int effectTicks(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushinteger(L, state.world->effectTicks(id, luaL_checkstring(L, 2)));
	return 1;
}
// unit:tell(line [, line_when_spiders_are_filtered])
int tell(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const int line = static_cast<int>(luaL_checkinteger(L, 2));
	state.world->tell(id, line, static_cast<int>(luaL_optinteger(L, 3, line)));
	return 0;
}
int gore(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const int sprite = static_cast<int>(luaL_checkinteger(L, 2));
	const lua_Integer count = luaL_optinteger(L, 3, 1);
	state.world->gore(id, sprite, static_cast<int>(count < 0 ? 0 : count > 16 ? 16 : count));
	return 0;
}
int sparkle(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	state.world->sparkle(id, static_cast<int>(luaL_checkinteger(L, 2)));
	return 0;
}
int stealArmor(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	state.world->stealArmor(id, checkUnit(L, state, 2, unused));
	return 0;
}

// unit:followed(): its leader, or else whoever summoned it
int followed(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	return pushUnitOrNil(L, state.world->followed(id));
}

// unit:summon_follower(monster, partner): a new monster beside this one, following it.
int summonFollower(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const kind = luaL_checkstring(L, 2);
	const bool mutual = lua_toboolean(L, 3) != 0;
	return pushUnitOrNil(L, state.world->summonFollower(id, kind, mutual));
}

int attribute(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const name = luaL_checkstring(L, 2);
	lua_pushstring(L, state.world->attribute(id, name));
	return 1;
}

int setAttribute(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const name = luaL_checkstring(L, 2);
	state.world->setAttribute(id, name, luaL_checkstring(L, 3));
	return 0;
}

int getStat(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const name = luaL_checkstring(L, 2);
	int value = 0;
	if ( !state.world->stat(id, name, value) ) { return luaL_error(L, "unknown stat %s", name); }
	lua_pushinteger(L, value);
	return 1;
}

int setStat(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* const name = luaL_checkstring(L, 2);
	const lua_Integer value = luaL_checkinteger(L, 3);
	if ( value < -1000000 || value > 1000000 || !state.world->setStat(id, name, static_cast<int>(value)) )
	{
		return luaL_error(L, "cannot set stat %s", name);
	}
	return 0;
}

void pushUnit(lua_State* L, uint32_t id)
{
	*static_cast<uint32_t*>(lua_newuserdatauv(L, sizeof(uint32_t), 0)) = id;
	luaL_setmetatable(L, unitType);
}

Modifiers& checkModifiers(lua_State* L, State& state)
{
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	Modifiers* modifiers = state.world->modifiers(id);
	if ( !modifiers ) { luaL_error(L, "unit no longer exists"); }
	return *modifiers;
}

const char* checkSource(lua_State* L, int index)
{
	size_t length = 0;
	const char* source = luaL_checklstring(L, index, &length);
	luaL_argcheck(L, length > 0 && length <= sourceLength && std::strlen(source) == length, index,
		"source must be 1 to 64 characters");
	return source;
}

int checkStat(lua_State* L, const char* name)
{
	const int stat = modifierStat(name);
	if ( stat < 0 ) { luaL_error(L, "unknown modifier %s", name); }
	return stat;
}

// Kept out of line so that setModifier holds no string: a Lua error jumps out of it, and the
// Windows unwinder could otherwise destroy a string that was never made.
#ifdef _MSC_VER
__declspec(noinline)
#else
__attribute__((noinline))
#endif
bool storeModifier(Modifiers& modifiers, const char* source, const ModifierValues& values, int ticks)
{
	return modifiers.set(source, values, ticks);
}

// unit:set_modifier(source, values [, ticks])
int setModifier(lua_State* L)
{
	State& state = self(L);
	Modifiers& modifiers = checkModifiers(L, state);
	const char* source = checkSource(L, 2);
	luaL_checktype(L, 3, LUA_TTABLE);
	ModifierValues values;
	lua_pushnil(L);
	while ( lua_next(L, 3) )
	{
		if ( lua_type(L, -2) != LUA_TSTRING ) { return luaL_error(L, "modifier names must be text"); }
		const int stat = checkStat(L, lua_tostring(L, -2));
		const double amount = luaL_checknumber(L, -1);
		if ( !(amount >= -modifierLimit && amount <= modifierLimit) || amount != std::floor(amount) )
		{
			return luaL_error(L, "modifiers must be whole numbers from %d to %d", -modifierLimit, modifierLimit);
		}
		values.value[stat] = static_cast<int>(amount);
		lua_pop(L, 1);
	}
	const lua_Integer ticks = luaL_optinteger(L, 4, 0);
	luaL_argcheck(L, ticks >= 0 && ticks <= durationLimit, 4, "invalid duration");
	// Nothing below raises a Lua error while the source string is alive.
	const bool added = storeModifier(modifiers, source, values, static_cast<int>(ticks));
	if ( !added ) { return luaL_error(L, "too many modifiers on one unit"); }
	return 0;
}

int clearModifier(lua_State* L)
{
	State& state = self(L);
	Modifiers& modifiers = checkModifiers(L, state);
	const char* source = checkSource(L, 2);
	modifiers.clear(source);
	return 0;
}

// unit:modifier_total(name [, source prefix])
int modifierTotal(lua_State* L)
{
	State& state = self(L);
	Modifiers& modifiers = checkModifiers(L, state);
	const int stat = checkStat(L, luaL_checkstring(L, 2));
	const char* prefix = luaL_optstring(L, 3, "");
	lua_pushinteger(L, modifiers.total(static_cast<ModifierStat>(stat), prefix));
	return 1;
}

int allies(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	uint32_t ids[alliesLimit];
	const int count = state.world->allies(id, ids, alliesLimit);
	lua_createtable(L, count, 0);
	for ( int i = 0; i < count; ++i )
	{
		pushUnit(L, ids[i]);
		lua_rawseti(L, -2, i + 1);
	}
	return 1;
}

// unit:target(): who a monster is after, or nil.
int currentTarget(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t target = state.world->target(checkUnit(L, state, 1, unused));
	if ( target ) { pushUnit(L, target); }
	else { lua_pushnil(L); }
	return 1;
}

// unit:set_target(other [, hold ticks]): false if the monster cannot take that target now.
int setTarget(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const uint32_t other = checkUnit(L, state, 2, unused);
	const lua_Integer hold = luaL_optinteger(L, 3, 0);
	luaL_argcheck(L, hold >= 0 && hold <= holdLimit, 3, "hold must be from 0 to 3000 ticks");
	lua_pushboolean(L, state.world->setTarget(id, other, static_cast<int>(hold)));
	return 1;
}

// unit:enemies(tiles): who a monster could turn on.
int enemies(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const double tiles = luaL_checknumber(L, 2);
	luaL_argcheck(L, tiles >= 0 && tiles <= 64, 2, "distance must be from 0 to 64 tiles");
	uint32_t ids[alliesLimit];
	const int count = state.world->enemies(id, tiles, ids, alliesLimit);
	lua_createtable(L, count, 0);
	for ( int i = 0; i < count; ++i )
	{
		pushUnit(L, ids[i]);
		lua_rawseti(L, -2, i + 1);
	}
	return 1;
}

// unit:has_sight_of(other): whether a monster has an enemy in the open, however far or hidden.
int hasSightOf(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const uint32_t other = checkUnit(L, state, 2, unused);
	lua_pushboolean(L, state.world->hasSightOf(id, other));
	return 1;
}

// unit:can_reach(other): whether a monster has a way to walk there.
int canReach(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const uint32_t other = checkUnit(L, state, 2, unused);
	lua_pushboolean(L, state.world->canReach(id, other));
	return 1;
}

// unit:warn(other)
int warn(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	state.world->warn(id, checkUnit(L, state, 2, unused));
	return 0;
}

int isSneaking(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	lua_pushboolean(L, state.world->sneaking(checkUnit(L, state, 1, unused)));
	return 1;
}

// unit:support(ally, ability): the unit has helped an ally, by whatever ability this names.
int support(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const uint32_t ally = checkUnit(L, state, 2, unused);
	state.world->support(id, ally, luaL_checkstring(L, 3));
	return 0;
}

// unit:set_count(set id)
int setCount(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* set = luaL_checkstring(L, 2);
	for ( const auto& known : state.source->sets )
	{
		if ( known.id == set )
		{
			lua_pushinteger(L, state.world->setCount(id, set));
			return 1;
		}
	}
	return luaL_error(L, "unknown set %s", set);
}

// unit:worn(item id): the blessing of the added item if the unit wears it, otherwise nil.
int worn(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* name = luaL_checkstring(L, 2);
	for ( const auto& item : state.source->items )
	{
		if ( item.second.id != name ) { continue; }
		int blessing = 0;
		if ( state.world->worn(id, item.first, blessing) ) { lua_pushinteger(L, blessing); }
		else { lua_pushnil(L); }
		return 1;
	}
	return luaL_error(L, "unknown added item %s", name);
}

// A position in tiles, from a unit or a table with x and y.
void checkPosition(lua_State* L, State& state, int index, double& x, double& y)
{
	if ( lua_type(L, index) == LUA_TTABLE )
	{
		lua_getfield(L, index, "x");
		lua_getfield(L, index, "y");
		x = luaL_checknumber(L, -2);
		y = luaL_checknumber(L, -1);
		lua_pop(L, 2);
		return;
	}
	UnitState unit;
	checkUnit(L, state, index, unit);
	x = unit.x;
	y = unit.y;
}

int distanceTo(lua_State* L)
{
	State& state = self(L);
	UnitState unit;
	checkUnit(L, state, 1, unit);
	double x = 0, y = 0;
	checkPosition(L, state, 2, x, y);
	lua_pushnumber(L, std::hypot(unit.x - x, unit.y - y));
	return 1;
}

int banner(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	double x = 0, y = 0;
	if ( !state.world->banner(id, x, y) ) { lua_pushnil(L); return 1; }
	lua_createtable(L, 0, 2);
	lua_pushnumber(L, x);
	lua_setfield(L, -2, "x");
	lua_pushnumber(L, y);
	lua_setfield(L, -2, "y");
	return 1;
}

// unit:has_effect(name): the strength of an active effect, otherwise nil.
int hasEffect(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* name = luaL_checkstring(L, 2);
	const int strength = state.world->effect(id, name);
	if ( strength < 0 ) { return luaL_error(L, "unknown effect %s", name); }
	if ( strength ) { lua_pushinteger(L, strength); }
	else { lua_pushnil(L); }
	return 1;
}

// unit:healing_received(): percent of a healing spell or potion the unit gets, 100 without bonuses.
int healingReceived(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushnumber(L, state.world->healingReceived(id));
	return 1;
}

// unit:set_status(effect, strength, ticks): an added status effect; strength 0 ends it.
int setStatus(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* name = luaL_checkstring(L, 2);
	const lua_Integer strength = luaL_checkinteger(L, 3);
	const lua_Integer ticks = luaL_optinteger(L, 4, 0);
	luaL_argcheck(L, strength >= 0 && strength <= 255, 3, "strength must be from 0 to 255");
	luaL_argcheck(L, ticks >= (strength ? 1 : 0) && ticks <= durationLimit, 4, "invalid duration");
	if ( !state.world->setStatus(id, name, static_cast<int>(strength), static_cast<int>(ticks)) )
	{
		return luaL_error(L, "unknown added effect %s", name);
	}
	return 0;
}

// unit:damage(amount [, source])
int damage(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const double amount = std::floor(luaL_checknumber(L, 2));
	if ( !(amount >= 0 && amount <= amountLimit) )
	{
		return luaL_error(L, "amount must be from 0 to %d", amountLimit);
	}
	const uint32_t source = lua_isnoneornil(L, 3) ? id : *static_cast<uint32_t*>(luaL_checkudata(L, 3, unitType));
	state.world->damage(id, static_cast<int>(amount), source);
	return 0;
}

int checkHand(lua_State* L, int index)
{
	const char* const hands[] = { "weapon", "offhand", nullptr };
	return luaL_checkoption(L, index, nullptr, hands);
}

// unit:held("weapon" | "offhand"): { name, cursed }, or nil.
int held(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const int hand = checkHand(L, 2);
	lua_createtable(L, 0, 2);
	bool cursed = false;
	{
		std::string item;
		if ( !state.world->held(id, hand, item, cursed) ) { lua_pushnil(L); return 1; }
		lua_pushlstring(L, item.data(), item.size());
	}
	lua_setfield(L, -2, "name");
	lua_pushboolean(L, cursed);
	lua_setfield(L, -2, "cursed");
	return 1;
}

// unit:unequip("weapon" | "offhand")
int unequip(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushboolean(L, state.world->unequip(id, checkHand(L, 2)));
	return 1;
}

void endAction(State& state, uint32_t unit)
{
	const auto found = state.actions.find(unit);
	if ( found == state.actions.end() ) { return; }
	const Action action = found->second;
	state.actions.erase(found);
	if ( action.holding ) { state.world->release(unit); }
	if ( action.posed ) { state.world->pose(unit, ""); }
	luaL_unref(state.lua, LUA_REGISTRYINDEX, action.reference);
}

// Runs an action up to its next wait, or to its end.
void resumeAction(State& state, uint32_t unit, int arguments)
{
	Action& action = state.actions.at(unit);
	lua_State* thread = action.thread;
	action.running = true;
	lua_sethook(thread, interrupt, LUA_MASKCOUNT, instructionLimit);
	int results = 0;
	++state.running;
	const int status = lua_resume(thread, state.lua, arguments, &results);
	--state.running;
	if ( status == LUA_YIELD )
	{
		lua_pop(thread, results);
		state.actions.at(unit).running = false;
		return;
	}
	if ( status != LUA_OK )
	{
		const char* error = lua_type(thread, -1) == LUA_TSTRING ? lua_tostring(thread, -1) : "Lua error";
		std::string message = std::string("action stopped: ") + error;
		state.world->log(message.c_str());
	}
	endAction(state, unit);
}

// unit:act(function(act) ... end). False if the unit cannot start one now.
int act(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	luaL_checktype(L, 2, LUA_TFUNCTION);
	if ( state.actions.count(id) || !state.world->canAct(id) )
	{
		lua_pushboolean(L, false);
		return 1;
	}
	lua_State* thread = lua_newthread(L);
	const int reference = luaL_ref(L, LUA_REGISTRYINDEX);
	lua_pushvalue(L, 2);
	lua_xmove(L, thread, 1);
	const uint64_t serial = state.nextAction++;
	*static_cast<ActHandle*>(lua_newuserdatauv(thread, sizeof(ActHandle), 0)) = { id, serial };
	luaL_setmetatable(thread, actType);
	Action& action = state.actions[id];
	action.serial = serial;
	action.thread = thread;
	action.reference = reference;
	resumeAction(state, id, 1);
	lua_pushboolean(L, true);
	return 1;
}

// The handle only works inside its own running action.
Action& checkAct(lua_State* L, State& state, uint32_t& unit)
{
	const ActHandle handle = *static_cast<ActHandle*>(luaL_checkudata(L, 1, actType));
	const auto found = state.actions.find(handle.unit);
	if ( found == state.actions.end() || found->second.serial != handle.serial || found->second.thread != L )
	{
		luaL_error(L, "act can only be used inside its own action");
	}
	unit = handle.unit;
	return found->second;
}

// act:hold(category)
int actHold(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	Action& action = checkAct(L, state, unit);
	const char* category = luaL_checkstring(L, 2); // a category, or an item's name
	// A second choice replaces the first, which goes back where it came from.
	if ( action.holding ) { state.world->release(unit); action.holding = false; }
	action.holding = lua_toboolean(L, 3) ? state.world->holdStack(unit, category) : state.world->hold(unit, category);
	lua_pushboolean(L, action.holding);
	return 1;
}

int actWaitForAttack(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	Action& action = checkAct(L, state, unit);
	const lua_Integer limit = luaL_optinteger(L, 2, attackWaitLimit);
	luaL_argcheck(L, limit >= 1 && limit <= durationLimit, 2, "invalid duration");
	action.forAttack = true;
	action.due = state.now + limit;
	return lua_yield(L, 0);
}

// act:skip_attack(): the attack that is ready now does not happen.
int actPose(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	Action& action = checkAct(L, state, unit);
	const char* const name = luaL_checkstring(L, 2);
	if ( !state.world->pose(unit, name) ) { return luaL_error(L, "unknown pose %s", name); }
	action.posed = true;
	return 0;
}
int actPosed(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	const Action& action = checkAct(L, state, unit);
	lua_pushboolean(L, action.posed && state.world->posed(unit));
	return 1;
}
// unit:count(slot): how many are in that stack
int slotCount(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	SlotState out;
	state.world->slot(id, checkSlot(L, 2), out);
	lua_pushinteger(L, out.filled ? out.count : 0);
	return 1;
}
int hasItem(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushboolean(L, state.world->hasItem(id, luaL_checkstring(L, 2)));
	return 1;
}
int perform(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const char* name = luaL_checkstring(L, 2);
	if ( !state.world->perform(id, name) ) { return luaL_error(L, "unknown attack %s", name); }
	return 0;
}
int inStance(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	lua_pushboolean(L, state.world->inStance(id, luaL_checkstring(L, 2)));
	return 1;
}
// unit:teleport_near(target)
int teleportNear(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const uint32_t target = checkUnit(L, state, 2, unused);
	state.world->teleportNear(id, target);
	return 0;
}
int actAttackNow(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	checkAct(L, state, unit);
	state.world->attackNow(unit);
	return 0;
}
int actSkipAttack(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	checkAct(L, state, unit);
	state.skipAttack = true;
	return 0;
}

// act:wait(ticks)
int actWait(lua_State* L)
{
	State& state = self(L);
	uint32_t unit = 0;
	Action& action = checkAct(L, state, unit);
	const lua_Integer ticks = luaL_checkinteger(L, 2);
	luaL_argcheck(L, ticks >= 1 && ticks <= durationLimit, 2, "invalid duration");
	action.forAttack = false;
	action.due = state.now + ticks;
	return lua_yield(L, 0);
}

int setCooldown(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const lua_Integer ticks = luaL_checkinteger(L, 2);
	luaL_argcheck(L, ticks >= 0 && ticks <= durationLimit, 2, "invalid duration");
	state.world->setCooldown(id, static_cast<int>(ticks));
	return 0;
}

int enemiesWithin(lua_State* L)
{
	State& state = self(L);
	UnitState unused;
	const uint32_t id = checkUnit(L, state, 1, unused);
	const double tiles = luaL_checknumber(L, 2);
	luaL_argcheck(L, tiles >= 0 && tiles <= 64, 2, "distance must be from 0 to 64 tiles");
	lua_pushinteger(L, state.world->enemiesWithin(id, tiles));
	return 1;
}

int unitIndex(lua_State* L)
{
	State& state = self(L);
	const uint32_t handle = *static_cast<uint32_t*>(luaL_checkudata(L, 1, unitType));
	const char* key = luaL_checkstring(L, 2);
	UnitState unit;
	// These two work on a unit that is gone, so a script can tell before touching it.
	if ( !std::strcmp(key, "exists") )
	{
		lua_pushboolean(L, state.world && state.world->unit(handle, unit));
		return 1;
	}
	if ( !std::strcmp(key, "id") ) { lua_pushinteger(L, handle); return 1; }
	const uint32_t id = checkUnit(L, state, 1, unit);
	if ( !std::strcmp(key, "hp") ) { lua_pushinteger(L, unit.hp); }
	else if ( !std::strcmp(key, "max_hp") ) { lua_pushinteger(L, unit.maxHp); }
	else if ( !std::strcmp(key, "mp") ) { lua_pushinteger(L, unit.mp); }
	else if ( !std::strcmp(key, "max_mp") ) { lua_pushinteger(L, unit.maxMp); }
	else if ( !std::strcmp(key, "race") ) { lua_pushstring(L, unit.race); }
	else if ( !std::strcmp(key, "class") ) { lua_pushstring(L, unit.classId); }
	else if ( !std::strcmp(key, "x") ) { lua_pushnumber(L, unit.x); }
	else if ( !std::strcmp(key, "y") ) { lua_pushnumber(L, unit.y); }
	else if ( !std::strcmp(key, "ac") ) { lua_pushinteger(L, state.world->ac(id)); }
	else if ( !std::strcmp(key, "monster") ) { lua_pushstring(L, unit.monster); }
	else if ( !std::strcmp(key, "creature") ) { lua_pushstring(L, unit.creature); }
	else if ( !std::strcmp(key, "name") ) { lua_pushstring(L, unit.name); }
	else if ( !std::strcmp(key, "teleport_near") ) { pushFunction(L, state, teleportNear); }
	else if ( !std::strcmp(key, "count") ) { pushFunction(L, state, slotCount); }
	else if ( !std::strcmp(key, "has_item") ) { pushFunction(L, state, hasItem); }
	else if ( !std::strcmp(key, "perform") ) { pushFunction(L, state, perform); }
	else if ( !std::strcmp(key, "in_stance") ) { pushFunction(L, state, inStance); }
	else if ( !std::strcmp(key, "followed") ) { pushFunction(L, state, followed); }
	else if ( !std::strcmp(key, "afflict") ) { pushFunction(L, state, afflict); }
	else if ( !std::strcmp(key, "strengthen") ) { pushFunction(L, state, strengthen); }
	else if ( !std::strcmp(key, "effect_ticks") ) { pushFunction(L, state, effectTicks); }
	else if ( !std::strcmp(key, "tell") ) { pushFunction(L, state, tell); }
	else if ( !std::strcmp(key, "gore") ) { pushFunction(L, state, gore); }
	else if ( !std::strcmp(key, "sparkle") ) { pushFunction(L, state, sparkle); }
	else if ( !std::strcmp(key, "steal_armor") ) { pushFunction(L, state, stealArmor); }
	else if ( !std::strcmp(key, "is_player") ) { lua_pushboolean(L, unit.player); }
	else if ( !std::strcmp(key, "strafe") ) { lua_pushinteger(L, unit.strafe); }
	else if ( !std::strcmp(key, "cooldown") ) { lua_pushinteger(L, state.world->cooldown(id)); }
	else if ( !std::strcmp(key, "set_cooldown") ) { pushFunction(L, state, setCooldown); }
	else if ( !std::strcmp(key, "act") ) { pushFunction(L, state, act); }
	else if ( !std::strcmp(key, "enemies_within") ) { pushFunction(L, state, enemiesWithin); }
	else if ( !std::strcmp(key, "enemies") ) { pushFunction(L, state, enemies); }
	else if ( !std::strcmp(key, "target") ) { pushFunction(L, state, currentTarget); }
	else if ( !std::strcmp(key, "set_target") ) { pushFunction(L, state, setTarget); }
	else if ( !std::strcmp(key, "can_reach") ) { pushFunction(L, state, canReach); }
	else if ( !std::strcmp(key, "has_sight_of") ) { pushFunction(L, state, hasSightOf); }
	else if ( !std::strcmp(key, "warn") ) { pushFunction(L, state, warn); }
	else if ( !std::strcmp(key, "is_sneaking") ) { pushFunction(L, state, isSneaking); }
	else if ( !std::strcmp(key, "support") ) { pushFunction(L, state, support); }
	else if ( !std::strcmp(key, "set_modifier") ) { pushFunction(L, state, setModifier); }
	else if ( !std::strcmp(key, "clear_modifier") ) { pushFunction(L, state, clearModifier); }
	else if ( !std::strcmp(key, "modifier_total") ) { pushFunction(L, state, modifierTotal); }
	else if ( !std::strcmp(key, "set_count") ) { pushFunction(L, state, setCount); }
	else if ( !std::strcmp(key, "worn") ) { pushFunction(L, state, worn); }
	else if ( !std::strcmp(key, "allies") ) { pushFunction(L, state, allies); }
	else if ( !std::strcmp(key, "distance_to") ) { pushFunction(L, state, distanceTo); }
	else if ( !std::strcmp(key, "banner") ) { pushFunction(L, state, banner); }
	else if ( !std::strcmp(key, "held") ) { pushFunction(L, state, held); }
	else if ( !std::strcmp(key, "unequip") ) { pushFunction(L, state, unequip); }
	else if ( !std::strcmp(key, "has_effect") ) { pushFunction(L, state, hasEffect); }
	else if ( !std::strcmp(key, "equipped") ) { pushFunction(L, state, equipped); }
	else if ( !std::strcmp(key, "slot_enabled") ) { pushFunction(L, state, slotEnabled); }
	else if ( !std::strcmp(key, "slot_open") ) { pushFunction(L, state, slotOpen); }
	else if ( !std::strcmp(key, "holds") ) { pushFunction(L, state, holds); }
	else if ( !std::strcmp(key, "equip") ) { pushFunction(L, state, equip); }
	else if ( !std::strcmp(key, "set_droppable") ) { pushFunction(L, state, setDroppable); }
	else if ( !std::strcmp(key, "give") ) { pushFunction(L, state, give); }
	else if ( !std::strcmp(key, "has_ranged_weapon") ) { pushFunction(L, state, hasRangedWeapon); }
	else if ( !std::strcmp(key, "give_quiver") ) { pushFunction(L, state, giveQuiver); }
	else if ( !std::strcmp(key, "random_look") ) { pushFunction(L, state, randomLook); }
	else if ( !std::strcmp(key, "item_after") ) { pushFunction(L, state, itemAfter); }
	else if ( !std::strcmp(key, "level_item") ) { pushFunction(L, state, levelItem); }
	else if ( !std::strcmp(key, "item_within_value") ) { pushFunction(L, state, itemWithinValue); }
	else if ( !std::strcmp(key, "book_look") ) { pushFunction(L, state, bookLook); }
	else if ( !std::strcmp(key, "has_leader") ) { pushFunction(L, state, hasLeader); }
	else if ( !std::strcmp(key, "leader") ) { pushFunction(L, state, leader); }
	else if ( !std::strcmp(key, "summon_follower") ) { pushFunction(L, state, summonFollower); }
	else if ( !std::strcmp(key, "attribute") ) { pushFunction(L, state, attribute); }
	else if ( !std::strcmp(key, "set_attribute") ) { pushFunction(L, state, setAttribute); }
	else if ( !std::strcmp(key, "stat") ) { pushFunction(L, state, getStat); }
	else if ( !std::strcmp(key, "set_stat") ) { pushFunction(L, state, setStat); }
	else if ( !std::strcmp(key, "damage") ) { pushFunction(L, state, damage); }
	else if ( !std::strcmp(key, "heal") ) { pushFunction(L, state, unitMethod<&World::heal>); }
	else if ( !std::strcmp(key, "healing_received") ) { pushFunction(L, state, healingReceived); }
	else if ( !std::strcmp(key, "set_status") ) { pushFunction(L, state, setStatus); }
	else if ( !std::strcmp(key, "restore_mp") ) { pushFunction(L, state, unitMethod<&World::restoreMp>); }
	else if ( !std::strcmp(key, "spend_mp") ) { pushFunction(L, state, unitMethod<&World::spendMp>); }
	else if ( !std::strcmp(key, "add_max_hp") ) { pushFunction(L, state, unitMethod<&World::addMaxHp>); }
	else if ( !std::strcmp(key, "add_max_mp") ) { pushFunction(L, state, unitMethod<&World::addMaxMp>); }
	else { return luaL_error(L, "unit has no field %s", key); }
	return 1;
}

// math.random([m [, n]]) on the engine's generator.
int mathRandom(lua_State* L)
{
	State& state = self(L);
	const int args = lua_gettop(L);
	if ( !args )
	{
		constexpr int steps = 1 << 30;
		lua_pushnumber(L, state.world ? state.world->random(steps) / static_cast<double>(steps) : 0.0);
		return 1;
	}
	const lua_Integer low = args == 1 ? 1 : luaL_checkinteger(L, 1);
	const lua_Integer high = luaL_checkinteger(L, args == 1 ? 1 : 2);
	if ( low > high || low < -1000000 || high > 1000000 ) { return luaL_error(L, "invalid random range"); }
	const int count = static_cast<int>(high - low + 1);
	lua_pushinteger(L, low + (state.world ? state.world->random(count) : 0));
	return 1;
}

void removeGlobal(lua_State* L, const char* table, const char* name)
{
	if ( table ) { lua_getglobal(L, table); }
	else { lua_pushglobaltable(L); }
	lua_pushnil(L);
	lua_setfield(L, -2, name);
	lua_pop(L, 1);
}

// Only libraries without files, processes, modules or clocks. pcall would let a script swallow
// the instruction limit, and metatables would allow finalizers that run outside it.
int setup(lua_State* L)
{
	State& state = *static_cast<State*>(lua_touserdata(L, 1));
	const luaL_Reg libraries[] = {
		{ "_G", luaopen_base }, { LUA_MATHLIBNAME, luaopen_math },
		{ LUA_STRLIBNAME, luaopen_string }, { LUA_TABLIBNAME, luaopen_table },
	};
	for ( const auto& library : libraries )
	{
		luaL_requiref(L, library.name, library.func, 1);
		lua_pop(L, 1);
	}
	for ( const char* name : { "dofile", "loadfile", "load", "print", "warn", "collectgarbage", "pcall",
		"xpcall", "getmetatable", "setmetatable", "rawequal", "rawlen", "rawget", "rawset", "_G" } )
	{
		removeGlobal(L, nullptr, name);
	}
	removeGlobal(L, LUA_STRLIBNAME, "dump");
	removeGlobal(L, LUA_MATHLIBNAME, "randomseed");
	lua_getglobal(L, LUA_MATHLIBNAME);
	pushFunction(L, state, mathRandom);
	lua_setfield(L, -2, "random");
	lua_pop(L, 1);

	pushFunction(L, state, subscribe);
	lua_setglobal(L, "on");
	const luaL_Reg timers[] = {
		{ "set_timeout", setTimer<false> }, { "set_interval", setTimer<true> },
		{ "clear_timeout", clearTimer }, { "clear_interval", clearTimer },
	};
	for ( const auto& timer : timers )
	{
		pushFunction(L, state, timer.func);
		lua_setglobal(L, timer.name);
	}
	lua_createtable(L, 0, 1);
	pushFunction(L, state, contentGet);
	lua_setfield(L, -2, "get");
	lua_setglobal(L, "content");

	luaL_newmetatable(L, actType);
	lua_createtable(L, 0, 4);
	const luaL_Reg actions[] = { { "hold", actHold }, { "wait", actWait }, { "wait_for_attack", actWaitForAttack },
		{ "skip_attack", actSkipAttack }, { "pose", actPose }, { "attack_now", actAttackNow }, { "posed", actPosed } };
	for ( const auto& method : actions )
	{
		pushFunction(L, state, method.func);
		lua_setfield(L, -2, method.name);
	}
	lua_setfield(L, -2, "__index");
	lua_pushboolean(L, 0);
	lua_setfield(L, -2, "__metatable");
	lua_pop(L, 1);

	luaL_newmetatable(L, unitType);
	pushFunction(L, state, unitIndex);
	lua_setfield(L, -2, "__index");
	lua_pushboolean(L, 0);
	lua_setfield(L, -2, "__metatable");
	lua_pop(L, 1);
	return 0;
}

// Each script gets its own globals, falling back to the shared libraries.
int runScript(lua_State* L)
{
	State& state = *static_cast<State*>(lua_touserdata(L, 1));
	const std::string& code = *state.code;
	if ( luaL_loadbufferx(L, code.data(), code.size(), state.loading->c_str(), "t") != LUA_OK )
	{
		return lua_error(L);
	}
	lua_createtable(L, 0, 0);
	lua_createtable(L, 0, 1);
	lua_pushglobaltable(L);
	lua_setfield(L, -2, "__index");
	lua_setmetatable(L, -2);
	if ( !lua_setupvalue(L, -2, 1) ) { lua_pop(L, 1); } // a chunk that uses no globals
	lua_call(L, 0, 0);
	return 0;
}

struct Call
{
	const Handler& handler;
	const Event& event;
	int minutes;
	int strength;
	bool cancel;
	int amount;
	const char* attack; // static text, so dispatch holds nothing that needs destroying
	bool hidden;        // monster_look: e.model was false
	char model[48];     // monster_look: e.model was the name of a held model
	int sound;
};

// A field a handler may change: a whole number from 1 to limit.
int readBack(lua_State* L, const char* field, int limit)
{
	lua_getfield(L, -1, field);
	int whole = 0;
	const lua_Integer value = lua_type(L, -1) == LUA_TNUMBER ? lua_tointegerx(L, -1, &whole) : 0;
	if ( !whole || value < 1 || value > limit )
	{
		return luaL_error(L, "e.%s must be a whole number from 1 to %d", field, limit);
	}
	lua_pop(L, 1);
	return static_cast<int>(value);
}

void setText(lua_State* L, const char* key, const std::string& value)
{
	if ( value.empty() ) { return; }
	lua_pushlstring(L, value.data(), value.size());
	lua_setfield(L, -2, key);
}

int dispatch(lua_State* L)
{
	Call& call = *static_cast<Call*>(lua_touserdata(L, 1));
	const bool consume = call.event.name == "before_consume";
	const bool durability = call.event.name == "before_durability_loss";
	lua_rawgeti(L, LUA_REGISTRYINDEX, call.handler.function);
	lua_createtable(L, 0, 12);
	setText(L, "class", call.event.classId);
	setText(L, "item", call.event.item);
	setText(L, "category", call.event.category);
	setText(L, "spell", call.event.spell);
	setText(L, "set", call.event.set);
	setText(L, "type", call.event.type);
	if ( durability )
	{
		lua_pushboolean(L, call.event.ranged);
		lua_setfield(L, -2, "ranged");
	}
	if ( call.event.name == "monster_attack" || call.event.name == "monster_think"
		|| call.event.name == "monster_recover" || call.event.name == "monster_strike" )
	{
		lua_pushboolean(L, call.event.graze);
		lua_setfield(L, -2, "graze");
		lua_pushboolean(L, call.event.charged);
		lua_setfield(L, -2, "charged");
		lua_pushboolean(L, call.event.spellbook);
		lua_setfield(L, -2, "spellbook");
		setText(L, "monster", call.event.monster);
		setText(L, "variant", call.event.variant);
		lua_pushnumber(L, call.event.distance);
		lua_setfield(L, -2, "distance");
		lua_pushboolean(L, call.event.ranged);
		lua_setfield(L, -2, "ranged");
		lua_pushboolean(L, call.event.armed);
		lua_setfield(L, -2, "armed");
		if ( call.event.target )
		{
			pushUnit(L, call.event.target);
			lua_setfield(L, -2, "target");
		}
		if ( *call.attack )
		{
			lua_pushstring(L, call.attack);
			lua_setfield(L, -2, "attack");
		}
	}
	if ( call.event.name == "monster_damaged" || call.event.name == "monster_target" )
	{
		setText(L, "monster", call.event.monster);
		setText(L, "variant", call.event.variant);
	}
	if ( call.event.name == "monster_damaged" )
	{
		lua_pushinteger(L, call.event.amount);
		lua_setfield(L, -2, "amount");
		if ( call.event.attacker )
		{
			pushUnit(L, call.event.attacker);
			lua_setfield(L, -2, "attacker");
		}
	}
	if ( call.event.name == "monster_target" )
	{
		pushUnit(L, call.event.target);
		lua_setfield(L, -2, "target");
		lua_pushnumber(L, call.event.distance);
		lua_setfield(L, -2, "distance");
	}
	if ( call.event.name == "monster_spawn" )
	{
		setText(L, "monster", call.event.monster);
		setText(L, "variant", call.event.variant);
		lua_pushinteger(L, call.event.floor);
		lua_setfield(L, -2, "floor");
		lua_pushinteger(L, call.event.defaultItems);
		lua_setfield(L, -2, "default_items");
		lua_createtable(L, 0, static_cast<int>(call.event.traits.size()));
		for ( const auto& trait : call.event.traits )
		{
			lua_pushinteger(L, trait.second);
			lua_setfield(L, -2, trait.first.c_str());
		}
		lua_setfield(L, -2, "traits");
	}
	const bool look = call.event.name == "monster_look";
	if ( look )
	{
		setText(L, "monster", call.event.monster);
		setText(L, "variant", call.event.variant);
		setText(L, "slot", call.event.slot);
		setText(L, "kind", call.event.kind);
		if ( call.hidden ) { lua_pushboolean(L, false); lua_setfield(L, -2, "model"); }
		else if ( call.model[0] ) { lua_pushstring(L, call.model); lua_setfield(L, -2, "model"); }
	}
	const bool sound = call.event.name == "monster_sound";
	if ( sound )
	{
		setText(L, "monster", call.event.monster);
		setText(L, "variant", call.event.variant);
		setText(L, "moment", call.event.moment);
		if ( call.sound < 0 ) { lua_pushboolean(L, false); }
		else { lua_pushinteger(L, call.sound); }
		lua_setfield(L, -2, "sound");
	}
	if ( call.event.name == "equipment_changed" )
	{
		lua_createtable(L, 0, 2);
		unsigned bit = 1;
		for ( const char* slot : slotNames )
		{
			if ( call.event.changed & bit )
			{
				lua_pushboolean(L, true);
				lua_setfield(L, -2, slot);
			}
			bit <<= 1;
		}
		lua_setfield(L, -2, "changed");
	}
	const bool hurt = call.event.name == "before_damage";
	if ( hurt )
	{
		lua_pushboolean(L, call.event.blocked);
		lua_setfield(L, -2, "blocked");
		lua_pushinteger(L, call.amount);
		lua_setfield(L, -2, "amount");
	}
	if ( call.event.name == "meal_buff" )
	{
		setText(L, "effect", call.event.effect);
		lua_pushinteger(L, call.event.strength);
		lua_setfield(L, -2, "strength");
		lua_pushinteger(L, call.event.ticks);
		lua_setfield(L, -2, "ticks");
	}
	if ( call.event.name == "ally_support" )
	{
		pushUnit(L, call.event.target);
		lua_setfield(L, -2, "target");
		setText(L, "ability", call.event.ability);
	}
	if ( call.event.name == "player_heal" )
	{
		pushUnit(L, call.event.target);
		lua_setfield(L, -2, "target");
		lua_pushinteger(L, call.event.amount);
		lua_setfield(L, -2, "amount");
	}
	if ( call.event.name == "spell_hit" )
	{
		pushUnit(L, call.event.target);
		lua_setfield(L, -2, "target");
		lua_pushinteger(L, call.event.power);
		lua_setfield(L, -2, "power");
	}
	if ( durability )
	{
		lua_pushboolean(L, call.cancel);
		lua_setfield(L, -2, "cancel");
	}
	pushUnit(L, call.event.unit);
	lua_setfield(L, -2, "unit");
	if ( consume )
	{
		lua_pushinteger(L, call.minutes);
		lua_setfield(L, -2, "minutes");
		lua_pushinteger(L, call.strength);
		lua_setfield(L, -2, "strength");
	}
	if ( call.event.name == "update" )
	{
		lua_pushinteger(L, call.event.ticks);
		lua_setfield(L, -2, "ticks");
		lua_pushinteger(L, call.event.floor);
		lua_setfield(L, -2, "floor");
	}
	// Keep the event table below the call so changed fields can be read back.
	lua_insert(L, -2);
	lua_pushvalue(L, -2);
	lua_call(L, 1, 0);
	if ( look )
	{
		lua_getfield(L, -1, "model");
		size_t length = 0;
		const char* const name = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : nullptr;
		if ( lua_isnil(L, -1) ) { call.hidden = false; call.model[0] = 0; }
		else if ( lua_isboolean(L, -1) && !lua_toboolean(L, -1) ) { call.hidden = true; call.model[0] = 0; }
		else if ( name && length > 0 && length < sizeof(call.model) )
		{
			call.hidden = false;
			std::memcpy(call.model, name, length + 1);
		}
		else { return luaL_error(L, "e.model must be a held model's name, false or nil"); }
		lua_pop(L, 1);
	}
	if ( sound )
	{
		lua_getfield(L, -1, "sound");
		int whole = 0;
		const lua_Integer value = lua_type(L, -1) == LUA_TNUMBER ? lua_tointegerx(L, -1, &whole) : 0;
		if ( lua_isboolean(L, -1) && !lua_toboolean(L, -1) ) { call.sound = -1; }
		else if ( whole && (value == call.sound || (value >= 0 && value < soundLimit)) )
		{
			call.sound = static_cast<int>(value);
		}
		else { return luaL_error(L, "e.sound must be a sound number from 0 to %d, or false", soundLimit - 1); }
		lua_pop(L, 1);
	}
	if ( consume )
	{
		const int minutes = readBack(L, "minutes", minutesLimit);
		call.strength = readBack(L, "strength", strengthLimit);
		call.minutes = minutes;
	}
	if ( hurt )
	{
		lua_getfield(L, -1, "amount");
		const double amount = lua_type(L, -1) == LUA_TNUMBER ? std::floor(lua_tonumber(L, -1)) : -1.0;
		if ( !(amount >= 0 && amount <= damageLimit) )
		{
			return luaL_error(L, "e.amount must be from 0 to %d", damageLimit);
		}
		call.amount = static_cast<int>(amount);
		lua_pop(L, 1);
	}
	if ( durability )
	{
		lua_getfield(L, -1, "cancel");
		if ( !lua_isboolean(L, -1) ) { return luaL_error(L, "e.cancel must be true or false"); }
		call.cancel = lua_toboolean(L, -1) != 0;
		lua_pop(L, 1);
	}
	if ( call.event.name == "monster_attack" )
	{
		lua_getfield(L, -1, "attack");
		if ( !lua_isnil(L, -1) )
		{
			const char* const attacks[] = { "slam", "swing", nullptr };
			call.attack = attacks[luaL_checkoption(L, -1, nullptr, attacks)];
		}
		lua_pop(L, 1);
	}
	return 0;
}

int runTimer(lua_State* L)
{
	lua_rawgeti(L, LUA_REGISTRYINDEX, *static_cast<int*>(lua_touserdata(L, 1)));
	lua_call(L, 0, 0);
	return 0;
}

bool protectedCall(State& state, lua_CFunction function, void* argument, std::string& error)
{
	lua_State* L = state.lua;
	lua_sethook(L, interrupt, LUA_MASKCOUNT, instructionLimit);
	lua_pushcfunction(L, function);
	lua_pushlightuserdata(L, argument);
	++state.running;
	const bool ok = lua_pcall(L, 1, 0, 0) == LUA_OK;
	--state.running;
	if ( !ok )
	{
		error = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "Lua error";
	}
	lua_settop(L, 0);
	return ok;
}

bool matches(const Handler& handler, const Event& event)
{
	if ( handler.disabled || handler.event != event.name ) { return false; }
	for ( const auto& filter : handler.filters )
	{
		const std::string& value = filter.first == "class" ? event.classId
			: filter.first == "item" ? event.item
			: filter.first == "category" ? event.category
			: filter.first == "set" ? event.set
			: filter.first == "monster" ? event.monster
			: filter.first == "variant" ? event.variant
			: filter.first == "type" ? event.type : event.spell;
		if ( value != filter.second ) { return false; }
	}
	return true;
}
}

Session::Session() = default;
Session::~Session() = default;

void Session::close() { state.reset(); }

bool Session::loaded() const { return state != nullptr; }

bool Session::load(const Package& source, World* world, std::string& error)
{
	close();
	std::unique_ptr<State> next(new State);
	next->source = &source;
	next->world = world;
	next->lua = lua_newstate(allocate, &next->used);
	if ( !next->lua ) { error = "could not allocate Lua state"; return false; }
	if ( !protectedCall(*next, setup, next.get(), error) ) { return false; }
	const auto run = [&](const std::string& name, const std::string& code) {
		next->loading = &name;
		next->code = &code;
		if ( protectedCall(*next, runScript, next.get(), error) ) { return true; }
		if ( error.find(name) == std::string::npos ) { error = name + " " + error; }
		return false;
	};
	// The engine's own behavior first, then the package in path order. A package script at
	// lua/builtin/<name> replaces the engine's script of that name.
	for ( const auto& script : builtinScripts )
	{
		if ( source.scripts.count(std::string("lua/") + script.first) ) { continue; }
		if ( !run(script.first, script.second) ) { return false; }
	}
	for ( const auto& script : source.scripts )
	{
		if ( !run(script.first, script.second) ) { return false; }
	}
	next->loading = nullptr;
	next->code = nullptr;
	// Lower priority first, then script path and registration order.
	std::stable_sort(next->handlers.begin(), next->handlers.end(),
		[](const Handler& a, const Handler& b) { return a.priority < b.priority; });
	state = std::move(next);
	return true;
}

void Session::tick()
{
	if ( !state || !state->world ) { return; }
	++state->now;
	std::vector<uint32_t> acting;
	for ( const auto& action : state->actions ) { acting.push_back(action.first); }
	for ( const uint32_t unit : acting )
	{
		const auto found = state->actions.find(unit);
		if ( found == state->actions.end() ) { continue; }
		const Action& action = found->second;
		if ( !state->world->canAct(unit) || (action.forAttack && action.due <= state->now) )
		{
			endAction(*state, unit);
		}
		else if ( action.due <= state->now ) { resumeAction(*state, unit, 0); }
	}
	// Collect first: a callback may start or clear timers.
	std::vector<lua_Integer> due;
	for ( const auto& timer : state->timers )
	{
		if ( timer.second.due <= state->now ) { due.push_back(timer.first); }
	}
	for ( const lua_Integer handle : due )
	{
		auto found = state->timers.find(handle);
		if ( found == state->timers.end() ) { continue; } // cleared by an earlier callback
		int function = found->second.function;
		std::string error;
		const bool ok = protectedCall(*state, runTimer, &function, error);
		// The callback may have cleared its own timer.
		found = state->timers.find(handle);
		if ( found != state->timers.end() )
		{
			if ( ok && found->second.interval )
			{
				found->second.due = state->now + found->second.interval;
			}
			else
			{
				luaL_unref(state->lua, LUA_REGISTRYINDEX, found->second.function);
				state->timers.erase(found);
			}
		}
		if ( !ok )
		{
			lua_gc(state->lua, LUA_GCCOLLECT);
			const std::string message = "timer stopped: " + error;
			state->world->log(message.c_str());
		}
	}
}

bool Session::acting(uint32_t unit) const { return state && state->actions.count(unit) != 0; }

void Session::attackReady(uint32_t unit)
{
	if ( !state || !state->world ) { return; }
	const auto found = state->actions.find(unit);
	if ( found == state->actions.end() || !found->second.forAttack || found->second.running ) { return; }
	if ( !state->world->canAct(unit) ) { endAction(*state, unit); return; }
	resumeAction(*state, unit, 0);
}

bool Session::takeSkipAttack()
{
	if ( !state || !state->skipAttack ) { return false; }
	state->skipAttack = false;
	return true;
}

bool Session::running() const { return state && state->running > 0; }

bool Session::handles(const char* event) const
{
	return state && std::any_of(state->handlers.begin(), state->handlers.end(),
		[event](const Handler& handler) { return !handler.disabled && handler.event == event; });
}

void Session::cancelActions()
{
	while ( state && !state->actions.empty() ) { endAction(*state, state->actions.begin()->first); }
}

void Session::fire(Event& event)
{
	if ( !state || !state->world ) { return; }
	const bool spawning = event.name == "monster_spawn";
	if ( spawning ) { state->world->beginSpawn(event.unit); }
	for ( auto& handler : state->handlers )
	{
		if ( !matches(handler, event) ) { continue; }
		const char* attack = event.attack == "slam" ? "slam" : event.attack == "swing" ? "swing" : "";
		Call call{ handler, event, event.minutes, event.strength, event.cancel, event.amount, attack, event.hidden, {}, event.sound };
		std::strncpy(call.model, event.model.c_str(), sizeof(call.model) - 1);
		std::string error;
		if ( protectedCall(*state, dispatch, &call, error) )
		{
			event.minutes = call.minutes;
			event.strength = call.strength;
			event.cancel = call.cancel;
			event.amount = call.amount;
			event.attack = call.attack;
			event.hidden = call.hidden;
			event.model = call.model;
			event.sound = call.sound;
			continue;
		}
		handler.disabled = true;
		lua_gc(state->lua, LUA_GCCOLLECT);
		const std::string message = handler.id + " disabled: " + error;
		state->world->log(message.c_str());
	}
	if ( spawning ) { state->world->endSpawn(); }
}
}
}
