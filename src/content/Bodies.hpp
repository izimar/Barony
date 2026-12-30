#pragma once
class Entity;
class Stat;

// Attaches humanoid limbs as definitions/bodies/*.json describes, which a content package or
// an enemy definition may replace part by part.
namespace Overhaul
{
struct Motion;
struct Rig;

namespace Bodies
{
// Gives a creature its limbs as the species' body describes.
void create(Entity& body, Stat* stats, int species, void (*behavior)(Entity*));
// How the species' limbs move, or null.
const Motion* motion(int species);
// The same for creatures not dressed like humanoids, or null.
const Rig* rig(int species);
// body is the creature or player, species its race, part a LIMB_HUMANOID_ number.
void mount(Entity& body, Entity& limb, int species, int part);
}
}
