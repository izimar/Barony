#pragma once
class Entity;

// Attaches humanoid limbs as definitions/bodies/*.json describes, which a content package or
// an enemy definition may replace part by part.
namespace Overhaul
{
namespace Bodies
{
// body is the creature or player, species its race, part a LIMB_HUMANOID_ number.
void mount(Entity& body, Entity& limb, int species, int part);
}
}
