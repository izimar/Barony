#pragma once
#include <cstdint>

class Entity;
class Stat;

// Monsters that are a content variant of a stock species. The host decides which; every peer
// draws them with the variant's models.
namespace Overhaul
{
struct EnemyDefinition;

namespace Enemies
{
// Where the variants' models start in the engine's model list, -1 if there are none.
inline int& firstModel()
{
	static int index = -1;
	return index;
}
// Marks a monster that has not initialized yet, so it becomes this variant.
void assign(Stat& stat, const char* id);
// The host's monster is initializing: roll for a variant and apply it.
void spawned(Entity& monster, Stat& stat);
// The host, every game tick: repeats which monsters are variants.
void update();
void received(uint32_t uid, int number); // a client was told
// The variant an entity UID is on this floor, else null.
const EnemyDefinition* of(uint32_t uid);
}
}
