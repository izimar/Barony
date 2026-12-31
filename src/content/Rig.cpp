#include "../main.hpp"
#include "../game.hpp"
#include "../net.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../collision.hpp"
#include "../magic/magic.hpp"
#include "../engine/audio/sound.hpp"
#include "Bodies.hpp"
#include "RigData.hpp"
#include "Rig.hpp"
#include <algorithm>

namespace Overhaul
{
namespace Rigs
{
namespace
{
int poseNumber(int name)
{
	// In the order of rigPoseNames.
	static const int numbers[] = { 0, MONSTER_POSE_MELEE_WINDUP1, 1, MONSTER_POSE_MELEE_WINDUP2, 2,
		MONSTER_POSE_MELEE_WINDUP3, 3, MONSTER_POSE_GOLEM_SMASH, MONSTER_POSE_MAGIC_WINDUP2,
		MONSTER_POSE_COCKATRICE_DOUBLEATTACK, 4, 5, 6, MONSTER_POSE_MAGIC_WINDUP1 };
	static_assert(sizeof(numbers) / sizeof(numbers[0]) == sizeof(rigPoseNames) / sizeof(rigPoseNames[0]),
		"one number per pose name");
	return numbers[name];
}

// The two children before the limbs are not limbs.
constexpr int firstLimb = 2;

struct Tick
{
	Entity& body;
	Stat* stats;
	const Rig& rig;
	double dist;
	int species;
	std::vector<Entity*> parts;

	Entity* at(int index) const
	{
		return index >= 0 && index < static_cast<int>(parts.size()) ? parts[index] : nullptr;
	}

	bool holds(const RigCondition& condition, const Entity& limb) const
	{
		const auto within = [&condition](double value) { return value >= condition.low && value <= condition.high; };
		switch ( condition.kind )
		{
			case RigCondition::ALL:
				for ( const auto& other : condition.of ) { if ( !holds(other, limb) ) { return false; } }
				return true;
			case RigCondition::ANY:
				for ( const auto& other : condition.of ) { if ( holds(other, limb) ) { return true; } }
				return false;
			case RigCondition::NOT: return !holds(condition.of[0], limb);
			case RigCondition::AGE_EVERY: return body.ticks % static_cast<Uint32>(condition.low) == 0;
			case RigCondition::DIST_FROM: return dist >= condition.low;
			case RigCondition::ARACHNOPHOBIA: return arachnophobia_filter;
			case RigCondition::HOST: return multiplayer != CLIENT;
			case RigCondition::ASLEEP: return stats && stats->getEffectActive(EFF_ASLEEP);
			case RigCondition::ATTACK:
				for ( int pose : condition.values )
				{
					if ( pose < 0 ? body.monsterAttack > 0 : body.monsterAttack == poseNumber(pose) ) { return true; }
				}
				return false;
			case RigCondition::ATTACK_TIME: return within(body.monsterAttackTime);
			case RigCondition::WINDUP:
				return body.monsterAttackTime >= condition.low * ANIMATE_DURATION_WINDUP / (monsterGlobalAnimationMultiplier / 10.0);
			case RigCondition::BODY_Z: return within(body.z);
			case RigCondition::PITCH:
			{
				const Entity* const other = condition.limb < 0 ? &limb : at(condition.limb);
				if ( !other ) { return false; }
				return condition.strict ? other->pitch > condition.low && other->pitch < condition.high : within(other->pitch);
			}
			case RigCondition::BODY_OVERSHOOT: return body.monsterAnimationLimbOvershoot == static_cast<int>(condition.low);
			case RigCondition::ATTACK_FROM: return body.monsterAttack >= condition.low;
			case RigCondition::AGE: return body.ticks < condition.low;
			case RigCondition::ROLL: return limb.roll >= condition.low && limb.roll <= condition.high;
			case RigCondition::STATE: return body.monsterState == static_cast<int>(condition.low);
			case RigCondition::ON_TICK: return ticks % static_cast<Uint32>(condition.low) == 0;
			case RigCondition::HAS_SPRITE: return limb.sprite == static_cast<int>(condition.low);
			case RigCondition::WEAPON_YAW: return body.monsterWeaponYaw > condition.low;
			case RigCondition::ARMBENT: return body.monsterArmbended != 0;
			case RigCondition::LIFTED: return stats && stats->getEffectActive(EFF_LIFT);
			case RigCondition::DIST: return dist > condition.low;
			case RigCondition::PHASE: return limb.skill[0] == static_cast<int>(condition.low);
			case RigCondition::STAGE: return limb.skill[1] == static_cast<int>(condition.low);
			case RigCondition::OVERSHOOTING: return limb.monsterAnimationLimbOvershoot >= ANIMATE_OVERSHOOT_TO_SETPOINT;
		}
		return false;
	}

