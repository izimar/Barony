#include <numeric>
#include "content/ContentManager.hpp"
#include "content/Scripts.hpp"
#include <physfs.h>
#include "content/LobbyCompatibility.hpp"
#include "content/Scenery.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>
#include <sstream>

// Plans many floors and walks each one. Returns an empty string when the planner keeps its promises.
std::string checkFloorKits()
{
	namespace kits = Overhaul::FloorKit;
	const std::string text = R"({"columns":4,"rows":4,"cell":9,"route_min":8,"route_max":11,"bends":4,"dark_stretch":3,"wall_gap":4,
		"sides":["dig","king","dig","dig"],"min_sides":3,"rare_sides":[{"role":"cache","instead_of":"dig","percent":25}],"lit_roles":["start","exit","king"],"chances":[{"role":"cache","sprite":21,"percent":40}],"leave_out":[59,60],"pieces":[{"id":"a","role":"path","open":"ew","lit":true},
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
	if ( !error.empty() || kit.chances.size() != 1 || kit.leaveOut != std::vector<int>({ 59, 60 }) || kit.chances[0].percent != 40 || kit.wallGap != 4 || kit.traps.boulder.lastPlate != 3 || kit.traps.arrow.model ) { return "read: " + error; }
	// Each edit must be refused, naming the property at fault.
	const char* const edits[][3] = { { "\"cell\":9", "\"cell\":8", "cell" }, { "\"rows\":4", "\"rows\":4,\"extra\":1", "unexpected" },
		{ "\"id\":\"f\",\"role\":\"dig\"", "\"id\":\"f\",\"role\":\"hole\"", "no dig" }, { "\"open\":\"ewn\"", "\"open\":\"ew\"", "path shapes" }, { "\"id\":\"b\"", "\"id\":\"a\"", "twice" }, { "\"percent\":25", "\"percent\":0", "percent" }, { "\"instead_of\":\"dig\"", "\"instead_of\":\"dug\"", "instead_of" },
		{ "\"role\":\"king\"", "\"role\":\"queen\"", "lit_roles" }, { "\"lit_roles\":[\"start\"", "\"lit_roles\":[\"path\"", "lit_roles" },
		{ "\"percent\":40", "\"percent\":100", "percent" }, { "[59,60]", "[59,59]", "twice" }, { "[59,60]", "[8]", "leave_out" }, { "\"chances\":[{\"role\":\"cache\"", "\"chances\":[{\"role\":\"cash\"", "no piece" },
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
	// Four side pieces cannot fit beside a route that fills the grid.
	std::string crowded = text;
	for ( const auto& edit : { std::make_pair("\"route_min\":8", "\"route_min\":14"), std::make_pair("\"route_max\":11", "\"route_max\":16") } )
	{
		crowded.replace(crowded.find(edit.first), std::string(edit.first).size(), edit.second);
	}
	kits::Kit full;
	if ( parse(crowded, full).find("no possible layout") == std::string::npos ) { return "accepted a kit without a layout"; }
	// Props may stand in the corner of a room but not in a passage one tile wide, its bend or a dead end.
	const std::vector<std::string> plan{ "#########", "#...#...#", "#...#.#.#", "#.....#.#", "#########" };
	const auto open = [&](int x, int y) { return plan[y][x] == '.'; };
	std::string corners;
	for ( int y = 1; y < 4; ++y ) { for ( int x = 1; x < 8; ++x ) { if ( open(x, y) && kits::isCorner(open, x, y) ) { corners += std::to_string(x) + std::to_string(y) + ' '; } } }
	if ( corners != "11 31 13 " ) { return "corners: " + corners; }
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
				if ( !kits::plan(kit, { doors, {} }, [&](int count) { return static_cast<int>(rng() % count); }, plan) ) { return "no plan"; }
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

// The same for a kit that draws native rooms itself, mixes its side pieces and joins neighbors.
std::string checkMixedKits()
{
	namespace kits = Overhaul::FloorKit;
	const std::string text = R"({"columns":6,"rows":6,"cell":9,"route_min":14,"route_max":20,"bends":6,"outer_ends":true,"sides_per_path":2,
		"guests":[{"kind":"secret","role":"shaft","rim":true},{"kind":"treasure","role":"vault"}],
		"mix":{"least":6,"most":9,"roles":[{"role":"house","weight":3,"most":5},{"role":"tower","most":4}]},
		"links":{"roles":["house","vault"],"first_row":6,"last_row":7,"shortest":75,"open":{"model":30000,"height":-7,"out":72},"closed":{"model":30001,"height":20,"out":54}},
		"pieces":[{"id":"a","role":"path","open":"ew","weight":3},{"id":"b","role":"path","open":"es"},{"id":"c","role":"path","open":"ewn"},
		{"id":"d","role":"path","open":"eswn"},{"id":"e","role":"path","open":"ew"},{"id":"f","role":"start","open":"e"},{"id":"g","role":"exit","open":"e"},
		{"id":"h","role":"shaft","open":"e"},{"id":"i","role":"vault","open":"e"},{"id":"j","role":"house","open":"e"},{"id":"k","role":"tower","open":"e"},
		{"id":"l","role":"fill"},{"id":"m","role":"path","open":"es","view":"n"}]})";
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
	if ( !error.empty() || !kit.guest("secret") || !kit.guest("secret")->rim || kit.guest("shop") || kit.mix.roles.size() != 2 || kit.links.closed.model != 30001 || kit.pieces[0].weight != 3 ) { return "read mixed: " + error; }
	const char* const edits[][3] = { { "\"kind\":\"treasure\"", "\"kind\":\"cellar\"", "kind must be" }, { "\"kind\":\"treasure\"", "\"kind\":\"secret\"", "used once" },
		{ "\"role\":\"vault\"}]", "\"role\":\"house\"}]", "roles of their own" }, { "\"most\":4", "\"most\":2", "allow fewer" }, { "\"role\":\"tower\",\"most\"", "\"role\":\"house\",\"most\"", "used twice" },
		{ "\"roles\":[\"house\",\"vault\"]", "\"roles\":[\"hut\"]", "no hut" }, { "\"last_row\":7", "\"last_row\":8", "last_row" }, { "\"model\":30001", "\"model\":5", "model" },
		{ "\"open\":\"eswn\"", "\"open\":\"esn\"", "ewsn" }, { "\"role\":\"fill\"", "\"role\":\"fill\",\"open\":\"e\"", "cannot open" }, { "\"weight\":3},{\"id\":\"b\"", "\"weight\":0},{\"id\":\"b\"", "weight" },
		{ "\"view\":\"n\"", "\"view\":\"s\"", "view must" }, { "\"open\":\"es\"}", "\"open\":\"es\",\"view\":\"w\"}", "path shapes" } };
	for ( const auto& edit : edits )
	{
		std::string changed = text;
		const size_t at = changed.find(edit[0]);
		if ( at == std::string::npos ) { return std::string("nothing to edit: ") + edit[0]; }
		changed.replace(at, std::string(edit[0]).size(), edit[1]);
		kits::Kit broken;
		error = parse(changed, broken);
		if ( error.find(edit[2]) == std::string::npos ) { return std::string("expected ") + edit[2] + ", got " + error; }
	}
	const auto length = [](const kits::Plan& plan, int first, bool links)
	{
		std::vector<int> steps(plan.cells.size(), 0), queue{ first };
		steps[first] = 1;
		int reached = 0, exit = 0;
		for ( ; reached < static_cast<int>(queue.size()); ++reached )
		{
			const int here = queue[reached];
			if ( plan.cells[here].role == "exit" ) { exit = steps[here]; }
			for ( int d = 0; d < 4; ++d )
			{
				const int to = here + kits::dx[d] + plan.columns * kits::dy[d];
				if ( (plan.cells[here].mask | (links ? plan.cells[here].links : 0)) >> d & 1 && !steps[to] ) { steps[to] = steps[here] + 1; queue.push_back(to); }
			}
		}
		return std::make_pair(exit, reached);
	};
	const std::vector<std::vector<std::string>> wanted{ {}, { "secret" }, { "secret", "treasure" } };
	std::set<std::string> shapes, mixes;
	int joined = 0, views = 0, common = 0, rare = 0;
	for ( unsigned seed = 0; seed < 1500; ++seed )
	{
		const auto& guests = wanted[seed % wanted.size()];
		std::string shape, again;
		for ( std::string* key : { &shape, &again } )
		{
			std::mt19937 rng(seed);
			kits::Plan plan;
			if ( !kits::plan(kit, { 0, guests }, [&](int count) { return static_cast<int>(rng() % count); }, plan) ) { return "no mixed plan"; }
			int first = -1, used = 0, houses = 0, towers = 0;
			std::vector<std::string> found;
			for ( int n = 0; n < 36; ++n )
			{
				const auto& cell = plan.cells[n];
				*key += std::to_string(cell.piece) + std::to_string(cell.turn) + std::to_string(cell.links) + '.';
				if ( cell.role.empty() ) { return "an unused place was not filled"; }
				if ( cell.role == "fill" ) { if ( cell.mask || cell.links ) { return "filler with openings"; } continue; }
				++used;
				int front = 0;
				while ( !(cell.mask >> front & 1) ) { ++front; }
				const bool outside = !plan.inside(n % 6 - kits::dx[front], n / 6 - kits::dy[front]);
				if ( (cell.role == "start" || cell.role == "exit" || cell.role == "shaft") && !outside ) { return cell.role + " does not back onto the edge"; }
				if ( cell.role == "start" ) { first = n; }
				houses += cell.role == "house";
				towers += cell.role == "tower";
				if ( !cell.guest.empty() ) { found.push_back(cell.guest); }
				const auto* guest = cell.guest.empty() ? nullptr : kit.guest(cell.guest);
				if ( guest ? guest->role != cell.role : cell.role == "shaft" || cell.role == "vault" ) { return "guest in the wrong piece"; }
				for ( int d = 0; d < 4; ++d )
				{
					if ( !(kits::turned(kit.pieces[cell.piece].view, cell.turn) >> d & 1) ) { continue; }
					const int x = n % 6 + kits::dx[d], y = n / 6 + kits::dy[d];
					if ( plan.inside(x, y) && plan.at(x, y).role != "fill" ) { return "a view onto another piece"; }
					++views;
				}
				if ( cell.role == "path" && kit.pieces[cell.piece].open == 5 ) { ++(cell.piece == 0 ? common : rare); }
				for ( int d = 0; d < 4; ++d )
				{
					if ( !(cell.links >> d & 1) ) { continue; }
					const int x = n % 6 + kits::dx[d], y = n / 6 + kits::dy[d];
					if ( !plan.inside(x, y) || !(plan.at(x, y).links >> (d + 2) % 4 & 1) || plan.at(x, y).mask != cell.mask || (cell.mask >> d & 1) || (cell.mask >> (d + 2) % 4 & 1)
						|| (cell.role != "house" && cell.role != "vault") ) { return "walkway between the wrong pieces"; }
					++joined;
				}
			}
			std::sort(found.begin(), found.end());
			if ( found != guests ) { return "guests missing or not asked for"; }
			if ( houses + towers < 6 || houses + towers > 9 || houses > 5 || towers > 4 ) { return "mix outside its limits"; }
			mixes.insert(std::to_string(houses) + std::to_string(towers));
			const auto plain = length(plan, first, false), linked = length(plan, first, true);
			if ( plain.second != used || !plain.first ) { return "unreachable cells in a mixed plan"; }
			if ( linked.first * 100 < plain.first * 75 ) { return "walkways shorten the route too much"; }
		}
		if ( shape != again ) { return "seed gave two mixed floors"; }
		shapes.insert(shape);
	}
	if ( !views ) { return "no piece with a view was used"; }
	if ( !joined || mixes.size() < 6 ) { return "no variety in mixed floors"; }
	if ( common < rare * 2.7 || common > rare * 3.3 ) { return "weight 3 gave " + std::to_string(common) + " to " + std::to_string(rare); }
	std::cout << "floor kit, mixed: " << shapes.size() << " different floors from 1500 seeds, " << mixes.size() << " mixes\n";
	return "";
}

#include "ItemNames.inc" // generated from the engine's item table

static bool knownItem(const std::string& name)
{
	for ( const char* known : knownItemNames )
	{
		if ( name == known ) { return name != "spell_item" && name != "NULL"; }
	}
	return false;
}

// Stands in for the game: the acting player, whose rewards are only counted, an ally 3 tiles
// away (unit 100) and one 20 tiles away (unit 101).
struct FakeWorld : Overhaul::Scripting::World
{
	uint32_t present = 1;
	const char* classId = "";
	int hp = 0, mp = 0, maxHp = 0, maxMp = 0;
	std::map<uint32_t, Overhaul::Modifiers> bonuses;
	bool planted = false;
	bool unit(uint32_t id, Overhaul::Scripting::UnitState& out) override
	{
		if ( id != present && id != 100 && id != 101 && id != 200 ) { return false; } // 200: an enemy
		out = { 17, 30, 9, 20, id == present ? classId : "", id == 100 ? 3.0 : id == 101 ? 20.0 : 0.0, 0.0 };
		out.player = playersKnown && (id == present || id == 101);
		return true;
	}
	int ac(uint32_t id) override { return 17 + bonuses[id].total(Overhaul::MOD_AC); }
	int setCount(uint32_t, const char*) override { return pieces; }
	Overhaul::Modifiers* modifiers(uint32_t id) override { return &bonuses[id]; }
	// What the acting player and the near ally (unit 100) wear, and the set pieces counted.
	int wornItem = 0, blessing = 0, allyBlessing = -99, pieces = 2, roll = -1;
	bool worn(uint32_t id, int item, int& out) override
	{
		out = id == present ? blessing : allyBlessing;
		return item == wornItem && (id == present || (id == 100 && allyBlessing != -99));
	}
	int allies(uint32_t, uint32_t* out, int) override { out[0] = 100; out[1] = 101; return 2; }
	bool banner(uint32_t, double& x, double& y) override { x = 3; y = 4; return planted; }
	void heal(uint32_t, int amount) override { hp += amount; }
	double healingReceived(uint32_t id) override { return 100.0 + bonuses[id].total(Overhaul::MOD_HEALING); }
	std::map<std::string, int> statuses;
	bool setStatus(uint32_t, const char* name, int strength, int) override { statuses[name] = strength; return true; }
	void restoreMp(uint32_t, int amount) override { mp += amount; }
	void spendMp(uint32_t, int amount) override { mp -= amount; }
	int effect(uint32_t, const char* name) override { return std::string(name) == "trolls_blood" ? 1 : statuses[name]; }
	int harmed = 0;
	void damage(uint32_t, int amount, uint32_t) override { harmed += amount; }
	void addMaxHp(uint32_t, int amount) override { maxHp += amount; }
	void addMaxMp(uint32_t, int amount) override { maxMp += amount; }
	int random(int count) override { return roll < 0 ? count - 1 : roll % count; }
	std::string hands[2]; // weapon, offhand
	int cursedHand = -1;
	bool held(uint32_t, int hand, std::string& item, bool& cursed) override
	{
		item = hands[hand];
		cursed = hand == cursedHand;
		return !item.empty();
	}
	bool unequip(uint32_t, int hand) override
	{
		if ( hands[hand].empty() || hand == cursedHand ) { return false; }
		hands[hand].clear();
		return true;
	}
	// A monster acting: what it holds, how often it put it back, and its cooldown.
	bool able = true, hasBook = true;
	int holding = 0, released = 0, wait = 0;
	bool canAct(uint32_t) override { return able; }
	bool hold(uint32_t, const char*) override { holding += hasBook; return hasBook; }
	void release(uint32_t) override { ++released; }
	int cooldown(uint32_t) override { return wait; }
	void setCooldown(uint32_t, int ticks) override { wait = ticks; }
	int crowd = 0;
	int enemiesWithin(uint32_t, double) override { return crowd; }
	// Targeting: a monster after unit 1, with units 1 and 101 in reach.
	bool playersKnown = false; // units 1 and 101 count as players
	uint32_t aimed = 1;
	int heldFor = 0;
	uint32_t target(uint32_t) override { return aimed; }
	bool setTarget(uint32_t, uint32_t other, int ticks) override
	{
		if ( other != 1 && other != 101 ) { return false; }
		aimed = other;
		heldFor = ticks;
		return true;
	}
	int enemies(uint32_t, double, uint32_t* out, int) override { out[0] = 1; out[1] = 101; return 2; }
	void log(const char* message) override { std::cout << "log " << message << '\n'; }
};

// Sources, expiry, prefixes, limits and the client packet.
static bool modifiersWork()
{
	using namespace Overhaul;
	Modifiers host, client;
	ModifierValues values;
	values.value[MOD_AC] = 4;
	values.value[MOD_STR] = -2;
	host.set("presence/1", values, 2);
	values.value[MOD_AC] = 3;
	values.value[MOD_STR] = 0;
	host.set("rally/1", values);
	host.set("rally/1", values);
	if ( host.total(MOD_AC) != 7 || host.total(MOD_STR) != -2 || host.total(MOD_AC, "presence/") != 4
		|| !host.changed() || !host.any() ) { return false; }
	unsigned char data[ModifierPacket::size] = {};
	ModifierPacket::write(data, 2, host.values());
	ModifierValues received;
	int player = -1;
	if ( !ModifierPacket::read(data, ModifierPacket::size, 4, player, received) || player != 2 ) { return false; }
	client.assign(received);
	if ( client.total(MOD_AC) != 7 || client.total(MOD_STR) != -2 ) { return false; }
	if ( ModifierPacket::read(data, ModifierPacket::size - 1, 4, player, received)
		|| ModifierPacket::read(data, ModifierPacket::size, 2, player, received) ) { return false; }
	++data[4]; // another version
	if ( ModifierPacket::read(data, ModifierPacket::size, 4, player, received) ) { return false; }
	host.markSent();
	host.advance();
	if ( host.changed() || host.total(MOD_AC) != 7 ) { return false; }
	host.advance();
	if ( !host.changed() || host.total(MOD_AC) != 3 || host.total(MOD_STR) != 0 ) { return false; }
	host.clear("rally/1");
	if ( host.any() ) { return false; }
	for ( size_t i = 0; i < modifierSources; ++i )
	{
		if ( !host.set(std::to_string(i), values) ) { return false; }
	}
	return !host.set("one more", values) && host.set("0", values);
}

// A maze kit and reward nodes, checked against the layout rules over many seeds.
std::string checkMazeKits()
{
	namespace kits = Overhaul::FloorKit;
	namespace mazes = Overhaul::FloorMaze;
	namespace nodes = Overhaul::Nodes;
	const std::string text = R"({"open_edges":true,"nodes":["ore"],"guests":[{"kind":"treasure","role":"vault"},{"kind":"shop","role":"stall"},{"kind":"station","role":"bench"}],
		"maze":{"area":[2,2],"size":[42,48],"grid":[7,8],"spacing":6,"drop":12,"loops":4,"side":"e","entrances":[[0,1],[3,4],[6,7]],"wide":[100,50],"tracks":50,
		"rooms":[{"role":"vault","locked":true},{"role":"stall"},{"role":"cave"},{"role":"bench"}],"dead_ends":4,"trail_off":5,
		"detour":{"steps":20,"turns":4},"shortcuts":{"least":2,"most":3,"saves":18},"hidden":{"least":2,"most":3},"apart":9,"clear":7,"tries":200,"fallback":7,"door":"gate","key":"key",
		"parts":[{"id":"span","x":44,"y":10}],"choices":[{"weight":1,"parts":["span"]},{"weight":3}],
		"art":[{"on":"straight","width":1,"percent":25,"models":[{"model":30000,"height":0}]},{"on":"crack","models":[{"model":30001,"height":0}]},{"on":"span","width":2,"percent":50,"models":[{"model":30002,"height":0}]},{"on":"fork","most":2,"stamp":"glint"}]}})";
	rapidjson::Document doc;
	doc.Parse(text.c_str());
	kits::Kit kit;
	std::string error;
	if ( !kits::read(doc, kit, error) ) { return "maze kit refused: " + error; }
	if ( !kit.maze || !kit.openEdges || kit.nodes.size() != 1 ) { return "maze kit settings were lost"; }
	const mazes::Settings& s = kit.maze->settings;
	int refused = 0, fallbacks = 0, shortcuts = 0;
	for ( unsigned seed = 0; seed < 1000; ++seed )
	{
		std::mt19937 rng(seed);
		const auto pick = [&](int count) { return static_cast<int>(rng() % count); };
		std::vector<int> rooms{ 0, 1, 2 };
		if ( seed % 2 ) { rooms.push_back(3); }
		const int count = 1 + seed % 8;
		mazes::Layout layout, again;
		if ( !mazes::plan(s, rooms, { { 0, count } }, pick, layout) ) { return "no maze for seed " + std::to_string(seed); }
		refused += layout.refused;
		fallbacks += layout.fellBack;
		shortcuts += layout.shortcuts;
		rng.seed(seed);
		mazes::plan(s, rooms, { { 0, count } }, pick, again);
		if ( again.tiles != layout.tiles ) { return "the same seed gave two mazes"; }
		const std::string at = " at seed " + std::to_string(seed);
		if ( layout.mouths.size() != 3 || layout.rooms.size() != rooms.size() || static_cast<int>(layout.nodes.size()) != count ) { return "wrong counts" + at; }
		if ( layout.shortcuts < 2 || layout.shortcuts > 3 || layout.hidden < 2 || layout.hidden > 3 ) { return "wrong number of dug ways" + at; }
		if ( static_cast<int>(layout.cracks.size()) != layout.shortcuts * 2 + layout.hidden ) { return "wrong number of cracked walls" + at; }
		const auto d = layout.distances(layout.mouths[0].x, layout.mouths[0].y);
		const auto reached = [&](int x, int y) { return d[x + y * layout.width] >= 0; };
		for ( const auto& mouth : layout.mouths ) { if ( !reached(mouth.x, mouth.y) ) { return "an entrance is cut off" + at; } }
		for ( size_t n = 0; n + 1 < layout.mouths.size(); ++n )
		{
			const auto walk = layout.distances(layout.mouths[n].x, layout.mouths[n].y);
			if ( !layout.fellBack && walk[layout.mouths[n + 1].x + layout.mouths[n + 1].y * layout.width] < s.detourSteps ) { return "a detour is too short" + at; }
		}
		for ( const auto& room : layout.rooms ) { if ( !reached(room.x + s.roomWidth / 2, room.y + s.roomHeight / 2) ) { return "a room needs digging" + at; } }
		for ( const auto& crack : layout.cracks )
		{
			if ( layout.open(crack.x, crack.y) || !layout.open(crack.x + mazes::dx[crack.side], crack.y + mazes::dy[crack.side]) ) { return "a cracked wall is not a wall beside a way" + at; }
		}
		for ( const auto& node : layout.nodes )
		{
			const auto& f = node.face;
			if ( layout.at(f.x, f.y) != mazes::Rock || !reached(f.x + mazes::dx[f.side], f.y + mazes::dy[f.side]) ) { return "a node cannot be reached" + at; }
			if ( f.x >= s.width - s.clear ) { return "a node is next to the entrances" + at; }
		}
		if ( !layout.hasDoor ) { return "the locked room has no door" + at; }
		const int back = layout.door.side, round = (back + 1) % 4;
		if ( layout.open(layout.door.x + mazes::dx[back] + mazes::dx[round], layout.door.y + mazes::dy[back] + mazes::dy[round]) ) { return "no wall for the lock" + at; }
		// with the door shut, the room is cut off and the key is not
		auto shut = layout;
		shut.tiles[layout.door.x + layout.door.y * layout.width] = mazes::Rock;
		const auto e = shut.distances(layout.mouths[0].x, layout.mouths[0].y);
		for ( const auto& room : layout.rooms )
		{
			const bool open = e[room.x + s.roomWidth / 2 + (room.y + s.roomHeight / 2) * layout.width] >= 0;
			if ( open == (room.role == "vault") ) { return "the door does not lock exactly the vault" + at; }
		}
		if ( e[layout.key.x + layout.key.y * layout.width] < 0 ) { return "the key is behind its own door" + at; }
	}
	if ( fallbacks > 20 ) { return "the fallback was needed too often: " + std::to_string(fallbacks); }
	std::cout << "mazes: 1000 seeds, " << refused << " layouts refused, " << fallbacks << " fallbacks, " << shortcuts / 1000. << " shortcuts on average\n";

	// settings that cannot work are refused when the package loads
	for ( const auto& change : std::vector<std::pair<std::string, std::string>>{
		{ R"("grid":[7,8])", R"("grid":[9,8])" }, { R"([6,7]])", R"([6,9]])" }, { R"("dead_ends":4)", R"("dead_ends":32)" },
		{ R"({"role":"stall"},)", "" }, { R"("parts":["span"])", R"("parts":["none"])" }, { R"("on":"fork")", R"("on":"spiral")" }, { R"("door":"gate",)", "" } } )
	{
		std::string broken = text;
		broken.replace(broken.find(change.first), change.first.size(), change.second);
		rapidjson::Document bad;
		bad.Parse(broken.c_str());
		kits::Kit other;
		if ( bad.HasParseError() || kits::read(bad, other, error) ) { return "accepted " + change.first + " as " + change.second; }
	}

	const std::string table = R"({"closed":{"model":30000,"height":0},"opened":{"model":30001,"height":0},
		"counts":[{"count":1,"weight":20},{"count":2,"weight":55},{"count":3,"weight":18},{"count":4,"weight":7}],
		"table":[{"item":"gem_rock","weight":48,"least":2,"most":4},{"item":"gem_glass","weight":312},{"item":"gem_ruby","weight":40}]})";
	rapidjson::Document node;
	node.Parse(table.c_str());
	nodes::Def def;
	if ( !nodes::read(node, def, error) ) { return "node refused: " + error; }
	std::mt19937 rng(5);
	const auto pick = [&](int count) { return static_cast<int>(rng() % count); };
	std::vector<int> counts(5, 0), rolls(3, 0);
	for ( int n = 0; n < 100000; ++n ) { ++counts[nodes::rollCount(def, pick)]; ++rolls[nodes::rollReward(def, pick)]; }
	const auto near = [](int got, double percent) { return std::abs(got / 1000. - percent) < .5; };
	if ( !near(counts[1], 20) || !near(counts[2], 55) || !near(counts[3], 18) || !near(counts[4], 7) ) { return "node counts do not match their weights"; }
	if ( !near(rolls[0], 12) || !near(rolls[1], 78) || !near(rolls[2], 10) ) { return "node rewards do not match their weights"; }
	const auto shares = nodes::split(901, 5);
	if ( std::accumulate(shares.begin(), shares.end(), 0) != 901 || *std::max_element(shares.begin(), shares.end()) - *std::min_element(shares.begin(), shares.end()) > 1 ) { return "gold is not split evenly"; }
	node.RemoveMember("table");
	nodes::Def empty;
	if ( nodes::read(node, empty, error) ) { return "a node without a reward was accepted"; }
	return "";
}

