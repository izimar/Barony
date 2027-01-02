#include "FloorMaze.hpp"

#include <algorithm>
#include <cstdlib>
#include <numeric>

namespace Overhaul {
namespace FloorMaze {
namespace {
template<typename T> void shuffle(std::vector<T>& list, const Pick& pick)
{
	for ( int n = static_cast<int>(list.size()) - 1; n > 0; --n ) { std::swap(list[n], list[pick(n + 1)]); }
}

bool chance(int percent, const Pick& pick) { return pick(100) < percent; }

// Where a side's entrances are: the number of grid points along it.
int alongSide(const Settings& s) { return s.side % 2 ? s.columns : s.rows; }

struct Draw
{
	const Settings& s;
	const Pick& pick;
	Layout& out;
	struct Edge { int a, b; bool wide; };
	std::vector<Edge> edges;
	std::vector<Spot> points;
	std::vector<char> gone;

	bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < s.width && y < s.height; }
	unsigned char& tile(int x, int y) { return out.tiles[x + y * s.width]; }
	bool solid(int x, int y) const { return inside(x, y) && out.tiles[x + y * s.width] == Rock; }
	bool tunnel(int x, int y) const { const Tile t = out.at(x, y); return t == Tight || t == Wide; }

	void dig(int x, int y, int wide)
	{
		for ( int a = x; a < x + wide; ++a )
		{
			for ( int b = y; b < y + wide; ++b )
			{
				if ( inside(a, b) ) { tile(a, b) = std::max<unsigned char>(tile(a, b), static_cast<unsigned char>(wide)); }
			}
		}
	}
	void line(Spot from, Spot to, int wide)
	{
		const int sx = (to.x > from.x) - (to.x < from.x), sy = (to.y > from.y) - (to.y < from.y);
		for ( ;; from.x += sx, from.y += sy )
		{
			dig(from.x, from.y, wide);
			if ( from.x == to.x && from.y == to.y ) { break; }
		}
	}

	int column(int point) const { return point % s.columns; }
	int row(int point) const { return point / s.columns; }
	// The grid point at one place along the entrance side.
	int sidePoint(int n) const
	{
		switch ( s.side )
		{
		case 0: return s.columns - 1 + n * s.columns;
		case 1: return n + (s.rows - 1) * s.columns;
		case 2: return n * s.columns;
		default: return n;
		}
	}
	bool onSide(int point) const
	{
		return s.side == 0 ? column(point) == s.columns - 1 : s.side == 1 ? row(point) == s.rows - 1
			: s.side == 2 ? column(point) == 0 : row(point) == 0;
	}
	// Tiles from the entrance side.
	int depth(int x, int y) const
	{
		return s.side == 0 ? s.width - 1 - x : s.side == 1 ? s.height - 1 - y : s.side == 2 ? x : y;
	}

	std::vector<int> route(int from, int to) const
	{
		std::vector<int> came(points.size(), -1), queue{ from };
		std::vector<char> seen(points.size(), 0);
		seen[from] = 1;
		for ( size_t n = 0; n < queue.size(); ++n )
		{
			for ( int e = 0; e < static_cast<int>(edges.size()); ++e )
			{
				const Edge& edge = edges[e];
				if ( edge.a != queue[n] && edge.b != queue[n] ) { continue; }
				const int next = edge.a == queue[n] ? edge.b : edge.a;
				if ( seen[next] ) { continue; }
				seen[next] = 1;
				came[next] = e;
				queue.push_back(next);
			}
		}
		std::vector<int> result;
		for ( int at = to; came[at] >= 0; )
		{
			const Edge& edge = edges[came[at]];
			result.push_back(came[at]);
			at = edge.a == at ? edge.b : edge.a;
		}
		return result;
	}

