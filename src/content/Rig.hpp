#pragma once
class Entity;
class Stat;

// Moves a creature's limbs each tick as the "rig" of its definitions/bodies file describes.
// Runs on the host and on clients.
namespace Overhaul
{
namespace Rigs
{
void run(Entity* body, Stat* stats, double dist, int species);
}
}
