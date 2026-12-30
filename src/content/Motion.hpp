#pragma once
class Entity;
class Stat;

// Moves and dresses a humanoid's limbs each tick as definitions/bodies/*.json describes.
// Runs on the host and on clients.
namespace Overhaul
{
namespace Motions
{
// What only one species does. Any may be null.
struct Hooks
{
	// Called for each of the two children that are not limbs, before the limbs move.
	void (*root)(Entity& body, Stat* stats, int child) = nullptr;
	// After the body has settled into its stance, on the host.
	void (*stance)(Entity& body, Stat* stats) = nullptr;
	// Replaces the attack motion of the weapon arm. False ends this tick's update.
	bool (*weaponArm)(Entity& body, Stat* stats, Entity& arm) = nullptr;
	// The model a client shows before the host has sent one.
	void (*clientModel)(Entity& body, int part) = nullptr;
};

// species is the Monster whose pivots, attachment points and motion are used.
void humanoid(Entity* body, Stat* stats, double dist, int species, const Hooks& hooks = Hooks());
}
}
