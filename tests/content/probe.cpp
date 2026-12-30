#include "content/ContentManager.hpp"
#include "content/Abilities.hpp"
#include <physfs.h>
#include "content/LobbyCompatibility.hpp"
#include "content/MonsterSkins.hpp"
#include "content/Scenery.hpp"
#include <iostream>
#include <random>
#include <set>

// Plans many floors and walks each one. Returns an empty string when the planner keeps its promises.
std::string checkFloorKits()
{
	namespace kits = Overhaul::FloorKit;
	const std::string text = R"({"columns":4,"rows":4,"cell":9,"route_min":8,"route_max":11,"bends":4,"dark_stretch":3,"wall_gap":4,
		"sides":["dig","king","dig","dig"],"min_sides":3,"rare_sides":[{"role":"cache","instead_of":"dig","percent":25}],"lit_roles":["start","exit","king"],"chances":[{"role":"cache","sprite":21,"percent":40}],"pieces":[{"id":"a","role":"path","open":"ew","lit":true},
		{"id":"b","role":"path","open":"es"},{"id":"c","role":"path","open":"ewn"},{"id":"d","role":"start","open":"e"},
		{"id":"e","role":"exit","open":"e"},{"id":"f","role":"dig","open":"e"},{"id":"g","role":"king","open":"e"},
		{"id":"h","role":"door","open":"e"},{"id":"i","role":"cache","open":"e"}],"traps":{"width":3,"reach":5,"plate_model":30001,"plate_height":-1,"boulder":{"model":30000,
		"out":15.5,"height":10,"first_plate":1,"last_plate":3}}})";
	const auto parse = [](const std::string& json, kits::Kit& kit)
	{
		rapidjson::Document doc;
		std::string error;
		if ( doc.Parse(json.c_str()).HasParseError() ) { return std::string("bad test JSON"); }
		kits::read(doc, kit, error);
		return error;
	};
	kits::Kit kit;
	std::string error = parse(text, kit);
	if ( !error.empty() || kit.chances.size() != 1 || kit.chances[0].percent != 40 || kit.wallGap != 4 || kit.traps.boulder.lastPlate != 3 || kit.traps.arrow.model ) { return "read: " + error; }
	// Each edit must be refused, naming the property at fault.
	const char* const edits[][3] = { { "\"cell\":9", "\"cell\":8", "cell" }, { "\"rows\":4", "\"rows\":4,\"extra\":1", "unexpected" },
		{ "\"id\":\"f\",\"role\":\"dig\"", "\"id\":\"f\",\"role\":\"hole\"", "no dig" }, { "\"open\":\"ewn\"", "\"open\":\"ew\"", "path shapes" }, { "\"id\":\"b\"", "\"id\":\"a\"", "twice" }, { "\"percent\":25", "\"percent\":0", "percent" }, { "\"instead_of\":\"dig\"", "\"instead_of\":\"dug\"", "instead_of" },
		{ "\"role\":\"king\"", "\"role\":\"queen\"", "lit_roles" }, { "\"lit_roles\":[\"start\"", "\"lit_roles\":[\"path\"", "lit_roles" },
		{ "\"percent\":40", "\"percent\":100", "percent" }, { "\"chances\":[{\"role\":\"cache\"", "\"chances\":[{\"role\":\"cash\"", "no piece" },
		 { "\"open\":\"es\"", "\"open\":\"ee\"", "once" },
		{ "30001", "1", "plate_model" }, { "\"wall_gap\":4", "\"wall_gap\":8", "wall_gap" }, { "\"route_max\":11", "\"route_max\":17", "fit the grid" }, { "\"last_plate\":3", "\"last_plate\":6", "last_plate" } };
	for ( const auto& edit : edits )
	{
		std::string changed = text;
		changed.replace(changed.find(edit[0]), std::string(edit[0]).size(), edit[1]);
		kits::Kit broken;
		error = parse(changed, broken);
		if ( error.find(edit[2]) == std::string::npos ) { return std::string("expected ") + edit[2] + ", got " + error; }
	}
	for ( int doors = 0; doors <= 3; ++doors )
	{
		std::set<std::string> shapes;
		int rare = 0;
		for ( unsigned seed = 0; seed < 2000; ++seed )
		{
			std::string shape, again;
			for ( std::string* key : { &shape, &again } ) // the same seed must give the same floor
			{
				std::mt19937 rng(seed);
				kits::Plan plan;
				if ( !kits::plan(kit, doors, [&](int count) { return static_cast<int>(rng() % count); }, plan) ) { return "no plan"; }
				int caches = 0;
				int starts = 0, exits = 0, rims = 0, used = 0, reached = 0, first = -1;
				for ( int n = 0; n < 16; ++n )
				{
					const auto& cell = plan.cells[n];
					*key += std::to_string(cell.piece) + std::to_string(cell.turn) + (cell.light ? "l" : ".");
					if ( cell.role.empty() ) { if ( cell.mask ) { return "openings in an empty cell"; } continue; }
					++used;
					if ( cell.role == "start" ) { ++starts; first = n; }
					if ( cell.role == "exit" ) { ++exits; }
					if ( cell.role == "cache" ) { ++caches; }
					if ( cell.role != "path" && cell.light != (cell.role == "start" || cell.role == "exit" || cell.role == "king") ) { return "light in the wrong piece"; }
					if ( kit.pieces[cell.piece].role != cell.role || kits::turned(kit.pieces[cell.piece].open, cell.turn) != cell.mask ) { return "wrong piece"; }
					if ( cell.role == "door" )
					{
						++rims;
						if ( cell.out < 0 || plan.inside(n % 4 + kits::dx[cell.out], n / 4 + kits::dy[cell.out]) || cell.mask >> cell.out & 1 ) { return "door not on the rim"; }
					}
					for ( int d = 0; d < 4; ++d )
					{
						const int x = n % 4 + kits::dx[d], y = n / 4 + kits::dy[d];
						const bool other = plan.inside(x, y) && plan.at(x, y).mask >> (d + 2) % 4 & 1;
						if ( (cell.mask >> d & 1) != other ) { return "openings do not meet"; }
					}
				}
				std::vector<int> queue{ first };
				std::set<int> seen{ first };
				for ( ; reached < static_cast<int>(queue.size()); ++reached )
				{
					for ( int d = 0; d < 4; ++d )
					{
						const int to = queue[reached] + kits::dx[d] + 4 * kits::dy[d];
						if ( plan.cells[queue[reached]].mask >> d & 1 && seen.insert(to).second ) { queue.push_back(to); }
					}
				}
				if ( starts != 1 || exits != 1 || rims != doors || reached != used ) { return "unreachable or missing cells"; }
				if ( caches > 1 ) { return "a rare side used twice"; }
				rare += caches;
			}
			if ( shape != again ) { return "seed gave two floors"; }
			shapes.insert(shape);
		}
		// Counted twice for each seed. Doors take space from the sides, so only a floor without them is exact.
		if ( doors == 0 && (rare < 900 || rare > 1100) ) { return "rare side on " + std::to_string(rare / 2) + " of 2000 floors"; }
		std::cout << "floor kit, " << doors << " doors: " << shapes.size() << " different floors from 2000 seeds\n";
	}
	return "";
}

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
	if ( argc == 3 && std::string(argv[2]) == "--floor-kits" )
	{
		const std::string problem = checkFloorKits();
		std::cout << (problem.empty() ? "floor kits ok" : problem) << "\n";
		return problem.empty() ? 0 : 11;
	}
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
	else if ( argc == 3 && std::string(argv[2]) == "--floor-rules" )
	{
		std::cout << pkg.monsterSpawnPercent << '\n';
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
			Overhaul::Effects start, rally, ration{ 0, 0, pkg.cook.duration };
			if ( !Overhaul::runAbilities(pkg, "class_start", argv[2], 17, 9, start, error)
				|| !Overhaul::runAbilities(pkg, "rally_cast", "captain", 17, 9, rally, error)
				|| !Overhaul::runAbilities(pkg, "ration_buff", "cook", 17, 9, ration, error) )
			{
				std::cout << error << '\n';
				result = 8;
			}
			else
			{
				std::cout << "start " << start.hp << ' ' << start.mp << " rally " << rally.hp << ' '
					<< rally.mp << " ration " << ration.minutes << '\n';
			}
		}
		std::cout << pkg.cook.hp << ' ' << pkg.captain.rally_cost
			<< ' ' << pkg.captain.weapon << ' ' << pkg.mappingBase << ' ' << pkg.mappingBonus << '\n';
	}
	if ( !PHYSFS_deinit() ) { return 5; }
	return result;
}
