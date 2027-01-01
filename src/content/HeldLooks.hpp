#pragma once

#include "ContentManager.hpp"
#include "ExtraModels.hpp"

// The held look a model number belongs to, else null. game/models/held/<name>.vox with an
// optional <name>.json fit; monster_look handlers choose them by name.
namespace Overhaul
{
inline const HeldLook* heldLook(int model)
{
	if ( model < 0 ) { return nullptr; }
	for ( const auto& look : package().heldLooks )
	{
		if ( ExtraModels::find(look.first) == model ) { return &look.second; }
	}
	return nullptr;
}
}
