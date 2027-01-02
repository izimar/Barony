#pragma once

// The Captain's Horn of Gondor: calls two soldiers who fight beside the caster for a short time.
// Numbers are in definitions/abilities/captain/horn_of_gondor.json; how long they stay and what
// the horn costs are "seconds" and "mana" in definitions/spells/horn_of_gondor.json.
class Entity;
class Stat;

namespace Overhaul
{
namespace GondorHorn
{
// The spell's number, -1 when the package has no Horn.
int spell();
// True for a soldier the Horn called. They take no follower's place and leave with the floor.
bool summoned(Stat& stat);
// Ticks until the caster's Horn can be blown again. Every machine knows its own players'.
int recharging(int player);
// The same for either spell that recharges, the Keg or the Horn. -1 for every other spell.
int spellRecharge(int player, int spellID);
// The host: may this caster blow it now? Says why not.
bool ready(Entity& caster);
// The host: the soldiers arrive and the Horn starts recharging. Null if there was no room.
Entity* blow(Entity& caster);
// The host, as a monster finishes initializing: a soldier takes their numbers and kit.
void equip(Entity& monster, Stat& stat);
// The host, every game tick: recharge, and dismiss soldiers whose time is up.
void update();
}
}