int main(int argc, char** argv)
{
	if ( !modifiersWork() ) { return 11; }
	using namespace Overhaul::Lobby;
	namespace scenery = Overhaul::Scenery;
	if ( scenery::resolve(scenery::lit) != 0 ) { return 10; } // nothing loaded
	scenery::models().first = 100;
	scenery::models().count = 3;
	if ( scenery::resolve(scenery::lit + 2) != 102 || scenery::resolve(scenery::glowing) != 100
		|| scenery::resolve(scenery::lit + 3) != 0 || scenery::resolve(673) != 0
		|| scenery::isReference(673) || scenery::isGlowing(scenery::lit) || !scenery::isGlowing(scenery::glowing + 1)
		|| !scenery::isModel(102) || scenery::isModel(103) || scenery::isModel(99) ) { return 10; }
	// Every slot that a map reference can name resolves.
	scenery::models().count = scenery::maxModels;
	if ( scenery::resolve(scenery::lit + 999) != 1099 || scenery::resolve(scenery::glowing + 999) != 1099
		|| scenery::isReference(scenery::glowing + 1000) ) { return 10; }
	scenery::models() = {};
	// Scenery both maps draw stays, the rest is released and only the new models load.
	const auto first = scenery::changes({}, { 1, 2 });
	const auto next = scenery::changes({ 1, 2, 3 }, { 2, 3, 4 });
	const auto same = scenery::changes({ 2 }, { 2 });
	const auto none = scenery::changes({ 5 }, {});
	if ( !first.release.empty() || first.load != std::vector<int>{ 1, 2 }
		|| next.release != std::vector<int>{ 1 } || next.load != std::vector<int>{ 4 }
		|| !same.release.empty() || !same.load.empty()
		|| none.release != std::vector<int>{ 5 } || !none.load.empty() ) { return 12; }
	if ( !scenery::validFile(2, 3, 4, 804) || scenery::validFile(2, 3, 4, 100) || scenery::validFile(0, 3, 4, 780)
		|| scenery::validFile(0x7f7f7f7f, 0x7f7f7f7f, 0x7f7f7f7f, 804) ) { return 13; }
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
	if ( (argc != 2 && argc != 3 && argc != 4 && argc != 5 && argc != 8 && argc != 7) || !PHYSFS_init(argv[0]) ) { return 2; }
	if ( argc == 3 && std::string(argv[2]) == "--floor-kits" )
	{
		std::string problem = checkFloorKits();
		if ( problem.empty() ) { problem = checkMixedKits(); }
		if ( problem.empty() ) { problem = checkMazeKits(); }
		std::cout << (problem.empty() ? "floor kits ok" : problem) << "\n";
		return problem.empty() ? 0 : 11;
	}
	std::string error;
	const std::string root(argv[1]);
	const bool mounted = Overhaul::mount(root, error, knownItem);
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
	else if ( argc == 3 && std::string(argv[2]) == "--classes" )
	{
		const char* separator = "";
		for ( const auto& added : pkg.classes )
		{
			if ( Overhaul::classNumber("class_" + added.second.id) != added.first ) { result = 12; }
			std::cout << separator << added.first << ' ' << added.second.id;
			separator = " ";
		}
		std::cout << '\n';
		if ( Overhaul::classExists(39) || !Overhaul::classExists(25) ) { result = 12; }
	}
	// The default class, then whether new characters can be a base class, an added one and an empty slot.
	else if ( argc == 3 && std::string(argv[2]) == "--class-choice" )
	{
		std::cout << Overhaul::defaultClass() << ' ' << Overhaul::classSelectable(0) << ' '
			<< Overhaul::classSelectable(26) << ' ' << Overhaul::classSelectable(39) << '\n';
		if ( !Overhaul::classExists(0) ) { result = 12; }
	}
	else if ( argc == 3 && std::string(argv[2]) == "--items" )
	{
		for ( const auto& item : pkg.items )
		{
			std::cout << item.first << ' ' << item.second.id << ' ' << item.second.base << ' '
				<< item.second.bonuses.value[Overhaul::MOD_AC] << ' '
				<< item.second.bonuses.value[Overhaul::MOD_MAGIC_RESIST] << '\n';
		}
		for ( const auto& set : pkg.sets )
		{
			for ( const auto& step : set.bonuses )
			{
				std::cout << set.id << ' ' << step.first << ' ' << step.second.value[Overhaul::MOD_MP_REGEN] << '\n';
			}
		}
		for ( const auto& table : pkg.loot )
		{
			std::cout << table.id << ' ' << table.chestPercent << ' ' << table.minFloor << ' ' << table.items.size() << ' '
				<< table.monsterPermille << ' ' << table.bossPermille << ' ' << table.bosses.size() << ' '
				<< table.shopPrice << '\n';
		}
		std::cout << "floors";
		for ( int floor : pkg.noMinotaurFloors ) { std::cout << ' ' << floor; }
		std::cout << " baron " << pkg.baronEndsClassicRun << '\n';
	}
	// --gear <item id> <blessing> <ally blessing, -99 for none> <set pieces> <random roll>
	else if ( argc == 8 && std::string(argv[2]) == "--gear" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		for ( const auto& item : pkg.items )
		{
			if ( item.second.id == argv[3] ) { world.wornItem = item.first; }
		}
		world.blessing = std::atoi(argv[4]);
		world.allyBlessing = std::atoi(argv[5]);
		world.pieces = std::atoi(argv[6]);
		world.roll = std::atoi(argv[7]);
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		scripting::Event update;
		update.name = "update";
		update.unit = 1;
		update.ticks = 5;
		session.fire(update);
		scripting::Event loss;
		loss.name = "before_durability_loss";
		loss.unit = 1;
		loss.item = argv[3];
		for ( const auto& set : pkg.sets )
		{
			if ( std::find(set.pieces.begin(), set.pieces.end(), world.wornItem) != set.pieces.end() ) { loss.set = set.id; }
		}
		session.fire(loss);
		for ( uint32_t unit : { 1u, 100u, 101u } )
		{
			const auto& bonus = world.bonuses[unit];
			std::cout << bonus.total(Overhaul::MOD_AC) << ',' << bonus.total(Overhaul::MOD_CHR) << ','
				<< bonus.total(Overhaul::MOD_MAX_HP) << ',' << bonus.total(Overhaul::MOD_MAX_MP) << ' ';
		}
		std::cout << "cancel " << loss.cancel << '\n';
	}
	// --sound <variant> <moment>: what a monster about to play sound 999 plays, for each random roll.
	else if ( argc == 5 && std::string(argv[2]) == "--sound" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		for ( int roll = 0; roll < 5; ++roll )
		{
			world.roll = roll;
			scripting::Event cry;
			cry.name = "monster_sound";
			cry.unit = 200;
			cry.monster = "ghoul";
			cry.variant = argv[3];
			cry.moment = argv[4];
			cry.sound = 999;
			session.fire(cry);
			std::cout << cry.sound << ' ';
		}
		std::cout << '\n';
	}
	// --timers <ticks>: fires one update event, then advances script time.
	else if ( argc == 4 && std::string(argv[2]) == "--timers" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		scripting::Event update;
		update.name = "update";
		update.unit = 1;
		update.ticks = 5;
		session.fire(update);
		for ( int i = 0, count = std::atoi(argv[3]); i < count; ++i ) { session.tick(); }
		std::cout << "hp " << world.hp << " mp " << world.mp << '\n';
	}
	// --monster <species> <steps>: a ready attack by a hurt, unarmed monster 1 tile from its
	// target, then steps: a = another attack is ready, t = 100 ticks pass, x = it cannot act,
	// s = the engine cancels, as before a save.
	else if ( argc == 5 && std::string(argv[2]) == "--monster" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		world.roll = 0;
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		scripting::Event attack;
		const std::string species(argv[3]); // "species" or "species:variant"
		const auto colon = species.find(':');
		attack.name = species == "goatman" ? "monster_think" : "monster_attack";
		attack.unit = 1;
		attack.monster = species.substr(0, colon);
		if ( colon != std::string::npos ) { attack.variant = species.substr(colon + 1); }
		attack.distance = 1;
		session.fire(attack);
		int skipped = 0;
		for ( const char step : std::string(argv[4]) )
		{
			if ( step == 'a' ) { session.attackReady(1); skipped += session.takeSkipAttack(); }
			if ( step == 't' ) { for ( int i = 0; i < 100; ++i ) { session.tick(); } }
			if ( step == 'x' ) { world.able = false; session.tick(); }
			if ( step == 's' ) { session.cancelActions(); }
		}
		std::cout << "held " << world.holding << " released " << world.released << " acting "
			<< session.acting(1) << " cooldown " << world.wait
			<< (attack.attack.empty() ? "" : " attack ") << attack.attack
			<< (skipped ? " skipped" : "") << '\n';
	}
	// --targeting: unit 1 hits monster 200 for 10, then the monster's targeting check.
	else if ( argc == 3 && std::string(argv[2]) == "--targeting" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		world.playersKnown = true;
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		scripting::Event hurt;
		hurt.name = "monster_damaged";
		hurt.unit = 200;
		hurt.monster = "goblin";
		hurt.type = "melee";
		hurt.amount = 10;
		hurt.attacker = 1;
		session.fire(hurt);
		scripting::Event check;
		check.name = "monster_target";
		check.unit = 200;
		check.monster = "goblin";
		check.target = world.aimed;
		check.distance = 2;
		session.fire(check);
		std::cout << "target " << world.aimed << " hold " << world.heldFor << '\n';
	}
	// --events <worn item id or -> <spell> <target unit> <updates of 5 ticks>
	// A blocked hit of 100 on unit 1, then the spell landing from unit 1 and the time passing.
	else if ( argc == 7 && std::string(argv[2]) == "--events" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		for ( const auto& item : pkg.items )
		{
			if ( item.second.id == argv[3] ) { world.wornItem = item.first; }
		}
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		scripting::Event hit;
		hit.name = "before_damage";
		hit.unit = 1;
		hit.type = "melee";
		hit.blocked = true;
		hit.amount = 100;
		session.fire(hit);
		scripting::Event landed;
		landed.name = "spell_hit";
		landed.unit = 1;
		landed.target = std::strtoul(argv[5], nullptr, 10);
		// Several spells joined by + land one after another.
		std::stringstream casts(argv[4]);
		while ( std::getline(casts, landed.spell, '+') ) { session.fire(landed); }
		scripting::Event meal;
		meal.name = "meal_buff";
		meal.unit = 1;
		meal.effect = "hp_regen";
		meal.strength = 1;
		meal.ticks = 50;
		session.fire(meal);
		scripting::Event update;
		update.name = "update";
		update.unit = 1;
		update.ticks = 5;
		for ( int i = 0, count = std::atoi(argv[6]); i < count; ++i ) { session.fire(update); }
		std::cout << "amount " << hit.amount << " hp " << world.hp << " mp " << world.mp
			<< " harm " << world.harmed << " resist " << world.bonuses[1].total(Overhaul::MOD_PHYS_RESIST) << '\n';
	}
	// --hands <weapon or -> <offhand or -> <cursed hand, -1 for none> <changed slot bits>
	else if ( argc == 7 && std::string(argv[2]) == "--hands" )
	{
		namespace scripting = Overhaul::Scripting;
		FakeWorld world;
		for ( int i = 0; i < 2; ++i ) { world.hands[i] = std::string(argv[3 + i]) == "-" ? "" : argv[3 + i]; }
		world.cursedHand = std::atoi(argv[5]);
		scripting::Session session;
		if ( !session.load(pkg, &world, error) )
		{
			std::cout << error << '\n';
			result = 8;
		}
		scripting::Event changed;
		changed.name = "equipment_changed";
		changed.unit = 1;
		changed.changed = std::atoi(argv[6]);
		session.fire(changed);
		std::cout << "weapon " << (world.hands[0].empty() ? "-" : world.hands[0])
			<< " offhand " << (world.hands[1].empty() ? "-" : world.hands[1]) << '\n';
	}
	else if ( argc == 3 && std::string(argv[2]) == "--native-abilities" )
	{
		std::cout << pkg.rally.cost << ' ' << pkg.rally.seconds << ' ' << pkg.rally.ac
			<< ' ' << pkg.rally.mp_interval << ' ' << pkg.presenceDivisor << ' ' << pkg.doublePercent << '\n';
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
			int strength = 1;
			auto fire = [&](const char* name, const char* classId, uint32_t unit, int minutes) {
				world.present = unit;
				world.classId = classId;
				scripting::Event event;
				event.name = name;
				event.unit = unit;
				event.classId = classId;
				event.minutes = minutes;
				if ( event.name == "before_consume" ) { event.item = "food_ration_spicy"; event.category = "ration"; }
				if ( event.name == "spell_cast" ) { event.spell = "rally"; world.planted = true; }
				if ( event.name == "update" ) { event.ticks = 5; }
				session.fire(event);
				if ( event.name == "before_consume" ) { strength = event.strength; }
				return event.minutes;
			};
			// Twice, so a disabled handler and state kept between calls both show up.
			for ( int round = 0; round < 2 && result == 0; ++round )
			{
				world.hp = world.mp = world.maxHp = world.maxMp = 0;
				fire("run_start", argv[2], 1, 0);
				fire("spell_cast", "captain", 2, 0);
				const int ration = fire("before_consume", "cook", 3, 1);
				fire("update", "captain", 2, 0);
				std::cout << "start " << world.maxHp << ' ' << world.maxMp << " rally " << world.hp << ' '
					<< world.mp << " ration " << ration << " strength " << strength << " ac "
					<< world.bonuses[2].total(Overhaul::MOD_AC) << ' ' << world.bonuses[100].total(Overhaul::MOD_AC)
					<< ' ' << world.bonuses[101].total(Overhaul::MOD_AC) << '\n';
			}
		}
		const auto& captain = *Overhaul::classDefinition(27);
		const auto& cook = *Overhaul::classDefinition(26);
		std::cout << cook.hp << ' ' << pkg.rally.cost << ' ' << captain.items.at(0).item << ' '
			<< pkg.mappingBase << ' ' << pkg.mappingBonus << '\n';
	}
	if ( !PHYSFS_deinit() ) { return 5; }
	return result;
}
