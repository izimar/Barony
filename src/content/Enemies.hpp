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
// The host's monster is about to initialize: a variant that "replaces" its species may take its place.
void replace(Entity& monster, Stat& stat);
// The host's monster is initializing: roll for a variant and apply it.
void spawned(Entity& monster, Stat& stat);
// The host, every game tick: repeats which monsters are variants.
void update();
// The host, once a new monster's gear is rolled: its "body_look" attribute picks its models.
void dressed(Entity& monster, Stat& stat);
// The number of a variant's look an entity UID has, -1 for the variant's own models.
int look(uint32_t uid);
void received(uint32_t uid, int number, int look); // a client was told
// The compendium draws a named monster from parts that belong to no entity. While preview() names
// it, parts with this parent look like the variant that always takes its place.
constexpr uint32_t previewUid = 0xFFFFFFF0;
void preview(const char* special); // null for none
// The variant an entity UID is on this floor, else null.
const EnemyDefinition* of(uint32_t uid);
// The variant a monster's stats belong to, else null. Host only: clients have no monster stats.
const EnemyDefinition* of(const Stat& stat);
// Adds a dying variant's "loot" to what it carries.
void dropLoot(const EnemyDefinition& enemy, Stat& stat);
// The sound a monster plays in place of a stock one; the same number when it has none.
int sound(uint32_t uid, int stock);
// While one is alive, monster sounds are for this moment ("death", "idle", "wake").
struct SoundCue
{
	explicit SoundCue(const char* moment);
	~SoundCue();
	SoundCue(const SoundCue&) = delete;
	const char* previous;
};
// Gravestone sleepers. A resting monster stays put until a player comes close, clicks it or hurts it.
bool hasGraveVariant(const char* special);
// The host puts the matching variant to sleep in a gravestone's place.
// Returns the sleeper's UID, or 0 if none was placed.
uint32_t buryResting(Entity& grave, bool enslaved);
bool resting(const Entity& monster);
void wake(Entity& monster, Entity* by);
// The host, while resting: players close by may wake it.
void listen(Entity& monster);
}
}