	void write(Entity& limb, const RigValue& value, bool add)
	{
		const double v = value.value;
		const auto real = [v, add](double& field) { field = add ? field + v : v; };
		const auto whole = [v, add](Sint32& field) { field = add ? field + static_cast<Sint32>(v) : static_cast<Sint32>(v); };
		switch ( value.channel )
		{
			case RigChannel::PITCH: real(limb.pitch); break;
			case RigChannel::ROLL: real(limb.roll); break;
			case RigChannel::YAW: real(limb.yaw); break;
			case RigChannel::X: real(limb.x); break;
			case RigChannel::Z: real(limb.z); break;
			case RigChannel::PHASE: whole(limb.skill[0]); break;
			case RigChannel::STAGE: whole(limb.skill[1]); break;
			case RigChannel::OVERSHOOT: whole(limb.monsterAnimationLimbOvershoot); break;
			case RigChannel::WEAPON_YAW: real(body.monsterWeaponYaw); break;
			case RigChannel::ARMBENT: whole(body.monsterArmbended); break;
			case RigChannel::ATTACK: whole(body.monsterAttack); break;
			case RigChannel::BODY_OVERSHOOT: whole(body.monsterAnimationLimbOvershoot); break;
			case RigChannel::Z_AT_MOST: limb.z = std::min(limb.z, v); break;
			case RigChannel::FOCAL_X: real(limb.focalx); break;
			case RigChannel::FOCAL_Y: real(limb.focaly); break;
			case RigChannel::FOCAL_Z: real(limb.focalz); break;
			case RigChannel::ATTACK_TIME: whole(body.monsterAttackTime); break;
			case RigChannel::TILT: real(limb.fskill[0]); break;
			case RigChannel::MODEL: whole(limb.sprite); break;
		}
	}

	void footfall(const RigSwing& swing)
	{
		if ( !swing.sound || (swing.soundSpeed > 0.0 && !(dist > swing.soundSpeed)) ) { return; }
		if ( swing.soundEveryTick ) { playSound(swing.sound, swing.volume); }
		else { playSoundEntityLocal(&body, swing.sound, swing.volume); }
	}

	void swing(Entity& limb, const RigSwing& swing)
	{
		const Entity* const lead = at(swing.lead);
		if ( swing.steady || dist > 0.1 )
		{
			const bool back = lead ? !lead->skill[0] : limb.skill[0] != 0;
			const double step = (swing.steady ? 1.0 : dist) * swing.speed * swing.scale;
			limb.pitch += back ? -step : step;
			if ( back ? limb.pitch < -swing.limit : limb.pitch > swing.limit )
			{
				limb.pitch = back ? -swing.limit : swing.limit;
				if ( !lead )
				{
					limb.skill[0] = back ? 0 : 1;
					footfall(swing);
				}
				else
				{
					const bool turning = limb.skill[0] == (back ? 0 : 1);
					if ( swing.soundEveryTick || (swing.mark && turning) ) { footfall(swing); }
					if ( swing.mark && turning ) { limb.skill[0] = back ? 1 : 0; }
				}
			}
		}
		else if ( limb.pitch != 0 )
		{
			// Not moving: settle.
			const double step = (1 / fmax(dist * .1, 10.0)) * swing.scale;
			const bool below = limb.pitch < 0;
			limb.pitch += below ? step : -step;
			if ( below ? limb.pitch > 0 : limb.pitch < 0 ) { limb.pitch = 0; }
		}
	}

	bool animate(Entity& limb, const RigAnimate& animate)
	{
		Entity& moved = animate.body ? body : limb;
		const int axis = animate.channel == RigChannel::ROLL ? ANIMATE_ROLL
			: animate.channel == RigChannel::YAW ? ANIMATE_YAW
			: animate.channel == RigChannel::WEAPON_YAW ? ANIMATE_WEAPON_YAW
			: animate.channel == RigChannel::Z ? ANIMATE_Z : ANIMATE_PITCH;
		if ( animate.overshoot )
		{
			return limbAnimateWithOvershoot(&moved, axis, animate.rate, animate.to, animate.backRate,
				animate.backTo, ANIMATE_DIR_POSITIVE) == ANIMATE_OVERSHOOT_TO_ENDPOINT;
		}
		return limbAnimateToLimit(&moved, axis, animate.rate, animate.to, animate.shake != 0.0, animate.shake) != 0;
	}

