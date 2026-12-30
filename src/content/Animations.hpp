#pragma once
class Entity;

// Plays the attack poses of definitions/animations/humanoid.json, which a content package
// or an enemy definition may replace pose by pose.
namespace Overhaul
{
namespace Animations
{
// One tick of a humanoid's weapon arm. leg is the limb the arm falls back in step with.
void weaponArm(Entity& monster, Entity& arm, const Entity& leg);
}
}
