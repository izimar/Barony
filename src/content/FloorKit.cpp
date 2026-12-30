#include "FloorKit.hpp"

#include "Scenery.hpp"
#include <algorithm>
#include <random>
#include <set>

namespace Overhaul {
namespace FloorKit {
namespace {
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

void readArt(Reader& traps, const char* key, TrapArt& art, int reach, std::string& error)
{
	const auto* v = traps.find(key, false);
	if ( !v ) { return; }
	Reader reader(*v, std::string("kit.traps.") + key, error);
	reader.model("model", art.model);
	reader.number("out", art.out, 0, 64);
	reader.integer("height", art.height, -400, 1000);
	reader.integer("first_plate", art.firstPlate, 1, reach);
	reader.integer("last_plate", art.lastPlate, art.firstPlate, reach);
	reader.done();
}
}

bool read(const rapidjson::Value& value, Kit& kit, std::string& error)
{
	error.clear();
	Reader root(value, "kit", error);
	root.integer("columns", kit.columns, 2, 8);
	root.integer("rows", kit.rows, 2, 8);
	root.integer("cell", kit.cell, 5, 21);
	if ( error.empty() && kit.cell % 2 == 0 ) { root.fail("cell must be odd, so sides have a middle"); }
	root.integer("route_min", kit.routeMin, 3, 64);
	root.integer("route_max", kit.routeMax, kit.routeMin, 64);
	if ( error.empty() && (kit.routeMin < kit.rows || kit.routeMax > kit.columns * kit.rows) )
	{
		root.fail("route_min must reach the last row and route_max must fit the grid");
	}
	root.integer("bends", kit.bends, 0, std::max(0, kit.routeMin - 2), false);
	root.integer("dark_stretch", kit.darkStretch, 0, 64, false);
	root.integer("quiet", kit.quiet, 0, 100, false);
	root.integer("hall", kit.hall, 0, 10, false);
	root.integer("wall_gap", kit.wallGap, 0, 7, false);
	root.name("rooms", kit.rooms, false);
	root.integer("room_ceiling", kit.roomCeiling, 0, 1000, false);
	if ( const auto* list = root.array("sides", false, 16) )
	{
		for ( const auto& side : list->GetArray() )
		{
			if ( !Reader::isName(side) ) { root.fail("sides must hold role names"); break; }
			kit.sides.push_back(side.GetString());
		}
	}
	root.integer("min_sides", kit.minSides, 0, static_cast<int>(kit.sides.size()), false);
	if ( const auto* list = root.array("rare_sides", false, 16) )
	{
		for ( const auto& item : list->GetArray() )
		{
			RareSide rare;
			Reader reader(item, "kit.rare_sides", error);
			reader.name("role", rare.role);
			reader.name("instead_of", rare.insteadOf);
			reader.integer("percent", rare.percent, 1, 100);
			reader.done();
			if ( std::find(kit.sides.begin(), kit.sides.end(), rare.insteadOf) == kit.sides.end() ) { reader.fail("instead_of must be one of the sides"); }
			kit.rareSides.push_back(rare);
		}
	}
	std::map<std::string, std::set<int>> shapes; // openings each role covers, in every turn
	if ( const auto* list = root.array("pieces", true, 64) )
	{
		std::set<std::string> ids;
		for ( const auto& item : list->GetArray() )
		{
			Piece piece;
			std::string open;
			Reader reader(item, "kit.pieces", error);
			reader.name("id", piece.id);
			reader.name("role", piece.role);
			reader.name("open", open);
			reader.flag("lit", piece.lit);
			reader.done();
			if ( !error.empty() ) { break; }
			for ( const char side : open )
			{
				const auto bit = std::string("eswn").find(side);
				if ( bit == std::string::npos || piece.open >> bit & 1 ) { reader.fail("open must use each of e, s, w and n once at most"); break; }
				piece.open |= 1 << bit;
			}
			if ( !ids.insert(piece.id).second ) { reader.fail("id " + piece.id + " is used twice"); }
			if ( piece.role != "path" && piece.open != 1 ) { reader.fail(piece.id + " must open to e only"); }
			for ( int turn = 0; turn < 4; ++turn ) { shapes[piece.role].insert(turned(piece.open, turn)); }
			kit.pieces.push_back(piece);
		}
	}
	if ( const auto* list = root.array("lit_roles", false, 16) )
	{
		for ( const auto& role : list->GetArray() )
		{
			if ( !Reader::isName(role) || !shapes.count(role.GetString()) || std::string(role.GetString()) == "path" ) { root.fail("lit_roles must hold roles of the pieces other than path"); break; }
			kit.litRoles.push_back(role.GetString());
		}
	}
	else
	{
		for ( const auto& shape : shapes ) { if ( shape.first != "path" ) { kit.litRoles.push_back(shape.first); } }
	}
	if ( const auto* list = root.array("chances", false, 16) )
	{
		for ( const auto& item : list->GetArray() )
		{
			Chance chance;
			Reader reader(item, "kit.chances", error);
			reader.name("role", chance.role);
			reader.integer("sprite", chance.sprite, 2, 1000);
			reader.integer("percent", chance.percent, 0, 99);
			reader.done();
			if ( error.empty() && !shapes.count(chance.role) ) { reader.fail("role " + chance.role + " has no piece"); }
			kit.chances.push_back(chance);
		}
	}
	std::vector<std::string> needed = kit.sides;
	needed.insert(needed.end(), { "start", "exit" });
	for ( const auto& rare : kit.rareSides ) { needed.push_back(rare.role); }
	for ( const auto& role : needed )
	{
		if ( error.empty() && !shapes.count(role) ) { root.fail("pieces has no " + role); }
	}
	// Any pair of openings can occur on the route, and a side piece adds a third.
	for ( const int mask : { 5, 3, 7 } )
	{
		if ( error.empty() && !shapes["path"].count(mask) ) { root.fail("pieces needs path shapes ew, es and ewn"); }
	}
	if ( const auto* list = root.array("props", false, 16) )
	{
		for ( const auto& item : list->GetArray() )
		{
			Prop prop;
			Reader reader(item, "kit.props", error);
			reader.integer("count", prop.count, 1, 20);
			if ( const auto* sprites = reader.array("sprites", true, 16) )
			{
				for ( const auto& sprite : sprites->GetArray() )
				{
					if ( !sprite.IsInt() || sprite.GetInt() < 1 || sprite.GetInt() > 1000 ) { reader.fail("sprites must hold editor sprite numbers"); break; }
					prop.sprites.push_back(sprite.GetInt());
				}
			}
			reader.done();
			kit.props.push_back(prop);
		}
	}
	if ( const auto* v = root.find("traps", false) )
	{
		Reader reader(*v, "kit.traps", error);
		reader.integer("width", kit.traps.width, 1, 9);
		if ( error.empty() && kit.traps.width % 2 == 0 ) { reader.fail("width must be odd"); }
		reader.integer("reach", kit.traps.reach, 1, 10);
		reader.number("light", kit.traps.light, 0, 50, false);
		reader.model("plate_model", kit.traps.plateModel);
		reader.integer("plate_height", kit.traps.plateHeight, -100, 100);
		readArt(reader, "boulder", kit.traps.boulder, kit.traps.reach, error);
		readArt(reader, "arrow", kit.traps.arrow, kit.traps.reach, error);
		reader.done();
	}
	root.done();
	// Settings that are fine one by one can still leave no room for each other.
	for ( unsigned seed = 0; seed < 8 && error.empty(); ++seed )
	{
		std::mt19937 rng(seed);
		Plan layout;
		if ( !plan(kit, 0, [&](int count) { return static_cast<int>(rng() % count); }, layout) ) { root.fail("has no possible layout; change route_min, route_max, bends or min_sides"); }
	}
	return error.empty();
}

namespace {
struct Spot { int x, y, dir; };

template<typename T> void shuffle(std::vector<T>& list, const Pick& pick)
{
	for ( int i = static_cast<int>(list.size()) - 1; i > 0; --i ) { std::swap(list[i], list[pick(i + 1)]); }
}

// One attempt. Failures are common and cheap, so the caller tries again.
bool attempt(const Kit& kit, int doors, const Pick& pick, Plan& result)
{
	Plan plan;
	plan.columns = kit.columns;
	plan.rows = kit.rows;
	plan.cells.assign(kit.columns * kit.rows, Cell());

	// A walk from the first row to the last that never enters a cell twice.
	std::vector<std::pair<int, int>> route;
	std::set<std::pair<int, int>> seen;
	std::pair<int, int> here(pick(kit.columns), 0);
	while ( true )
	{
		route.push_back(here);
		seen.insert(here);
		const int length = static_cast<int>(route.size());
		const bool ready = here.second == kit.rows - 1 && length >= kit.routeMin;
		if ( ready && (length == kit.routeMax || pick(3) == 0) ) { break; }
		std::vector<std::pair<int, int>> next;
		for ( int d = 0; d < 4; ++d )
		{
			const std::pair<int, int> to(here.first + dx[d], here.second + dy[d]);
			if ( plan.inside(to.first, to.second) && !seen.count(to) ) { next.push_back(to); }
		}
		if ( next.empty() || length == kit.routeMax )
		{
			if ( ready ) { break; }
			return false;
		}
		here = next[pick(static_cast<int>(next.size()))];
	}
	int bends = 0;
	for ( size_t n = 0; n < route.size(); ++n )
	{
		Cell& cell = plan.at(route[n].first, route[n].second);
		cell.role = n == 0 ? "start" : n + 1 == route.size() ? "exit" : "path";
		for ( int d = 0; d < 4; ++d )
		{
			const std::pair<int, int> to(route[n].first + dx[d], route[n].second + dy[d]);
			if ( (n > 0 && route[n - 1] == to) || (n + 1 < route.size() && route[n + 1] == to) ) { cell.mask |= 1 << d; }
		}
		if ( cell.role == "path" && cell.mask != 5 && cell.mask != 10 ) { ++bends; }
	}
	if ( bends < kit.bends ) { return false; }

	// Side pieces hang off the route, at most one for each piece of it. Doors go first because they need the rim.
	std::vector<Spot> spots;
	for ( int y = 0; y < plan.rows; ++y )
	{
		for ( int x = 0; x < plan.columns; ++x )
		{
			for ( int d = 0; d < 4 && plan.at(x, y).role.empty(); ++d )
			{
				if ( plan.inside(x + dx[d], y + dy[d]) && plan.at(x + dx[d], y + dy[d]).role == "path" ) { spots.push_back({ x, y, d }); }
			}
		}
	}
	shuffle(spots, pick);
	std::set<std::pair<int, int>> used;
	std::vector<Spot> placed;
	const auto attach = [&](const Spot& spot, const std::string& role)
	{
		const std::pair<int, int> host(spot.x + dx[spot.dir], spot.y + dy[spot.dir]);
		Cell& cell = plan.at(spot.x, spot.y);
		if ( !cell.role.empty() || used.count(host) ) { return false; }
		cell.role = role;
		cell.mask = 1 << spot.dir;
		plan.at(host.first, host.second).mask |= 1 << (spot.dir + 2) % 4;
		used.insert(host);
		return true;
	};
	for ( const auto& spot : spots )
	{
		const int out = (spot.dir + 2) % 4;
		if ( static_cast<int>(placed.size()) == doors ) { break; }
		if ( plan.inside(spot.x + dx[out], spot.y + dy[out]) ) { continue; }
		// Rooms on the same side need space between them.
		bool crowded = false;
		for ( const auto& other : placed )
		{
			if ( other.dir == spot.dir && std::abs(other.x - spot.x) + std::abs(other.y - spot.y) < 2 ) { crowded = true; }
		}
		if ( crowded || !attach(spot, "door") ) { continue; }
		plan.at(spot.x, spot.y).out = out;
		placed.push_back(spot);
	}
	if ( static_cast<int>(placed.size()) < doors ) { return false; }
	auto roles = kit.sides;
	for ( const auto& rare : kit.rareSides )
	{
		// The first of its kind is the likeliest to fit.
		const bool chosen = pick(100) < rare.percent;
		const auto it = std::find(roles.begin(), roles.end(), rare.insteadOf);
		if ( chosen && it != roles.end() ) { *it = rare.role; }
	}
	int sides = 0;
	for ( const auto& role : roles )
	{
		if ( std::any_of(spots.begin(), spots.end(), [&](const Spot& spot) { return attach(spot, role); }) ) { ++sides; }
		else { break; }
	}
	// A floor that gives up space for doors may give up as many side pieces.
	if ( sides < kit.minSides - doors ) { return false; }

	for ( auto& cell : plan.cells ) { cell.light = std::find(kit.litRoles.begin(), kit.litRoles.end(), cell.role) != kit.litRoles.end(); }
	int dark = 0;
	for ( const auto& step : route )
	{
		Cell& cell = plan.at(step.first, step.second);
		if ( cell.role != "path" || !kit.darkStretch ) { continue; }
		bool byLight = false;
		for ( int d = 0; d < 4; ++d )
		{
			if ( cell.mask >> d & 1 && plan.at(step.first + dx[d], step.second + dy[d]).light ) { byLight = true; }
		}
		dark = byLight ? 0 : dark + 1;
		if ( dark >= kit.darkStretch ) { cell.light = true; dark = 0; }
	}

	// Turn the whole floor, so the way out is not always on the same side. Only square grids can turn a quarter.
	const int step = plan.columns == plan.rows ? 1 : 2;
	for ( int n = pick(4 / step) * step; n > 0; --n )
	{
		Plan old = plan;
		std::swap(plan.columns, plan.rows);
		for ( int y = 0; y < old.rows; ++y )
		{
			for ( int x = 0; x < old.columns; ++x )
			{
				Cell& cell = plan.at(old.rows - 1 - y, x);
				cell = old.at(x, y);
				cell.mask = turned(cell.mask, 1);
				if ( cell.out >= 0 ) { cell.out = (cell.out + 1) % 4; }
			}
		}
	}

	for ( auto& cell : plan.cells )
	{
		if ( cell.role.empty() ) { continue; }
		std::vector<std::pair<int, int>> fits;
		for ( size_t n = 0; n < kit.pieces.size(); ++n )
		{
			for ( int turn = 0; turn < 4; ++turn )
			{
				if ( kit.pieces[n].role == cell.role && turned(kit.pieces[n].open, turn) == cell.mask ) { fits.push_back({ static_cast<int>(n), turn }); }
			}
		}
		if ( fits.empty() ) { return false; }
		const auto fit = fits[pick(static_cast<int>(fits.size()))];
		cell.piece = fit.first;
		cell.turn = fit.second;
	}
	result = std::move(plan);
	return true;
}
}

bool plan(const Kit& kit, int doors, const Pick& pick, Plan& result)
{
	if ( doors && std::none_of(kit.pieces.begin(), kit.pieces.end(), [](const Piece& piece) { return piece.role == "door"; }) ) { return false; }
	for ( int n = 0; n < 20000; ++n )
	{
		if ( attempt(kit, doors, pick, result) ) { return true; }
	}
	return false;
}
}
}