	// Open tiles that touch a room from outside, each with the side that leads back out.
	std::vector<Face> into(const Chosen& room) const
	{
		std::vector<Face> result;
		for ( int x = room.x; x < room.x + s.roomWidth; ++x )
		{
			for ( int y = room.y; y < room.y + s.roomHeight; ++y )
			{
				for ( int d = 0; d < 4; ++d )
				{
					const int a = x + dx[d], b = y + dy[d];
					if ( a >= room.x && b >= room.y && a < room.x + s.roomWidth && b < room.y + s.roomHeight ) { continue; }
					if ( out.open(a, b) ) { result.push_back({ a, b, d }); }
				}
			}
		}
		return result;
	}
	Chosen roomAt(const Spot& point) const
	{
		return { "", point.x - s.roomWidth / 2, point.y - (s.roomHeight - 1) / 2 };
	}
	bool fitsRoom(const Chosen& room) const
	{
		for ( int x = room.x; x < room.x + s.roomWidth; ++x )
		{
			for ( int y = room.y; y < room.y + s.roomHeight; ++y )
			{
				if ( !inside(x, y) || depth(x, y) < s.clear ) { return false; }
			}
		}
		for ( const auto& other : out.rooms )
		{
			if ( room.x <= other.x + s.roomWidth && other.x <= room.x + s.roomWidth
				&& room.y <= other.y + s.roomHeight && other.y <= room.y + s.roomHeight ) { return false; }
		}
		return true;
	}
	// One narrow tunnel leads in, with walls on both sides where the door goes.
	bool oneWay(const Chosen& room) const
	{
		const auto ways = into(room);
		if ( ways.size() != 1 ) { return false; }
		const Face& way = ways.front();
		const int sx = dx[way.side], sy = dy[way.side];
		return out.at(way.x, way.y) == Tight && out.at(way.x + sx, way.y + sy) == Tight
			&& solid(way.x + sy, way.y + sx) && solid(way.x - sy, way.y - sx)
			// and a wall beside the tile outside the door, on the next side round, where a lock can hang
			&& solid(way.x + sx + dx[(way.side + 1) % 4], way.y + sy + dy[(way.side + 1) % 4]);
	}

	bool tunnels()
	{
		const int count = s.columns * s.rows;
		// entrances first, so that their points are never left out
		std::vector<int> mouths;
		for ( const auto& choices : s.entrances ) { mouths.push_back(sidePoint(choices[pick(static_cast<int>(choices.size()))])); }
		points.resize(count);
		gone.assign(count, 0);
		const int margin = s.spacing / 2;
		for ( int n = 0; n < count; ++n )
		{
			// Points on the entrance side stay in line, so the face of the maze is even.
			const bool edge = onSide(n);
			// An entrance stands exactly where the kit says, so that the frame can be built round it.
			const bool entrance = std::find(mouths.begin(), mouths.end(), n) != mouths.end();
			const auto wander = [&](bool fixed) { return fixed || entrance ? 0 : pick(3) - 1; };
			points[n] = { margin + s.spacing * column(n) + wander(edge && s.side % 2 == 0),
				margin + s.spacing * row(n) + wander(edge && s.side % 2 == 1) };
			gone[n] = !entrance && chance(s.drop, pick);
		}
		std::vector<Edge> all;
		for ( int n = 0; n < count; ++n )
		{
			if ( gone[n] ) { continue; }
			if ( column(n) < s.columns - 1 && !gone[n + 1] ) { all.push_back({ n, n + 1, false }); }
			if ( row(n) < s.rows - 1 && !gone[n + s.columns] ) { all.push_back({ n, n + s.columns, false }); }
		}
		shuffle(all, pick);
		std::vector<int> set(count);
		std::iota(set.begin(), set.end(), 0);
		const auto root = [&](int n) { while ( set[n] != n ) { n = set[n] = set[set[n]]; } return n; };
		int loops = 0;
		for ( const auto& edge : all )
		{
			const int a = root(edge.a), b = root(edge.b);
			if ( a != b ) { set[a] = b; edges.push_back(edge); }
			else if ( loops < s.loops && chance(22, pick) ) { edges.push_back(edge); ++loops; }
		}
		for ( int n = 0; n < count; ++n )
		{
			if ( !gone[n] && root(n) != root(mouths.front()) ) { return false; }
		}
		for ( size_t n = 0; n + 1 < mouths.size(); ++n )
		{
			if ( !chance(n < s.wide.size() ? s.wide[n] : 0, pick) ) { continue; }
			for ( const int e : route(mouths[n], mouths[n + 1]) ) { edges[e].wide = true; }
		}
		for ( const auto& edge : edges )
		{
			const Spot a = points[edge.a], b = points[edge.b];
			const int wide = edge.wide ? 2 : 1;
			const bool across = edge.b == edge.a + 1;
			if ( across )
			{
				const int m = a.x + 2 + pick(2);
				line(a, { m, a.y }, wide); line({ m, a.y }, { m, b.y }, wide); line({ m, b.y }, b, wide);
			}
			else
			{
				const int m = a.y + 2 + pick(2);
				line(a, { a.x, m }, wide); line({ a.x, m }, { b.x, m }, wide); line({ b.x, m }, b, wide);
			}
			if ( edge.wide && chance(s.tracks, pick) && (across ? a.y == b.y : a.x == b.x) )
			{
				// tracks may stop partway
				const int part = 55 + pick(46);
				out.tracks.push_back({ a, { a.x + (b.x - a.x) * part / 100, a.y + (b.y - a.y) * part / 100 } });
			}
		}
		for ( const int mouth : mouths )
		{
			Spot end = points[mouth];
			(s.side % 2 ? end.y : end.x) = s.side == 0 ? s.width - 1 : s.side == 1 ? s.height - 1 : 0;
			line(points[mouth], end, 2);
			out.mouths.push_back(end);
		}
		return true;
	}

