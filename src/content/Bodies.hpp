#pragma once
class Entity;
class Stat;

// Attaches humanoid limbs as definitions/bodies/*.json describes, which a content package or
// an enemy definition may replace part by part.
namespace Overhaul
{
struct Motion;
struct Rig;
struct Headgear;
struct HeldAdjust;

namespace Bodies
{
// Gives a creature its limbs as the species' body describes. variant picks among a species'
// numbered looks, 0 being the usual one.
void create(Entity& body, Stat* stats, int species, void (*behavior)(Entity*), int variant = 0);
// How the species' limbs move, or null.
const Motion* motion(int species);
// The same for creatures not dressed like humanoids, or null.
const Rig* rig(int species);
// Where hats sit on the species' head, or null.
const Headgear* headgear(int species);
// How the species holds things, or null if nothing says for this case.
const HeldAdjust* held(int species, const char* name);
// The body record's "models" entry of this name for this head model, 0 without one.
int model(int species, const char* name, int head);
// body is the creature or player, species its race, part a LIMB_HUMANOID_ number.
void mount(Entity& body, Entity& limb, int species, int part);
}
}
