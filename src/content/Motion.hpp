#pragma once
class Entity;
class Stat;

// Moves and dresses a humanoid's limbs each tick as definitions/bodies/*.json describes.
// Runs on the host and on clients.
namespace Overhaul
{
namespace Motions
{
// What a step hook decides.
enum class Step { WALK, SKIP, STOP };

// What only one species does. Any may be null.
struct Hooks
{
	// Whether the body is past standing, lying down or floating, as when it is breaking down.
	bool (*frozen)(Entity& body) = nullptr;
	// Every tick on every peer, after the stance and before any limb.
	void (*before)(Entity& body, Stat* stats) = nullptr;
	// After a limb is put at the body's position, before it moves.
	void (*placed)(Entity& body, Entity& limb, int part) = nullptr;
	// The same before the right arm and left leg step, after the arm's attack.
	Step (*sideStep)(Entity& body, Entity& limb, int part) = nullptr;
	// Called for each of the two children that are not limbs, before the limbs move.
	void (*root)(Entity& body, Stat* stats, int child) = nullptr;
	// Just before the host applies levitation to the stance just set.
	void (*beforeLift)(Entity& body, Stat* stats) = nullptr;
	// After the body has settled into its stance, on the host.
	void (*stance)(Entity& body, Stat* stats) = nullptr;
	// Replaces the attack motion of the weapon arm. False ends this tick's update.
	bool (*weaponArm)(Entity& body, Stat* stats, Entity& arm) = nullptr;
	// Before a right leg or left arm steps. SKIP leaves the limb where this put it, STOP ends the tick.
	Step (*step)(Entity& body, Entity& limb, int part) = nullptr;
	// After an arm that holds something is bent and dressed, before it is attached.
	void (*bentArm)(Entity& body, Entity& limb, int part) = nullptr;
	// Places the shield instead of the game's usual way. arm is the shield arm.
	void (*shield)(Entity& body, Entity& shield, Entity* arm) = nullptr;
	// The model a client shows before the host has sent one.
	void (*clientModel)(Entity& body, int part) = nullptr;
	// Moves a limb after the humanoid ones, such as a wing.
	void (*extra)(Entity& body, Entity& limb, int part, double dist) = nullptr;
};

// species is the Monster whose pivots, attachment points and motion are used.
void humanoid(Entity* body, Stat* stats, double dist, int species, const Hooks& hooks = Hooks());
}
}
