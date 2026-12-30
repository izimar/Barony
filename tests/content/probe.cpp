#include "content/ContentManager.hpp"
#include "content/Scripts.hpp"
#include <physfs.h>
#include "content/LobbyCompatibility.hpp"
#include "content/MonsterSkins.hpp"
#include "content/Scenery.hpp"
#include <iostream>

// Stands in for the game: one player whose rewards are only counted.
struct FakeWorld : Overhaul::Scripting::World
{
	uint32_t present = 1;
	const char* classId = "";
	int hp = 0, mp = 0, maxHp = 0, maxMp = 0;
	bool unit(uint32_t id, Overhaul::Scripting::UnitState& out) override
	{
		if ( id != present ) { return false; }
		out = { 17, 30, 9, 20, classId };
		return true;
	}
	void heal(uint32_t, int amount) override { hp += amount; }
	void restoreMp(uint32_t, int amount) override { mp += amount; }
	void addMaxHp(uint32_t, int amount) override { maxHp += amount; }
	void addMaxMp(uint32_t, int amount) override { maxMp += amount; }
	int random(int count) override { return count - 1; }
	void log(const char* message) override { std::cout << "log " << message << '\n'; }
};

int main(int argc, char** argv)
{
	using namespace Overhaul::Lobby;
	namespace skins = Overhaul::MonsterSkins;
	if ( skins::frame(1066) != skins::rat + 5 || skins::frame(1073) != skins::rat + 12
		|| skins::frame(1117) != skins::slime + 11 || skins::frame(1397) != skins::skeleton - 1
		|| skins::frame(1103) != skins::skeleton || skins::frame(1095) != skins::shadow
		|| skins::radius(skins::frame(131)) != 5 || skins::radius(skins::frame(210)) != 6
		|| skins::radius(skins::frame(180)) != 0 ) { return 8; }
	namespace scenery = Overhaul::Scenery;
	if ( scenery::resolve(scenery::lit) != 0 ) { return 10; } // nothing loaded
	scenery::models().first = 100;
	scenery::models().count = 3;
	if ( scenery::resolve(scenery::lit + 2) != 102 || scenery::resolve(scenery::glowing) != 100
		|| scenery::resolve(scenery::lit + 3) != 0 || scenery::resolve(673) != 0
		|| scenery::isReference(673) || scenery::isGlowing(scenery::lit) || !scenery::isGlowing(scenery::glowing + 1)
		|| !scenery::isModel(102) || scenery::isModel(103) || scenery::isModel(99) ) { return 10; }
	scenery::models() = {};
	unsigned char packet[joinSize] = {};
	const std::string digest(64, 'B');
	if ( !write(packet, sizeof(packet), "v5.0.2", digest)
		|| !matches(packet, joinSize, "v5.0.2", digest)
		|| matches(packet, joinSize, "v5.0.2", std::string(64, '0'))
		|| matches(packet, joinSize, "v5.0.3", digest)
		|| matches(packet, 69, "v5.0.2", digest)
		|| matches(packet, joinSize, "v5.0.2", "") ) { return 6; }
	packet[protocolOffset]++;
	if ( matches(packet, joinSize, "v5.0.2", digest) ) { return 7; }
	if ( (argc != 2 && argc != 3) || !PHYSFS_init(argv[0]) ) { return 2; }
	std::string error;
	const std::string root(argv[1]);
	const bool mounted = Overhaul::mount(root, error);
	const auto& pkg = Overhaul::package();
	int result = 0;
	if ( !mounted )
	{
		std::cout << error << '\n';
		result = PHYSFS_exists("content/content.json") || !pkg.root.empty() ? 3 : 1;
	}
	else if ( argc == 3 && std::string(argv[2]) == "--files" )
	{
		for ( const auto& file : pkg.files )
		{
			// Confirm actual PhysFS reads, including native game-relative paths.
			auto* stream = PHYSFS_openRead(("content/" + file).c_str());
			if ( !stream || !PHYSFS_close(stream) ) { result = 9; }
			if ( file.compare(0, 5, "game/") == 0 )
			{
				auto* native = PHYSFS_openRead(file.substr(5).c_str());
				if ( !native || !PHYSFS_close(native) ) { result = 9; }
			}
			std::cout << file << '\n';
		}
	}
	else if ( argc == 3 && std::string(argv[2]) == "--native-abilities" )
	{
		std::cout << pkg.captain.rally_cost << ' ' << pkg.captain.rally_seconds << ' ' << pkg.captain.rally_ac
			<< ' ' << pkg.captain.rally_mp_interval << ' ' << pkg.captain.presence_divisor << ' ' << pkg.cook.double_percent << '\n';
	}
	else
	{
		auto source = PHYSFS_getRealDir("data/gameplaymodifiers.json");
		if ( !source || !Overhaul::isPackagePath(source) || !Overhaul::isPackagePath(root)
			|| !pkg.findData("classes/captain")
			|| Overhaul::isPackagePath(root + "/unrelated") ) { result = 4; }
		if ( argc == 3 )
		{
			namespace scripting = Overhaul::Scripting;
			FakeWorld world;
			scripting::Session session;
			if ( !session.load(pkg, &world, error) )
			{
				std::cout << error << '\n';
				result = 8;
			}
			auto fire = [&](const char* name, const char* classId, uint32_t unit, int minutes) {
				world.present = unit;
				world.classId = classId;
				scripting::Event event;
				event.name = name;
				event.unit = unit;
				event.classId = classId;
				event.minutes = minutes;
				if ( event.name == "before_consume" ) { event.item = "food_ration_spicy"; event.category = "ration"; }
				if ( event.name == "spell_cast" ) { event.spell = "rally"; }
				session.fire(event);
				return event.minutes;
			};
			// Twice, so a disabled handler and state kept between calls both show up.
			for ( int round = 0; round < 2 && result == 0; ++round )
			{
				world.hp = world.mp = world.maxHp = world.maxMp = 0;
				fire("run_start", argv[2], 1, 0);
				fire("spell_cast", "captain", 2, 0);
				const int ration = fire("before_consume", "cook", 3, pkg.cook.duration);
				std::cout << "start " << world.maxHp << ' ' << world.maxMp << " rally " << world.hp << ' '
					<< world.mp << " ration " << ration << '\n';
			}
		}
		std::cout << pkg.cook.hp << ' ' << pkg.captain.rally_cost
			<< ' ' << pkg.captain.weapon << ' ' << pkg.mappingBase << ' ' << pkg.mappingBonus << '\n';
	}
	if ( !PHYSFS_deinit() ) { return 5; }
	return result;
}