	// Turns a head toward a player while the creature is not attacking. False if it may not.
	bool watchPlayer(Entity& limb, double ease, double range)
	{
		const Entity* player = nullptr;
		for ( node_t* node = map.creatures->first; node != nullptr; node = node->next )
		{
			Entity* const creature = static_cast<Entity*>(node->element);
			if ( creature->behavior == &actPlayer && entityDist(&body, creature) < 5000 ) { player = creature; }
		}
		if ( !player || body.monsterAttack ) { return false; }
		const double tangent = atan2(player->y - limb.y, player->x - limb.x);
		const auto wrap = [](double angle)
		{
			while ( angle >= PI ) { angle -= PI * 2; }
			while ( angle < -PI ) { angle += PI * 2; }
			return angle;
		};
		limb.yaw -= wrap(limb.yaw - tangent) / ease;
		const double behind = wrap(body.yaw - tangent);
		if ( behind > range ) { limb.yaw = body.yaw - range; }
		else if ( behind < -range ) { limb.yaw = body.yaw + range; }
		return true;
	}

	bool approach(Entity& limb, const RigStep& step)
	{
		const RigValue& target = step.values[0];
		double& angle = target.channel == RigChannel::PITCH ? limb.pitch : target.channel == RigChannel::ROLL ? limb.roll
			: target.channel == RigChannel::YAW ? limb.yaw : target.channel == RigChannel::TILT ? limb.fskill[0]
			: body.monsterWeaponYaw;
		const double to = step.fromBody ? body.yaw + target.value : target.value;
		angle = step.value[0] > 0 ? std::min<double>(angle + step.value[0], to) : std::max<double>(angle + step.value[0], to);
		return angle == to;
	}

