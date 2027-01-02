#include "../main.hpp"
#include "../entity.hpp"
#include "../stat.hpp"
#include "../net.hpp"
#include "../player.hpp"
#include "LonelyMountain.hpp"

namespace LonelyMountain {

bool is(const Stat& stats)
{
	return stats.playerRace == RACE_LONELY_MOUNTAIN_DWARF && stats.stat_appearance == 0;
}

int plate(const Stat& stats)
{
	return std::min(plateMax, std::max(0, static_cast<int>(stats.MP)));
}

void fill(Stat& stats)
{
	stats.MP = stats.MAXMP = plateMax;
}

// Written straight to MP, because Entity::setMP refuses this race any gain.
static void setPlate(Entity& entity, Stat& stats, int value)
{
	stats.MP = std::min(plateMax, std::max(0, value));
	const int player = entity.skill[2];
	if ( multiplayer == SERVER && player > 0 && !players[player]->isLocalPlayer() )
	{
		strcpy((char*)net_packet->data, "UPMP");
		SDLNet_Write32(static_cast<Uint32>(stats.MP), &net_packet->data[4]);
		net_packet->address.host = net_clients[player - 1].host;
		net_packet->address.port = net_clients[player - 1].port;
		net_packet->len = 8;
		sendPacketSafe(net_sock, -1, net_packet, player - 1);
	}
}

int hit(Entity& target, int amount, bool blocked)
{
	Stat* stats = target.getStats();
	if ( multiplayer == CLIENT || target.behavior != &actPlayer || !stats || stats->HP <= 0 || !is(*stats) ) { return amount; }
	const int before = plate(*stats);
	const int reduced = amount * reductionPercent / 100;
	// The plate works only if it can pay for the hit in full. A hit it cannot pay for, or with
	// nothing to halve, leaves it as it was.
	const int cost = blocked ? blockedCost : hitCost;
	if ( before < cost || reduced <= 0 ) { return amount; }
	setPlate(target, *stats, before - cost);
	return amount - reduced;
}

void tick(int player, Uint32 elapsed)
{
	Entity* entity = players[player]->entity;
	Stat* stats = ::stats[player];
	if ( !is(*stats) || stats->HP <= 0 ) { return; }
	// Levels and gear never change how much plate there is.
	if ( stats->MAXMP != plateMax )
	{
		stats->MAXMP = plateMax;
		setPlate(*entity, *stats, stats->MP);
		serverUpdatePlayerStats();
	}
	if ( elapsed % regenTicks ) { return; }
	// Sent even when full, so a player who has just joined or reloaded is never left with an old value.
	setPlate(*entity, *stats, plate(*stats) + 1);
}

}