	bool rooms(const std::vector<int>& wanted)
	{
		std::vector<int> degree(points.size(), 0);
		for ( const auto& edge : edges ) { ++degree[edge.a]; ++degree[edge.b]; }
		std::vector<int> leaf;
		for ( int n = 0; n < static_cast<int>(points.size()); ++n )
		{
			if ( !gone[n] && degree[n] == 1 && !onSide(n) ) { leaf.push_back(n); }
		}
		shuffle(leaf, pick);
		// the locked room has the fewest places to go, so it takes its place first
		std::vector<int> order = wanted;
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return s.rooms[a].locked && !s.rooms[b].locked; });
		int locked = -1;
		for ( const int kind : order )
		{
			bool placed = false;
			for ( size_t n = 0; n < leaf.size() && !placed; ++n )
			{
				Chosen room = roomAt(points[leaf[n]]);
				if ( !fitsRoom(room) || (s.rooms[kind].locked && !oneWay(room)) ) { continue; }
				room.role = s.rooms[kind].role;
				for ( int x = room.x; x < room.x + s.roomWidth; ++x )
				{
					for ( int y = room.y; y < room.y + s.roomHeight; ++y ) { tile(x, y) = Chamber; }
				}
				if ( s.rooms[kind].locked ) { locked = static_cast<int>(out.rooms.size()); }
				out.rooms.push_back(room);
				leaf.erase(leaf.begin() + n);
				placed = true;
			}
			if ( !placed ) { return false; }
		}
		// the other ends trail off
		out.trail.assign(out.tiles.size(), 0);
		std::vector<Spot> ends;
		for ( const int n : leaf )
		{
			const auto edge = std::find_if(edges.begin(), edges.end(), [&](const Edge& e) { return e.a == n || e.b == n; });
			const int other = edge->a == n ? edge->b : edge->a;
			const Spot p = points[n], o = points[other];
			const int sx = std::abs(edge->a - edge->b) == 1 ? (p.x > o.x) - (p.x < o.x) : 0;
			const int sy = sx ? 0 : (p.y > o.y) - (p.y < o.y);
			if ( !tunnel(p.x, p.y) || (!sx && !sy) ) { continue; } // a room has covered it
			Spot at = p;
			for ( int step = 1; step <= s.trailOff; ++step )
			{
				const int a = at.x + sx, b = at.y + sy;
				if ( a < 1 || b < 1 || a >= s.width - 1 || b >= s.height - 1 || depth(a, b) < s.clear
					|| out.open(a, b) || out.open(a + sx, b + sy) || out.open(a + sy, b + sx) || out.open(a - sy, b - sx) ) { break; }
				at = { a, b };
				tile(a, b) = Tight;
				out.trail[a + b * s.width] = step;
			}
			ends.push_back(at);
		}
		if ( static_cast<int>(ends.size()) < s.deadEnds ) { return false; }
		return locked < 0 || lock(out.rooms[locked], locked, ends);
	}

