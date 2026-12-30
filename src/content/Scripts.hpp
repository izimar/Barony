#pragma once
#include "ContentManager.hpp"
#include <cstdint>
#include <memory>
#include <string>

namespace Overhaul
{
namespace Scripting
{
struct UnitState
{
	int hp = 0, maxHp = 0, mp = 0, maxMp = 0;
	const char* classId = ""; // class name without the class_ prefix, static storage
};

// What scripts can reach in the game. Scripts hold unit ids, never pointers.
class World
{
public:
	virtual ~World() = default;
	virtual bool unit(uint32_t id, UnitState& out) = 0; // false once the unit is gone
	virtual void heal(uint32_t id, int amount) = 0;
	virtual void restoreMp(uint32_t id, int amount) = 0;
	virtual void addMaxHp(uint32_t id, int amount) = 0;
	virtual void addMaxMp(uint32_t id, int amount) = 0;
	virtual int random(int count) = 0; // 0 to count - 1
	virtual void log(const char* message) = 0;
};

struct Event
{
	std::string name;     // run_start, before_consume or spell_cast
	uint32_t unit = 0;
	std::string classId;  // the unit's class
	std::string item;     // before_consume: item name
	std::string category; // before_consume: "ration"
	std::string spell;    // spell_cast: "rally"
	int minutes = 0;      // before_consume: handlers may change this
};

// One Lua state holding every handler the package registered.
class Session
{
public:
	Session();
	~Session();
	Session(const Session&) = delete;
	Session& operator=(const Session&) = delete;

	// Runs every script once to collect on(...) calls. The package and world must outlive the
	// session. Without a world the scripts can be checked but no events fired.
	bool load(const Package& source, World* world, std::string& error);
	void close();
	bool loaded() const;
	// Runs matching handlers. A failing handler is logged and disabled until the next load.
	void fire(Event& event);

	struct State;
private:
	std::unique_ptr<State> state;
};
}
}
