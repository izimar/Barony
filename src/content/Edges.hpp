#pragma once

#include "../main.hpp"

// Floors can have edges that players step off. The tiles beyond are marked when the level is made:
// tiles with no floor and no wall. Players walk onto them and fall once the middle of the body is
// past the edge. Monsters and followers still treat them as blocked, unless something throws them.
namespace Overhaul {
namespace Edges {
inline bool isDrop(int x, int y)
{
	if ( x < 0 || y < 0 || x >= static_cast<int>(map.width) || y >= static_cast<int>(map.height) ) { return false; }
	// a floor placed there since, by a spell or a falling boulder, can be stood on
	return map.tileHasAttribute(x, y, 0, map_t::TILE_ATTRIBUTE_DROP)
		&& !map.tiles[y * MAPLAYERS + x * MAPLAYERS * map.height];
}

// Whether the middle of something at these map units is past an edge.
inline bool over(double x, double y) { return x >= 0 && y >= 0 && isDrop(static_cast<int>(x / 16), static_cast<int>(y / 16)); }

// Marks every tile of the current level that has neither floor nor wall.
inline void mark()
{
	for ( int x = 0; x < static_cast<int>(map.width); ++x )
	{
		for ( int y = 0; y < static_cast<int>(map.height); ++y )
		{
			const int at = y * MAPLAYERS + x * MAPLAYERS * map.height;
			if ( !map.tiles[at] && !map.tiles[OBSTACLELAYER + at] ) { map.tileAttributes[at] |= map_t::TILE_ATTRIBUTE_DROP; }
		}
	}
}
}
}
