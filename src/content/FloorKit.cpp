#include "FloorKit.hpp"

#include "FloorReader.hpp"
#include "Scenery.hpp"
#include <algorithm>
#include <random>
#include <set>

namespace Overhaul {
namespace FloorKit {
namespace {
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

void readArt(Reader& links, const char* key, Links::Art& art, std::string& error)
{
	const auto* v = links.find(key, false);
	if ( !v ) { return; }
	Reader reader(*v, std::string("kit.links.") + key, error);
	reader.model("model", art.model);
	reader.integer("height", art.height, -1000, 1000);
	reader.number("out", art.out, 0, 336);
	reader.done();
}
void readTraps(const rapidjson::Value& value, Kit& kit, std::string& error)
{
	Reader reader(value, "kit.traps", error);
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

// Settings that both kinds of kit take.
void readShared(Reader& root, Kit& kit, std::string& error)
{
	root.integer("quiet", kit.quiet, 0, 100, false);
	root.integer("hall", kit.hall, 0, 10, false);
	root.integer("wall_gap", kit.wallGap, 0, 7, false);
	root.name("rooms", kit.rooms, false);
	root.integer("room_ceiling", kit.roomCeiling, 0, 1000, false);
	root.flag("open_edges", kit.openEdges);
	if ( const auto* list = root.array("nodes", false, 8) )
	{
		for ( const auto& id : list->GetArray() )
		{
			if ( !Reader::isName(id) ) { root.fail("nodes must hold node ids"); break; }
			kit.nodes.push_back(id.GetString());
		}
	}
	if ( const auto* list = root.array("guests", false, 4) )
	{
		for ( const auto& item : list->GetArray() )
		{
			Guest guest;
			Reader reader(item, "kit.guests", error);
			reader.name("kind", guest.kind);
			reader.name("role", guest.role);
			reader.flag("rim", guest.rim);
			reader.done();
			if ( guest.kind != "secret" && guest.kind != "shop" && guest.kind != "treasure" && guest.kind != "station" )
			{
				reader.fail("kind must be secret, shop, treasure or station");
			}
			for ( const auto& other : kit.guests )
			{
				if ( other.kind == guest.kind || other.role == guest.role ) { reader.fail("kind and role can each be used once"); }
			}
			kit.guests.push_back(guest);
		}
	}
	if ( const auto* list = root.array("leave_out", false, 7) )
	{
		// The furnishings that the generator scatters: campfire, fountain, sink, chest, headstone, table and chair.
		const std::set<int> scattered = { 12, 14, 15, 21, 39, 59, 60 };
		for ( const auto& sprite : list->GetArray() )
		{
			if ( !sprite.IsInt() || !scattered.count(sprite.GetInt()) ) { root.fail("leave_out must hold 12, 14, 15, 21, 39, 59 or 60"); break; }
			if ( std::count(kit.leaveOut.begin(), kit.leaveOut.end(), sprite.GetInt()) ) { root.fail("leave_out holds a sprite twice"); break; }
			kit.leaveOut.push_back(sprite.GetInt());
		}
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
}

namespace Maze = Overhaul::FloorMaze;

void readList(Reader& reader, const char* key, std::vector<int>& result, size_t size, int low, int high, bool required = true)
{
	const auto* list = reader.array(key, required, size);
	if ( !list ) { return; }
	result.clear();
	for ( const auto& v : list->GetArray() )
	{
		if ( !v.IsInt() || v.GetInt() < low || v.GetInt() > high ) { reader.fail(std::string(key) + " is out of range"); break; }
		result.push_back(v.GetInt());
	}
}

void readRange(Reader& maze, const char* key, int& least, int& most, int* saves, std::string& error)
{
	const auto* v = maze.find(key, false);
	if ( !v ) { return; }
	Reader reader(*v, std::string("kit.maze.") + key, error);
	reader.integer("least", least, 0, 16);
	reader.integer("most", most, least, 16);
	if ( saves ) { reader.integer("saves", *saves, 1, 200, false); }
	reader.done();
}

bool readMaze(const rapidjson::Value& value, Kit& kit, MazeKit& maze, std::string& error)
{
	Maze::Settings& s = maze.settings;
	Reader reader(value, "kit.maze", error);
	std::vector<int> area, grid, size{ 5, 4 };
	readList(reader, "area", area, 2, 0, 250);
	std::vector<int> extent;
	readList(reader, "size", extent, 2, 6, 120);
	readList(reader, "grid", grid, 2, 2, 20);
	if ( error.empty() && (area.size() != 2 || extent.size() != 2 || grid.size() != 2) ) { reader.fail("area, size and grid each need two numbers"); }
	readList(reader, "room_size", size, 2, 3, 11, false);
	if ( !error.empty() || size.size() != 2 ) { reader.fail("room_size needs two numbers"); return false; }
	maze.x = area[0];
	maze.y = area[1];
	s.width = extent[0];
	s.height = extent[1];
	s.columns = grid[0];
	s.rows = grid[1];
	s.roomWidth = size[0];
	s.roomHeight = size[1];
	reader.integer("spacing", s.spacing, 4, 20);
	reader.integer("drop", s.drop, 0, 60, false);
	reader.integer("loops", s.loops, 0, 64, false);
	std::string side = "e";
	reader.name("side", side, false);
	const auto sideIndex = std::string("eswn").find(side);
	if ( side.size() != 1 || sideIndex == std::string::npos ) { reader.fail("side must be e, s, w or n"); }
	else { s.side = static_cast<int>(sideIndex); }
	if ( const auto* list = reader.array("entrances", true, 8) )
	{
		for ( const auto& one : list->GetArray() )
		{
			std::vector<int> choices;
			if ( one.IsArray() ) { for ( const auto& n : one.GetArray() ) { if ( n.IsInt() ) { choices.push_back(n.GetInt()); } } }
			if ( choices.empty() || choices.size() != one.Size() ) { reader.fail("entrances must hold lists of grid places"); break; }
			s.entrances.push_back(choices);
		}
	}
	readList(reader, "wide", s.wide, 8, 0, 100, false);
	reader.integer("tracks", s.tracks, 0, 100, false);
	if ( const auto* list = reader.array("rooms", false, 12) )
	{
		for ( const auto& item : list->GetArray() )
		{
			Maze::Room room;
			Reader entry(item, "kit.maze.rooms", error);
			entry.name("role", room.role);
			entry.integer("percent", room.percent, 1, 100, false);
			entry.flag("locked", room.locked);
			entry.done();
			for ( const auto& guest : kit.guests ) { if ( guest.role == room.role ) { room.guest = true; } }
			for ( const auto& other : s.rooms ) { if ( other.role == room.role ) { entry.fail("role " + room.role + " is used twice"); } }
			s.rooms.push_back(room);
		}
	}
	for ( const auto& guest : kit.guests )
	{
		const auto same = [&](const Maze::Room& room) { return room.role == guest.role; };
		if ( error.empty() && std::none_of(s.rooms.begin(), s.rooms.end(), same) ) { reader.fail("rooms has no " + guest.role); }
	}
	reader.integer("dead_ends", s.deadEnds, 0, 32, false);
	reader.integer("trail_off", s.trailOff, 0, 12, false);
	readRange(reader, "shortcuts", s.shortcutLeast, s.shortcutMost, &s.shortcutSaves, error);
	readRange(reader, "hidden", s.hiddenLeast, s.hiddenMost, nullptr, error);
	if ( const auto* v = reader.find("detour", false) )
	{
		Reader detour(*v, "kit.maze.detour", error);
		detour.integer("steps", s.detourSteps, 0, 200);
		detour.integer("turns", s.detourTurns, 0, 40);
		detour.done();
	}
	reader.integer("apart", s.apart, 1, 40, false);
	reader.integer("clear", s.clear, 0, 40, false);
	reader.integer("tries", s.tries, 1, 2000, false);
	int fallback = 1;
	reader.integer("fallback", fallback, 1, 1000000, false);
	s.fallback = static_cast<unsigned>(fallback);
	reader.name("door", maze.door, false);
	reader.name("key", maze.key, false);
	if ( error.empty() && (maze.door.empty() || maze.key.empty())
		&& std::any_of(s.rooms.begin(), s.rooms.end(), [](const Maze::Room& room) { return room.locked; }) ) { reader.fail("a locked room needs door and key"); }
	reader.flag("dark_puts_out", maze.darkPutsOut);
	if ( const auto* leaf = reader.find("door_leaf", false) )
	{
		Reader entry(*leaf, "kit.maze.door_leaf", error);
		entry.model("model", maze.doorLeaf.model);
		entry.integer("height", maze.doorLeaf.height, -400, 1000);
		entry.done();
	}
	if ( const auto* list = reader.array("parts", false, 32) )
	{
		for ( const auto& item : list->GetArray() )
		{
			MazeKit::Part part;
			Reader entry(item, "kit.maze.parts", error);
			entry.name("id", part.id);
			entry.integer("x", part.x, 0, 255);
			entry.integer("y", part.y, 0, 255);
			entry.done();
			maze.parts.push_back(part);
		}
	}
	if ( const auto* list = reader.array("choices", false, 32) )
	{
		for ( const auto& item : list->GetArray() )
		{
			MazeKit::Choice choice;
			Reader entry(item, "kit.maze.choices", error);
			entry.integer("weight", choice.weight, 1, 1000);
			if ( const auto* ids = entry.array("parts", false, 32) )
			{
				for ( const auto& id : ids->GetArray() )
				{
					size_t n = 0;
					while ( n < maze.parts.size() && !(Reader::isName(id) && maze.parts[n].id == id.GetString()) ) { ++n; }
					if ( n == maze.parts.size() ) { entry.fail("parts must hold ids from kit.maze.parts"); break; }
					choice.parts.push_back(static_cast<int>(n));
				}
			}
			entry.done();
			maze.choices.push_back(choice);
		}
	}
	if ( const auto* list = reader.array("art", false, 128) )
	{
		const std::set<std::string> kinds = { "straight", "bend", "fork", "cross", "end", "alone", "join", "track", "trail", "crack", "span" };
		for ( const auto& item : list->GetArray() )
		{
			MazeKit::Art art;
			Reader entry(item, "kit.maze.art", error);
			entry.name("on", art.on);
			entry.integer("width", art.width, 0, 3, false);
			entry.integer("step", art.step, 0, 12, false);
			entry.integer("percent", art.percent, 1, 100, false);
			entry.integer("most", art.most, 0, 1000, false);
			entry.name("stamp", art.stamp, false);
			if ( const auto* models = entry.array("models", false, 16) )
			{
				for ( const auto& one : models->GetArray() )
				{
					MazeKit::Model model;
					Reader m(one, "kit.maze.art.models", error);
					m.model("model", model.model);
					m.integer("height", model.height, -400, 1000);
					m.done();
					art.models.push_back(model);
				}
			}
			entry.done();
			if ( error.empty() && !kinds.count(art.on) ) { entry.fail("on " + art.on + " is not a shape"); }
			if ( error.empty() && art.models.empty() && art.stamp.empty() ) { entry.fail("needs models or a stamp"); }
			maze.art.push_back(art);
		}
	}
	reader.done();
	if ( error.empty() ) { const auto problem = Maze::check(s); if ( !problem.empty() ) { reader.fail(problem); } }
	return error.empty();
}
}

bool read(const rapidjson::Value& value, Kit& kit, std::string& error)
{
	error.clear();
	Reader root(value, "kit", error);
	if ( const auto* v = root.find("maze", false) )
	{
		auto maze = std::make_shared<MazeKit>();
		readShared(root, kit, error);
		if ( const auto* traps = root.find("traps", false) ) { readTraps(*traps, kit, error); }
		if ( !readMaze(*v, kit, *maze, error) ) { return false; }
		root.done();
		kit.maze = maze;
		// the last resort must work with every room and the most nodes
		std::vector<int> rooms;
		for ( int n = 0; n < static_cast<int>(maze->settings.rooms.size()); ++n ) { rooms.push_back(n); }
		FloorMaze::Layout layout;
		std::mt19937 rng(maze->settings.fallback);
		if ( error.empty() && !FloorMaze::plan(maze->settings, rooms, {}, [&](int count) { return static_cast<int>(rng() % count); }, layout) )
		{
			root.fail("maze has no possible layout");
		}
		return error.empty();
	}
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
	if ( const auto* list = root.array("sides", false, 16) )
	{
		for ( const auto& side : list->GetArray() )
		{
			if ( !Reader::isName(side) ) { root.fail("sides must hold role names"); break; }
			kit.sides.push_back(side.GetString());
		}
	}
	root.integer("min_sides", kit.minSides, 0, static_cast<int>(kit.sides.size()), false);
	root.integer("sides_per_path", kit.sidesPerPath, 1, 2, false);
	root.flag("outer_ends", kit.outerEnds);
	readShared(root, kit, error);
	if ( error.empty() && kit.guest("station") ) { root.fail("a station room needs a maze kit"); }
	if ( const auto* v = root.find("mix", false) )
	{
		Reader reader(*v, "kit.mix", error);
		reader.integer("least", kit.mix.least, 0, 32);
		reader.integer("most", kit.mix.most, std::max(1, kit.mix.least), 32);
		int most = 0;
		if ( const auto* list = reader.array("roles", true, 16) )
		{
			for ( const auto& item : list->GetArray() )
			{
				Mix::Role role;
				Reader entry(item, "kit.mix.roles", error);
				entry.name("role", role.role);
				entry.integer("weight", role.weight, 1, 100, false);
				entry.integer("most", role.most, 1, 32, false);
				entry.done();
				for ( const auto& other : kit.mix.roles ) { if ( other.role == role.role ) { entry.fail("role " + role.role + " is used twice"); } }
				most += role.most;
				kit.mix.roles.push_back(role);
			}
		}
		if ( most < kit.mix.most ) { reader.fail("roles allow fewer pieces than most"); }
		reader.done();
	}
	if ( const auto* v = root.find("links", false) )
	{
		Reader reader(*v, "kit.links", error);
		if ( const auto* list = reader.array("roles", true, 16) )
		{
			for ( const auto& role : list->GetArray() )
			{
				if ( !Reader::isName(role) ) { reader.fail("roles must hold role names"); break; }
				kit.links.roles.push_back(role.GetString());
			}
		}
		reader.integer("first_row", kit.links.firstRow, 1, std::max(1, kit.cell - 2));
		reader.integer("last_row", kit.links.lastRow, kit.links.firstRow, std::max(1, kit.cell - 2));
		reader.integer("shortest", kit.links.shortest, 0, 100, false);
		readArt(reader, "open", kit.links.open, error);
		readArt(reader, "closed", kit.links.closed, error);
		reader.done();
	}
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
			std::string open, view;
			Reader reader(item, "kit.pieces", error);
			reader.name("id", piece.id);
			reader.name("role", piece.role);
			reader.name("open", open, piece.role != "fill");
			reader.name("view", view, false);
			reader.flag("lit", piece.lit);
			reader.integer("weight", piece.weight, 1, 100, false);
			reader.done();
			if ( !error.empty() ) { break; }
			for ( const char side : open )
			{
				const auto bit = std::string("eswn").find(side);
				if ( bit == std::string::npos || piece.open >> bit & 1 ) { reader.fail("open must use each of e, s, w and n once at most"); break; }
				piece.open |= 1 << bit;
			}
			for ( const char side : view )
			{
				const auto bit = std::string("eswn").find(side);
				if ( bit == std::string::npos || (piece.open | piece.view) >> bit & 1 || piece.role == "fill" ) { reader.fail("view must use closed sides of a piece that is not fill, once each"); break; }
				piece.view |= 1 << bit;
			}
			if ( !ids.insert(piece.id).second ) { reader.fail("id " + piece.id + " is used twice"); }
			if ( piece.role == "fill" ) { if ( piece.open ) { reader.fail(piece.id + " fills an unused place, so it cannot open"); } }
			else if ( piece.role != "path" && piece.open != 1 ) { reader.fail(piece.id + " must open to e only"); }
			// A piece with a view may not fit, so it cannot be the only one of its shape.
			for ( int turn = 0; turn < 4 && !piece.view; ++turn ) { shapes[piece.role].insert(turned(piece.open, turn)); }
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
	for ( const auto& guest : kit.guests ) { needed.push_back(guest.role); }
	for ( const auto& role : kit.mix.roles ) { needed.push_back(role.role); }
	for ( const auto& role : kit.links.roles ) { needed.push_back(role); }
	for ( const auto& role : needed )
	{
		if ( error.empty() && !shapes.count(role) ) { root.fail("pieces has no " + role); }
	}
	// Any pair of openings can occur on the route, and a side piece adds a third.
	for ( const int mask : { 5, 3, 7 } )
	{
		if ( error.empty() && !shapes["path"].count(mask) ) { root.fail("pieces needs path shapes ew, es and ewn"); }
	}
	if ( error.empty() && kit.sidesPerPath > 1 && !shapes["path"].count(15) ) { root.fail("pieces needs path shape ewsn when sides_per_path is 2"); }
	for ( const auto& guest : kit.guests )
	{
		// The generator fills the piece, so nothing else may use it.
		const auto same = [&](const Mix::Role& role) { return role.role == guest.role; };
		if ( error.empty() && (guest.role == "path" || guest.role == "start" || guest.role == "exit" || guest.role == "door" || guest.role == "fill"
			|| std::count(kit.sides.begin(), kit.sides.end(), guest.role) || std::any_of(kit.mix.roles.begin(), kit.mix.roles.end(), same)) )
		{
			root.fail("guests needs roles of their own");
		}
	}
	if ( const auto* v = root.find("traps", false) ) { readTraps(*v, kit, error); }
	root.done();
	// Settings that are fine one by one can still leave no room for each other.
	for ( unsigned seed = 0; seed < 8 && error.empty(); ++seed )
	{
		std::mt19937 rng(seed);
		Plan layout;
		Needs all;
		for ( const auto& guest : kit.guests ) { all.guests.push_back(guest.kind); }
		if ( !plan(kit, all, [&](int count) { return static_cast<int>(rng() % count); }, layout) ) { root.fail("has no possible layout; change route_min, route_max, bends, min_sides or mix"); }
	}
	return error.empty();
}

namespace {
struct Spot { int x, y, dir; };

template<typename T> void shuffle(std::vector<T>& list, const Pick& pick)
{
	for ( int i = static_cast<int>(list.size()) - 1; i > 0; --i ) { std::swap(list[i], list[pick(i + 1)]); }
}

bool contains(const std::vector<std::string>& list, const std::string& value) { return std::find(list.begin(), list.end(), value) != list.end(); }

// Pieces crossed on the shortest way from the start to the exit.
int distance(const Plan& plan, bool links)
{
	std::vector<int> steps(plan.cells.size(), 0), queue;
	for ( size_t n = 0; n < plan.cells.size(); ++n ) { if ( plan.cells[n].role == "start" ) { queue.push_back(static_cast<int>(n)); steps[n] = 1; } }
	for ( size_t n = 0; n < queue.size(); ++n )
	{
		const Cell& cell = plan.cells[queue[n]];
		if ( cell.role == "exit" ) { return steps[queue[n]]; }
		for ( int d = 0; d < 4; ++d )
		{
			const int to = queue[n] + dx[d] + dy[d] * plan.columns;
			if ( ((cell.mask | (links ? cell.links : 0)) >> d & 1) && !steps[to] ) { steps[to] = steps[queue[n]] + 1; queue.push_back(to); }
		}
	}
	return 0;
}

// One attempt. Failures are common and cheap, so the caller tries again.
bool attempt(const Kit& kit, const Needs& needs, const Pick& pick, Plan& result)
{
	const int doors = needs.doors;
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
	if ( kit.outerEnds && (route[1].second != 1 || route[route.size() - 2].second != kit.rows - 2) ) { return false; }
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

	// Side pieces hang off the route. Doors go first because they need the rim.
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
	std::map<std::pair<int, int>, int> used;
	std::vector<Spot> placed;
	const auto attach = [&](const Spot& spot, const std::string& role)
	{
		const std::pair<int, int> host(spot.x + dx[spot.dir], spot.y + dy[spot.dir]);
		Cell& cell = plan.at(spot.x, spot.y);
		if ( !cell.role.empty() || used[host] >= kit.sidesPerPath ) { return false; }
		cell.role = role;
		cell.mask = 1 << spot.dir;
		plan.at(host.first, host.second).mask |= 1 << (spot.dir + 2) % 4;
		++used[host];
		return true;
	};
	const auto onRim = [&](const Spot& spot) { return !plan.inside(spot.x - dx[spot.dir], spot.y - dy[spot.dir]); };
	for ( const auto& spot : spots )
	{
		const int out = (spot.dir + 2) % 4;
		if ( static_cast<int>(placed.size()) == doors ) { break; }
		if ( !onRim(spot) ) { continue; }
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
	for ( const auto& kind : needs.guests )
	{
		const Guest* guest = kit.guest(kind);
		const auto spot = guest ? std::find_if(spots.begin(), spots.end(), [&](const Spot& one) { return (!guest->rim || onRim(one)) && attach(one, guest->role); }) : spots.end();
		if ( spot == spots.end() ) { return false; }
		plan.at(spot->x, spot->y).guest = kind;
	}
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
	if ( !kit.mix.roles.empty() )
	{
		const int count = kit.mix.least + pick(kit.mix.most - kit.mix.least + 1);
		std::vector<int> left;
		for ( const auto& role : kit.mix.roles ) { left.push_back(role.most); }
		int mixed = 0;
		for ( const auto& spot : spots )
		{
			int weight = 0;
			for ( size_t n = 0; n < left.size(); ++n ) { weight += left[n] ? kit.mix.roles[n].weight : 0; }
			if ( mixed == count || !weight ) { break; }
			int at = pick(weight);
			size_t n = 0;
			for ( ; !left[n] || at >= kit.mix.roles[n].weight; ++n ) { at -= left[n] ? kit.mix.roles[n].weight : 0; }
			if ( attach(spot, kit.mix.roles[n].role) ) { --left[n]; ++mixed; }
		}
		if ( mixed < kit.mix.least - doors ) { return false; }
	}

	for ( int y = 0; y < plan.rows; ++y )
	{
		for ( int x = 0; x < plan.columns; ++x )
		{
			for ( int d = 0; d < 2; ++d )
			{
				if ( !plan.inside(x + dx[d], y + dy[d]) ) { continue; }
				Cell& cell = plan.at(x, y);
				Cell& next = plan.at(x + dx[d], y + dy[d]);
				// The walkway crosses the sides, not the front or back.
				if ( !contains(kit.links.roles, cell.role) || !contains(kit.links.roles, next.role) || cell.mask != next.mask || (cell.mask & (5 << d)) ) { continue; }
				cell.links |= 1 << d;
				next.links |= 4 << d;
			}
		}
	}
	if ( kit.links.shortest && distance(plan, true) * 100 < distance(plan, false) * kit.links.shortest ) { return false; }
	if ( std::any_of(kit.pieces.begin(), kit.pieces.end(), [](const Piece& piece) { return piece.role == "fill"; }) )
	{
		for ( auto& cell : plan.cells ) { if ( cell.role.empty() ) { cell.role = "fill"; } }
	}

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
				cell.links = turned(cell.links, 1);
				if ( cell.out >= 0 ) { cell.out = (cell.out + 1) % 4; }
			}
		}
	}

	for ( size_t at = 0; at < plan.cells.size(); ++at )
	{
		Cell& cell = plan.cells[at];
		if ( cell.role.empty() ) { continue; }
		int clear = 0; // sides with nothing behind them
		for ( int d = 0; d < 4; ++d )
		{
			const int x = static_cast<int>(at) % plan.columns + dx[d], y = static_cast<int>(at) / plan.columns + dy[d];
			if ( !plan.inside(x, y) || plan.at(x, y).role.empty() || plan.at(x, y).role == "fill" ) { clear |= 1 << d; }
		}
		if ( cell.out >= 0 ) { clear &= ~(1 << cell.out); }
		std::vector<std::pair<int, int>> fits;
		int weight = 0;
		for ( size_t n = 0; n < kit.pieces.size(); ++n )
		{
			for ( int turn = 0; turn < 4; ++turn )
			{
				if ( kit.pieces[n].role == cell.role && turned(kit.pieces[n].open, turn) == cell.mask && !(turned(kit.pieces[n].view, turn) & ~clear) ) { fits.push_back({ static_cast<int>(n), turn }); weight += kit.pieces[n].weight; }
			}
		}
		if ( fits.empty() ) { return false; }
		int chosen = pick(weight);
		size_t n = 0;
		while ( chosen >= kit.pieces[fits[n].first].weight ) { chosen -= kit.pieces[fits[n++].first].weight; }
		cell.piece = fits[n].first;
		cell.turn = fits[n].second;
	}
	result = std::move(plan);
	return true;
}
}

bool plan(const Kit& kit, const Needs& needs, const Pick& pick, Plan& result)
{
	if ( needs.doors && std::none_of(kit.pieces.begin(), kit.pieces.end(), [](const Piece& piece) { return piece.role == "door"; }) ) { return false; }
	for ( int n = 0; n < 20000; ++n )
	{
		if ( attempt(kit, needs, pick, result) ) { return true; }
	}
	return false;
}
}
}