	bool lock(const Chosen& room, int index, const std::vector<Spot>& ends)
	{
		if ( !oneWay(room) ) { return false; } // a later room or tail may have opened another way
		const Face way = into(room).front();
		out.door = { way.x, way.y, way.side };
		out.hasDoor = true;
		// with the door shut
		const unsigned char was = tile(way.x, way.y);
		tile(way.x, way.y) = Rock;
		const auto d = out.distances(out.mouths.front().x, out.mouths.front().y);
		tile(way.x, way.y) = was;
		const auto reached = [&](int x, int y) { return d[x + y * s.width] >= 0; };
		if ( reached(room.x + s.roomWidth / 2, room.y + s.roomHeight / 2) ) { return false; }
		std::vector<Spot> keys;
		for ( const auto& end : ends ) { if ( reached(end.x, end.y) ) { keys.push_back(end); } }
		for ( int n = 0; n < static_cast<int>(out.rooms.size()); ++n )
		{
			const Spot middle{ out.rooms[n].x + s.roomWidth / 2, out.rooms[n].y + s.roomHeight / 2 };
			if ( n != index && reached(middle.x, middle.y) ) { keys.push_back(middle); }
		}
		if ( keys.empty() ) { return false; }
		out.key = keys[pick(static_cast<int>(keys.size()))];
		return true;
	}

	std::vector<Spot> taken; // dug walls and nodes, which keep their distance
	bool farFrom(int x, int y, int range) const
	{
		return std::none_of(taken.begin(), taken.end(), [&](const Spot& t) { return std::abs(t.x - x) + std::abs(t.y - y) < range; })
			&& (!out.hasDoor || std::abs(out.door.x - x) + std::abs(out.door.y - y) >= 3);
	}
	bool away(int x, int y) const { return depth(x, y) >= s.clear; }

	void shortcuts()
	{
		struct Cut { Spot from; int side, length; Spot to; };
		std::vector<Cut> cuts;
		for ( int x = 1; x < s.width - 1; ++x )
		{
			for ( int y = 1; y < s.height - 1; ++y )
			{
				if ( !tunnel(x, y) || !away(x, y) ) { continue; }
				for ( int d = 0; d < 2; ++d )
				{
					const int sx = dx[d], sy = dy[d];
					int n = 1;
					while ( n < 7 && solid(x + sx * n, y + sy * n) && solid(x + sx * n + sy, y + sy * n + sx) && solid(x + sx * n - sy, y + sy * n - sx) ) { ++n; }
					--n;
					const Spot to{ x + sx * (n + 1), y + sy * (n + 1) };
					if ( n >= 2 && n <= 5 && tunnel(to.x, to.y) && away(to.x, to.y) ) { cuts.push_back({ { x, y }, d, n, to }); }
				}
			}
		}
		shuffle(cuts, pick);
		const int want = s.shortcutLeast + pick(s.shortcutMost - s.shortcutLeast + 1);
		for ( const auto& cut : cuts )
		{
			if ( out.shortcuts >= want ) { break; }
			const int sx = dx[cut.side], sy = dy[cut.side];
			bool stillSolid = true;
			for ( int n = 1; n <= cut.length; ++n ) { stillSolid = stillSolid && solid(cut.from.x + sx * n, cut.from.y + sy * n); }
			if ( !stillSolid || !farFrom(cut.from.x, cut.from.y, s.apart + 1) || !farFrom(cut.to.x, cut.to.y, s.apart + 1) ) { continue; }
			const int walk = out.distances(cut.from.x, cut.from.y)[cut.to.x + cut.to.y * s.width];
			if ( walk - (cut.length + 1) < s.shortcutSaves ) { continue; }
			for ( int n = 1; n <= cut.length; ++n ) { tile(cut.from.x + sx * n, cut.from.y + sy * n) = Hidden; }
			const Face front{ cut.from.x + sx, cut.from.y + sy, (cut.side + 2) % 4 };
			const Face back{ cut.to.x - sx, cut.to.y - sy, cut.side };
			for ( const Face& face : { front, back } )
			{
				tile(face.x, face.y) = Cracked;
				out.cracks.push_back(face);
				taken.push_back({ face.x, face.y });
			}
			++out.shortcuts;
		}
	}