	void apply(Entity& limb, const std::vector<RigStep>& steps)
	{
		for ( const RigStep& step : steps )
		{
			const double* const v = step.value;
			switch ( step.kind )
			{
				case RigStep::IF: apply(limb, holds(step.condition, limb) ? step.then : step.otherwise); break;
				case RigStep::SET:
				case RigStep::ADD:
					for ( const RigValue& value : step.values ) { write(limb, value, step.kind == RigStep::ADD); }
					break;
				case RigStep::MOVE: // forward, to the right, down
					limb.x += v[1] * cos(body.yaw + PI / 2) + v[0] * cos(body.yaw);
					limb.y += v[1] * sin(body.yaw + PI / 2) + v[0] * sin(body.yaw);
					limb.z += v[2];
					break;
				case RigStep::MOVE_BY_PIVOT: // by a limbs.txt offset given as sideways, back, down
				{
					const double right = v[1] * limbs[species][step.number][0];
					const double forward = -limbs[species][step.number][1];
					limb.x += right * cos(body.yaw + PI / 2) + forward * cos(body.yaw);
					limb.y += right * sin(body.yaw + PI / 2) + forward * sin(body.yaw);
					limb.z += v[2] + limbs[species][step.number][2];
					break;
				}
				case RigStep::PIVOT:
					limb.focalx = limbs[species][step.number][0];
					limb.focaly = limbs[species][step.number][1];
					limb.focalz = limbs[species][step.number][2];
					break;
				case RigStep::TWIST: limb.yaw += v[0] * limb.pitch; break;
				case RigStep::SHARE_YAW:
					for ( int index : step.limbs ) { if ( Entity* other = at(index) ) { other->yaw = limb.yaw; } }
					break;
				case RigStep::SWING: swing(limb, step.swing); break;
				case RigStep::ANIMATE: if ( animate(limb, step.animate) ) { apply(limb, step.then); } break;
				case RigStep::FOLLOW:
					if ( const Entity* other = at(step.limbs[0]) )
					{
						limb.pitch = v[0] * other->pitch;
						limb.roll = v[1] * other->roll;
					}
					break;
				case RigStep::MATCH:
					if ( const Entity* other = at(step.limbs[0]) )
					{
						limb.skill[0] = other->skill[0];
						limb.pitch = other->pitch;
					}
					break;
				case RigStep::ATTACK:
					if ( multiplayer != CLIENT )
					{
						const int clock = body.monsterAttackTime;
						body.attack(poseNumber(step.number), step.extra, nullptr);
						if ( step.keepsClock ) { body.monsterAttackTime = clock; }
					}
					break;
				case RigStep::WEAPON_TURN: limb.yaw += v[0] * body.monsterWeaponYaw; break;
				case RigStep::COPY_PITCH:
					if ( const Entity* other = at(step.limbs[0]) ) { limb.pitch = other->pitch; }
					break;
				case RigStep::LIFT_Z: limb.creatureHandleLiftZ(); break;
				case RigStep::SETTLE_HOVER: // drops the floating height at once
					if ( std::abs(limb.creatureHoverZ) > 0.01 )
					{
						limb.z = v[0];
						limb.creatureHoverZ = 0.0;
					}
					break;
				case RigStep::STUN:
					if ( multiplayer != CLIENT && stats )
					{
						stats->setEffectActive(EFF_STUNNED, 1);
						stats->EFFECTS_TIMERS[EFF_STUNNED] = step.number;
					}
					break;
				case RigStep::CYCLE: // advances the limb's own cycle
					limb.fskill[1] += v[0];
					if ( limb.fskill[1] >= PI * 2 ) { limb.fskill[1] -= PI * 2; }
					break;
				case RigStep::FLAP: // turns out and back with that cycle, to the side of the sign
				{
					const double turn = cos(limb.fskill[1]) * fabs(v[0]) + fabs(v[0]);
					limb.yaw += v[0] < 0 ? -turn : turn;
					break;
				}
				case RigStep::BODY_FRAMES: body.sprite = body.sprite == step.number ? step.extra : step.number; break;
				case RigStep::FACE_BODY: limb.yaw = body.yaw; break;
				case RigStep::APPROACH: if ( approach(limb, step) ) { apply(limb, step.then); } break;
				case RigStep::WATCH_PLAYER: if ( !watchPlayer(limb, v[0], v[1]) ) { apply(limb, step.otherwise); } break;
				case RigStep::DO: apply(limb, rig.groups[step.number].second); break;
				case RigStep::PLAY_SOUND:
				{
					const int sound = step.number ? step.number : body.skill[11]; // MONSTER_SPOTSND
					if ( step.everywhere ) { playSound(sound, step.extra); }
					else { playSoundEntityLocal(&body, sound, step.extra); }
					break;
				}
				case RigStep::PARTICLES: createParticleDot(&body); break;
				case RigStep::PARALYZE:
					if ( multiplayer != CLIENT && stats )
					{
						stats->setEffectActive(EFF_PARALYZED, 1);
						stats->EFFECTS_TIMERS[EFF_PARALYZED] = step.number;
					}
					break;
				case RigStep::UNPARALYZE:
					if ( multiplayer != CLIENT && stats && stats->getEffectActive(EFF_PARALYZED) )
					{
						stats->clearEffect(EFF_PARALYZED);
						stats->EFFECTS_TIMERS[EFF_PARALYZED] = 0;
					}
					break;
				case RigStep::TICK: ++body.monsterAttackTime; break;
				case RigStep::BOB: // rises to the top and falls back; skill[4] is which way
					limb.fskill[2] += limb.skill[4] ? -v[0] : v[0];
					if ( limb.skill[4] ? limb.fskill[2] <= 0 : limb.fskill[2] >= v[1] )
					{
						limb.fskill[2] = limb.skill[4] ? 0 : v[1];
						limb.skill[4] = !limb.skill[4];
					}
					break;
				case RigStep::ADD_BOB: limb.z += limb.fskill[2]; break;
				case RigStep::ATTACH:
					if ( const Entity* other = at(step.limbs[0]) )
					{
						limb.x = other->x;
						limb.y = other->y;
						limb.z = other->z;
						limb.yaw = other->yaw;
						limb.pitch = other->pitch;
					}
					break;
				case RigStep::TILT_BY_LIFT:
					if ( const Entity* other = at(step.limbs[0]) ) { limb.pitch += v[0] * (other->z - body.z); }
					break;
				case RigStep::KEEP_Z: limb.new_z = limb.z; break; // where the body is drawn from
				case RigStep::PITCH_BODY: body.pitch = limb.fskill[0]; break;
				case RigStep::ROLL_WITH_BODY: limb.roll = body.roll; break;
			}
		}
	}
};

void hide(Entity* my, int count, bool hidden)
{
	my->flags[INVISIBLE] = hidden;
	my->flags[BLOCKSIGHT] = !hidden;
	int bodypart = 0;
	for ( node_t* node = my->children.first; node != nullptr; node = node->next, ++bodypart )
	{
		if ( bodypart < firstLimb ) { continue; }
		if ( bodypart >= firstLimb + count ) { break; }
		Entity* const limb = static_cast<Entity*>(node->element);
		if ( limb->flags[INVISIBLE] != hidden )
		{
			limb->flags[INVISIBLE] = hidden;
			serverUpdateEntityBodypart(my, bodypart);
			if ( !hidden ) { serverUpdateEntityFlag(my, INVISIBLE); }
		}
	}
}
}

// Resends a limb to clients when its model or visibility changed, and every ten seconds.
void sync(Entity& body, Entity& limb, int bodypart)
{
	if ( multiplayer != SERVER || limb.ticks < *cvar_entity_bodypart_sync_tick ) { return; }
	bool update = false;
	if ( limb.skill[10] != limb.sprite )
	{
		limb.skill[10] = limb.sprite;
		update = true;
	}
	if ( limb.skill[11] != limb.flags[INVISIBLE] )
	{
		limb.skill[11] = limb.flags[INVISIBLE];
		update = true;
	}
	if ( limb.getUID() % (TICKS_PER_SECOND * 10) == ticks % (TICKS_PER_SECOND * 10) ) { update = true; }
	if ( update ) { serverUpdateEntityBodypart(&body, bodypart); }
}

void run(Entity* my, Stat* stats, double dist, int species)
{
	const Rig* const rig = Bodies::rig(species);
	if ( !rig ) { return; }

	if ( rig->parts.empty() )
	{
		Tick{ *my, stats, *rig, dist, species, {} }.apply(*my, rig->body);
		return;
	}

	if ( multiplayer != CLIENT )
	{
		if ( !stats ) { return; }
		hide(my, rig->hidden, stats->getEffectActive(EFF_INVISIBLE));
		if ( rig->hasAsleepPitch ) { my->pitch = stats->getEffectActive(EFF_ASLEEP) ? rig->asleepPitch : 0; }
		if ( rig->hasMinZ )
		{
			if ( my->z <= rig->minZ )
			{
				my->z = rig->minZ;
				my->creatureHandleLiftZ();
			}
		}
		else if ( rig->hasStandZ )
		{
			my->z = rig->hasAsleepZ && stats->getEffectActive(EFF_ASLEEP) ? rig->asleepZ : rig->standZ;
			my->creatureHandleLiftZ();
		}
		if ( rig->flies )
		{
			stats->setEffectActive(EFF_LEVITATING, 1);
			stats->EFFECTS_TIMERS[EFF_LEVITATING] = 0;
		}
	}

	// Some bodies are posed from a little behind where they stand.
	if ( rig->shift != 0.0 )
	{
		my->x += rig->shift * cos(my->yaw);
		my->y += rig->shift * sin(my->yaw);
	}

	Tick tick{ *my, stats, *rig, dist, species, {} };
	int bodypart = 0;
	for ( node_t* node = my->children.first; node != nullptr; node = node->next, ++bodypart )
	{
		if ( bodypart >= firstLimb ) { tick.parts.push_back(static_cast<Entity*>(node->element)); }
	}
	bodypart = 0;
	for ( node_t* node = my->children.first; node != nullptr; node = node->next, ++bodypart )
	{
		if ( bodypart == firstLimb - 1 ) { tick.apply(*my, rig->body); }
		if ( bodypart < firstLimb ) { continue; }
		Entity* const limb = static_cast<Entity*>(node->element);
		limb->x = my->x;
		limb->y = my->y;
		limb->z = my->z;
		const size_t index = bodypart - firstLimb;
		if ( index >= rig->parts.size() || !rig->parts[index].keepsYaw ) { limb->yaw = my->yaw; }
		if ( index < rig->parts.size() ) { tick.apply(*limb, rig->parts[index].steps); }
		if ( rig->syncLimbs ) { sync(*my, *limb, bodypart); }
	}

	if ( rig->noClock ) {}
	else if ( rig->clockRuns ? my->monsterAttack != 0
		: my->monsterAttack > 0 && my->monsterAttack <= MONSTER_POSE_MAGIC_CAST3 )
	{
		my->monsterAttackTime++;
	}
	else if ( my->monsterAttack == 0 )
	{
		my->monsterAttackTime = 0;
	}

	if ( rig->shift != 0.0 )
	{
		my->x -= rig->shift * cos(my->yaw);
		my->y -= rig->shift * sin(my->yaw);
	}
}
}
}