	void hidden()
	{
		struct Start { int x, y, side, turn; };
		std::vector<Start> starts;
		for ( int x = 1; x < s.width - 1; ++x )
		{
			for ( int y = 1; y < s.height - 1; ++y )
			{
				if ( !tunnel(x, y) ) { continue; }
				for ( int d = 0; d < 4; ++d ) { starts.push_back({ x, y, d, 1 }); starts.push_back({ x, y, d, 3 }); }
			}
		}
		shuffle(starts, pick);
		const int want = s.hiddenLeast + pick(s.hiddenMost - s.hiddenLeast + 1);
		for ( const auto& start : starts )
		{
			if ( out.hidden >= want ) { break; }
			if ( !away(start.x, start.y) || !farFrom(start.x, start.y, s.apart) ) { continue; }
			const int first = 3 + pick(3), second = 2 + pick(3), turned = (start.side + start.turn) % 4;
			std::vector<Spot> path;
			int x = start.x, y = start.y;
			bool fits = true;
			for ( int k = 0; k < first + second && fits; ++k )
			{
				const int d = k < first ? start.side : turned;
				x += dx[d];
				y += dy[d];
				for ( int g = -1; g < 2; ++g )
				{
					for ( int h = -1; h < 2; ++h )
					{
						// the first step touches the tunnel it starts from
						if ( !k && g * dx[start.side] + h * dy[start.side] < 0 ) { continue; }
						fits = fits && solid(x + g, y + h) && away(x + g, y + h);
					}
				}
				path.push_back({ x, y });
			}
			if ( !fits ) { continue; }
			for ( const auto& p : path ) { tile(p.x, p.y) = Hidden; }
			const Face face{ path.front().x, path.front().y, (start.side + 2) % 4 };
			tile(face.x, face.y) = Cracked;
			out.cracks.push_back(face);
			taken.push_back({ face.x, face.y });
			++out.hidden;
		}
	}

	bool nodes(const std::vector<Wanted>& wanted)
	{
		struct Start { int x, y, side; };
		std::vector<Start> starts;
		for ( int x = 1; x < s.width - 1; ++x )
		{
			for ( int y = 1; y < s.height - 1; ++y )
			{
				if ( !tunnel(x, y) ) { continue; }
				for ( int d = 0; d < 4; ++d ) { starts.push_back({ x, y, d }); }
			}
		}
		for ( const auto& want : wanted )
		{
			shuffle(starts, pick);
			int placed = 0;
			for ( const auto& start : starts )
			{
				if ( placed >= want.count ) { break; }
				const int sx = dx[start.side], sy = dy[start.side], x = start.x + sx, y = start.y + sy;
				if ( !away(x, y) || !farFrom(x, y, s.apart) ) { continue; }
				bool fits = true;
				// rock beside and behind it, and a tunnel that runs past
				for ( int g = -1; g < 2 && fits; ++g )
				{
					for ( int h = 0; h < 3 && fits; ++h ) { fits = solid(x + sx * h + sy * g, y + sy * h + sx * g); }
					fits = fits && out.open(start.x + sy * g, start.y + sx * g);
				}
				if ( !fits ) { continue; }
				out.nodes.push_back({ want.node, { x, y, (start.side + 2) % 4 } });
				taken.push_back({ x, y });
				++placed;
			}
			if ( placed < want.count ) { return false; }
		}
		return true;
	}

	bool sound() const
	{
		const auto d = out.distances(out.mouths.front().x, out.mouths.front().y);
		const auto reached = [&](int x, int y) { return d[x + y * s.width] >= 0; };
		for ( const auto& mouth : out.mouths ) { if ( !reached(mouth.x, mouth.y) ) { return false; } }
		for ( const auto& room : out.rooms ) { if ( !reached(room.x + s.roomWidth / 2, room.y + s.roomHeight / 2) ) { return false; } }
		for ( const auto& node : out.nodes )
		{
			if ( !reached(node.face.x + dx[node.face.side], node.face.y + dy[node.face.side]) ) { return false; }
		}
		return true;
	}

	// The fewest turns on any walk between two tiles, or -1 without a way.
	int turns(const Spot& from, const Spot& to) const
	{
		std::vector<int> best(out.tiles.size() * 4, -1);
		std::vector<int> now, next;
		for ( int d = 0; d < 4; ++d ) { now.push_back((from.x + from.y * s.width) * 4 + d); }
		for ( int count = 0; !now.empty(); ++count )
		{
			for ( size_t n = 0; n < now.size(); ++n )
			{
				if ( best[now[n]] >= 0 ) { continue; }
				best[now[n]] = count;
				const int at = now[n] / 4, d = now[n] % 4, x = at % s.width, y = at / s.width;
				if ( x == to.x && y == to.y ) { return count; }
				if ( out.open(x + dx[d], y + dy[d]) ) { now.push_back((x + dx[d] + (y + dy[d]) * s.width) * 4 + d); }
				next.push_back(at * 4 + (d + 1) % 4);
				next.push_back(at * 4 + (d + 3) % 4);
			}
			now.swap(next);
			next.clear();
		}
		return -1;
	}
	// Nobody gets from one entrance to the next by a short or an almost straight tunnel.
	bool detours() const
	{
		for ( size_t n = 0; n + 1 < out.mouths.size() && (s.detourSteps || s.detourTurns); ++n )
		{
			const Spot& a = out.mouths[n];
			const Spot& b = out.mouths[n + 1];
			if ( out.distances(a.x, a.y)[b.x + b.y * s.width] < s.detourSteps || turns(a, b) < s.detourTurns ) { return false; }
		}
		return true;
	}

	bool run(const std::vector<int>& wantedRooms, const std::vector<Wanted>& wantedNodes)
	{
		out = Layout();
		out.width = s.width;
		out.height = s.height;
		out.tiles.assign(s.width * s.height, Rock);
		if ( !tunnels() || !detours() || !rooms(wantedRooms) ) { return false; }
		shortcuts();
		hidden();
		if ( out.shortcuts < s.shortcutLeast || out.hidden < s.hiddenLeast || !nodes(wantedNodes) ) { return false; }
		// a dug wall or a hidden tunnel must not have opened the locked room
		if ( out.hasDoor )
		{
			for ( const auto& room : out.rooms )
			{
				const auto& kind = *std::find_if(s.rooms.begin(), s.rooms.end(), [&](const Room& r) { return r.role == room.role; });
				if ( kind.locked && into(room).size() != 1 ) { return false; }
			}
		}
		return sound();
	}
};
}

std::vector<int> Layout::distances(int x, int y) const
{
	std::vector<int> result(tiles.size(), -1), queue;
	if ( !open(x, y) ) { return result; }
	result[x + y * width] = 0;
	queue.push_back(x + y * width);
	for ( size_t n = 0; n < queue.size(); ++n )
	{
		for ( int d = 0; d < 4; ++d )
		{
			const int a = queue[n] % width + dx[d], b = queue[n] / width + dy[d];
			if ( !open(a, b) || result[a + b * width] >= 0 ) { continue; }
			result[a + b * width] = result[queue[n]] + 1;
			queue.push_back(a + b * width);
		}
	}
	return result;
}

int openSides(const Layout& layout, int x, int y)
{
	int mask = 0;
	for ( int d = 0; d < 4; ++d ) { if ( layout.open(x + dx[d], y + dy[d]) ) { mask |= 1 << d; } }
	return mask;
}

std::string check(const Settings& s)
{
	if ( s.columns * s.spacing > s.width || s.rows * s.spacing > s.height ) { return "the grid must fit the area"; }
	if ( s.entrances.empty() ) { return "entrances is empty"; }
	for ( const auto& choices : s.entrances )
	{
		if ( choices.empty() ) { return "an entrance has no place"; }
		for ( const int n : choices ) { if ( n < 0 || n >= alongSide(s) ) { return "an entrance is outside the grid"; } }
	}
	if ( s.roomWidth >= s.spacing || s.roomHeight >= s.spacing ) { return "rooms must be smaller than the grid spacing"; }
	if ( s.shortcutMost < s.shortcutLeast || s.hiddenMost < s.hiddenLeast ) { return "a most is below its least"; }
	if ( std::count_if(s.rooms.begin(), s.rooms.end(), [](const Room& r) { return r.locked; }) > 1 ) { return "only one room can be locked"; }
	return "";
}

bool plan(const Settings& s, const std::vector<int>& rooms, const std::vector<Wanted>& nodes, const Pick& pick, Layout& result)
{
	for ( int n = 0; n < s.tries; ++n )
	{
		Draw draw{ s, pick, result };
		if ( draw.run(rooms, nodes) ) { result.refused = n; return true; }
	}
	// the same on every computer
	unsigned state = s.fallback;
	const Pick own = [&state](int count)
	{
		state = state * 1664525u + 1013904223u;
		return static_cast<int>((state >> 16) % static_cast<unsigned>(count));
	};
	for ( int n = 0; n < s.tries; ++n )
	{
		Draw draw{ s, own, result };
		if ( draw.run(rooms, nodes) ) { result.refused = s.tries + n; result.fellBack = true; return true; }
	}
	return false;
}
}
}
