#include "../main.hpp"
#include "../game.hpp"
#include "../stat.hpp"
#include "../entity.hpp"
#include "../monster.hpp"
#include "../items.hpp"
#include "../net.hpp"
#include "../mod_tools.hpp"
#include "Bodies.hpp"
#include "GameScripts.hpp"
#include "HeldLooks.hpp"
#include "Scripts.hpp"
#include "MotionData.hpp"
#include "Motion.hpp"
#include <algorithm>

namespace Overhaul
{
namespace Motions
{
namespace
{
// The limb's own model on this creature, 0 if it has none.
int ownModel(const LimbModel& model, const Entity& body, const Stat* stats)
{
	if ( !model.appearance.empty() )
	{
		if ( !stats ) { return 0; }
		size_t group = stats->stat_appearance / 6;
		if ( group >= model.appearance.size() ) { group = 0; }
		return stats->sex == MALE ? model.appearance[group].first : model.appearance[group].second;
	}
	if ( !model.byTrait.empty() && stats )
	{
		const std::string value = stats->getAttribute(model.trait);
		for ( const auto& trait : model.byTrait )
		{
			if ( value.find(trait.first) != std::string::npos ) { return trait.second; }
		}
	}
	for ( const auto& head : model.byHead )
	{
		if ( head.first == body.sprite ) { return head.second; }
	}
	return model.number;
}

// A torso showing something other than the body's own.
bool armored(const MotionPart& part, int sprite)
{
	return sprite != part.model.number && std::none_of(part.model.byHead.begin(), part.model.byHead.end(),
		[sprite](const std::pair<int, int>& head) { return head.second == sprite; });
}

bool has(const LimbModel& model) { return model.number || !model.appearance.empty(); }

bool shortItems(const Motion& motion, const Entity& my)
{
	return motion.shortItems
		|| std::find(motion.shortItemHeads.begin(), motion.shortItemHeads.end(), my.sprite) != motion.shortItemHeads.end();
}

bool isDefault(const MotionPart& part, int sprite)
{
	return std::find(part.clientDefaults.begin(), part.clientDefaults.end(), sprite) != part.clientDefaults.end();
}

// Sends the limb's look to clients when it changes, and now and then regardless.
void sync(Entity* my, Entity* limb, int bodypart, bool visibility)
{
	if ( multiplayer != SERVER || limb->ticks < *cvar_entity_bodypart_sync_tick )
	{
		return;
	}
	bool update = false;
	if ( limb->skill[10] != limb->sprite )
	{
		limb->skill[10] = limb->sprite;
		update = true;
	}
	if ( visibility && limb->skill[11] != limb->flags[INVISIBLE] )
	{
		limb->skill[11] = limb->flags[INVISIBLE];
		update = true;
	}
	if ( limb->getUID() % (TICKS_PER_SECOND * 10) == ticks % (TICKS_PER_SECOND * 10) )
	{
		update = true;
	}
	if ( update )
	{
		serverUpdateEntityBodypart(my, bodypart);
	}
}

void keepHostModel(Entity* my, Entity* limb, const MotionPart& part, int bodypart, const Stat* stats, const Hooks& hooks)
{
	if ( multiplayer != CLIENT ) { return; }
	if ( limb->skill[7] == 0 && !isDefault(part, limb->sprite) )
	{
		limb->skill[7] = limb->sprite;
	}
	if ( limb->skill[7] != 0 )
	{
		limb->sprite = limb->skill[7];
	}
	else if ( hooks.clientModel )
	{
		hooks.clientModel(*my, bodypart);
	}
	else if ( !part.clientDefaults.empty() )
	{
		limb->sprite = ownModel(part.model, *my, stats);
	}
}

void pivot(Entity* limb, int species, int index, const double* add = nullptr)
{
	limb->focalx = limbs[species][index][0];
	limb->focaly = limbs[species][index][1];
	limb->focalz = limbs[species][index][2];
	if ( add )
	{
		limb->focalx += add[0];
		limb->focaly += add[1];
		limb->focalz += add[2];
	}
}

void attach(Entity* my, Entity* limb, int species, int part, const Motion& motion)
{
	if ( motion.miscOffsets )
	{
		my->setHumanoidLimbOffset(limb, static_cast<Monster>(species), part);
	}
	else
	{
		Bodies::mount(*my, *limb, species, part);
	}
}

// Slots, as numbered in Scripting::slotNames.
enum Slot { WEAPON_SLOT, OFFHAND_SLOT, MASK_SLOT, HELMET_SLOT, GLOVES_SLOT, BOOTS_SLOT, BREASTPLATE_SLOT, CLOAK_SLOT };

// The item to draw in a slot: none when a monster_look handler hides it. Host only.
Item* worn(Entity* my, Stat* stats, int slot, Item* item)
{
	if ( !item || my->behavior != &actMonster ) { return item; }
	return GameScripts::monsterLook(*my, *stats, slot, *item) == GameScripts::lookHidden ? nullptr : item;
}

// A held limb showing its item, or the model a monster_look handler chose for it.
void showHeld(Entity* my, Stat* stats, Entity* limb, int slot, Item* item)
{
	const int look = my->behavior == &actMonster
		? GameScripts::monsterLook(*my, *stats, slot, *item) : GameScripts::lookDefault;
	limb->sprite = look >= 0 ? look : itemModel(item);
	if ( look == GameScripts::lookHidden ) { limb->flags[INVISIBLE] = true; }
}

// A held look that is part of the arm moves exactly as the arm does.
void followArm(const Entity* arm, Entity* held)
{
	if ( !arm ) { return; }
	const HeldLook* const look = heldLook(held->sprite);
	if ( !look || !look->followArm ) { return; }
	held->x = arm->x;
	held->y = arm->y;
	held->z = arm->z;
	held->yaw = arm->yaw;
	held->pitch = arm->pitch;
	held->roll = arm->roll;
	held->focalx = arm->focalx;
	held->focaly = arm->focaly;
	held->focalz = arm->focalz;
	held->scalex = held->scaley = held->scalez = 1.0;
}

void arm(Entity* my, Stat* stats, Entity* limb, int species, const MotionPart& part, int bodypart,
	const Hooks& hooks)
{
	const bool right = bodypart == LIMB_HUMANOID_RIGHTARM;
	if ( part.wears )
	{
		if ( multiplayer != CLIENT )
		{
			if ( worn(my, stats, GLOVES_SLOT, stats->gloves) == nullptr )
			{
				limb->sprite = ownModel(part.model, *my, stats);
			}
			else
			{
				setGloveSprite(stats, limb, right ? SPRITE_GLOVE_RIGHT_OFFSET : SPRITE_GLOVE_LEFT_OFFSET);
			}
			sync(my, limb, bodypart, false);
		}
		keepHostModel(my, limb, part, bodypart, stats, hooks);
	}
	// The arm bends to hold what is in its hand.
	node_t* heldNode = list_Node(&my->children, right ? LIMB_HUMANOID_WEAPON : LIMB_HUMANOID_SHIELD);
	if ( !heldNode ) { return; }
	const Entity* held = static_cast<Entity*>(heldNode->element);
	bool straight = held->flags[INVISIBLE];
	if ( part.relax == Relax::WAITING ) { straight = straight && my->monsterState == MONSTER_STATE_WAIT; }
	else if ( part.relax == Relax::NOT_ATTACKING ) { straight = straight && my->monsterState != MONSTER_STATE_ATTACK; }
	else if ( part.relax == Relax::NO_ATTACK ) { straight = straight && my->monsterAttack == 0; }
	if ( right && my->monsterArmbended ) { straight = true; }

	pivot(limb, species, right ? 4 : 5, !straight ? part.bend
		: part.hasRelaxedBare && isDefault(part, limb->sprite) ? part.relaxedBare : part.relaxed);
	if ( straight )
	{
		if ( !part.wears && has(part.model) ) { limb->sprite = ownModel(part.model, *my, stats); }
		if ( part.hasRoll && (!part.rollOnlyIdle || my->monsterAttack == 0) ) { limb->roll = part.roll; }
	}
	else
	{
		if ( !part.wears )
		{
			if ( has(part.bent) ) { limb->sprite = ownModel(part.bent, *my, stats); }
		}
		else if ( part.bentAdds && isDefault(part, limb->sprite) )
		{
			limb->sprite += part.bentAdds;
		}
		else if ( has(part.bent) && isDefault(part, limb->sprite) )
		{
			limb->sprite = ownModel(part.bent, *my, stats);
		}
		else
		{
			limb->sprite += 2;
		}
		if ( hooks.bentArm ) { hooks.bentArm(*my, *limb, bodypart); }
	}
}
}

void humanoid(Entity* my, Stat* myStats, double dist, int species, const Hooks& hooks)
{
	const Motion* const motion = Bodies::motion(species);
	if ( !motion ) { return; }

	node_t* node;
	Entity* entity = nullptr;
	Entity* weaponarm = nullptr;
	int bodypart;
	bool wearingring = false;

	if ( motion->bodyPivot )
	{
		pivot(my, species, 0, motion->bodyPivotAdd);
		for ( const auto& head : motion->bodyPivotByHead )
		{
			if ( head.first != my->sprite ) { continue; }
			my->focalx += head.second[0];
			my->focaly += head.second[1];
			my->focalz += head.second[2];
		}
	}

	// set invisibility //TODO: isInvisible()?
	if ( multiplayer != CLIENT )
	{
		if ( (myStats->ring != nullptr && myStats->ring->type == RING_INVISIBILITY)
			|| (myStats->cloak != nullptr && myStats->cloak->type == CLOAK_INVISIBILITY) )
		{
			wearingring = true;
		}
		const bool hidden = myStats->getEffectActive(EFF_INVISIBLE) || (motion->ringHidesBody && wearingring);
		my->flags[INVISIBLE] = hidden;
		my->flags[BLOCKSIGHT] = !hidden;
		for ( bodypart = 0, node = my->children.first; node != nullptr; node = node->next, ++bodypart )
		{
			if ( bodypart < LIMB_HUMANOID_TORSO ) { continue; }
			if ( bodypart >= LIMB_HUMANOID_WEAPON ) { break; }
			entity = static_cast<Entity*>(node->element);
			if ( entity->flags[INVISIBLE] != hidden )
			{
				entity->flags[INVISIBLE] = hidden;
				serverUpdateEntityBodypart(my, bodypart);
				if ( !hidden ) { serverUpdateEntityFlag(my, INVISIBLE); }
			}
		}

		// sleeping
		const auto frozen = [&hooks, my] { return hooks.frozen && hooks.frozen(*my); };
		if ( !frozen() )
		{
			if ( myStats->getEffectActive(EFF_ASLEEP) )
			{
				my->z = motion->sleepZ;
				for ( const auto& head : motion->sleepZByHead )
				{
					if ( head.first == my->sprite ) { my->z = head.second; }
				}
				if ( motion->tiltsAsleep ) { my->pitch = motion->sleepPitch; }
			}
			else
			{
				my->z = motion->standZ;
				for ( const auto& head : motion->standZByHead )
				{
					if ( head.first == my->sprite ) { my->z = head.second; }
				}
				if ( motion->level == Motion::LEVEL_ALWAYS || (motion->level == Motion::LEVEL_IDLE && my->monsterAttack == 0) )
				{
					my->pitch = 0;
				}
			}
			if ( motion->levitate != 0.0 && isLevitating(myStats) )
			{
				my->z -= motion->levitate; // floating
			}
			if ( hooks.beforeLift ) { hooks.beforeLift(*my, myStats); }
		}
		if ( !frozen() ) { my->creatureHandleLiftZ(); }
		if ( hooks.stance ) { hooks.stance(*my, myStats); }
	}

	Entity* shieldarm = nullptr;
	Entity* helmet = nullptr;
	Entity* torso = nullptr;
	if ( hooks.before ) { hooks.before(*my, myStats); }

	//Move bodyparts
	for ( bodypart = 0, node = my->children.first; node != nullptr; node = node->next, bodypart++ )
	{
		if ( bodypart < LIMB_HUMANOID_TORSO )
		{
			if ( hooks.root ) { hooks.root(*my, myStats, bodypart); }
			continue;
		}
		entity = static_cast<Entity*>(node->element);
		entity->x = my->x;
		entity->y = my->y;
		entity->z = my->z;
		if ( bodypart <= LIMB_HUMANOID_CLOAK ) { entity->z += motion->limbZ; }
		if ( hooks.placed ) { hooks.placed(*my, *entity, bodypart); }
		// don't let the creature's yaw move the casting arm
		if ( !((my->monsterAttack == MONSTER_POSE_MAGIC_WINDUP1
				|| (motion->steadySpecial && my->monsterAttack == MONSTER_POSE_SPECIAL_WINDUP1))
			&& bodypart == LIMB_HUMANOID_RIGHTARM) )
		{
			entity->yaw = my->yaw;
		}

		if ( bodypart == LIMB_HUMANOID_RIGHTLEG || bodypart == LIMB_HUMANOID_LEFTARM )
		{
			const Step step = hooks.step ? hooks.step(*my, *entity, bodypart) : Step::WALK;
			if ( step == Step::STOP ) { return; }
			if ( step == Step::WALK )
			{
				my->humanoidAnimateWalk(entity, node, bodypart, motion->walkSpeed, dist, motion->footstep);
			}
		}
		else if ( bodypart == LIMB_HUMANOID_LEFTLEG || bodypart == LIMB_HUMANOID_RIGHTARM || bodypart == LIMB_HUMANOID_CLOAK )
		{
			if ( bodypart == LIMB_HUMANOID_RIGHTARM )
			{
				weaponarm = entity;
				if ( my->monsterAttack > 0 )
				{
					if ( !hooks.weaponArm ) { my->handleWeaponArmAttack(entity); }
					else if ( !hooks.weaponArm(*my, myStats, *entity) ) { return; }
				}
			}
			else if ( bodypart == LIMB_HUMANOID_CLOAK && motion->cloakSway )
			{
				entity->pitch = entity->fskill[0];
			}

			const bool placed = (bodypart == LIMB_HUMANOID_RIGHTARM || bodypart == LIMB_HUMANOID_LEFTLEG)
				&& hooks.sideStep && hooks.sideStep(*my, *entity, bodypart) == Step::SKIP;
			if ( !placed )
			{
				my->humanoidAnimateWalk(entity, node, bodypart, motion->walkSpeed, dist, motion->footstep);
			}

			if ( bodypart == LIMB_HUMANOID_CLOAK )
			{
				entity->fskill[0] = entity->pitch;
				entity->roll = my->roll - fabs(entity->pitch) / 2;
				entity->pitch = 0;
			}
		}
		switch ( bodypart )
		{
			case LIMB_HUMANOID_TORSO:
			{
				const MotionPart& part = motion->torso;
				torso = entity;
				if ( motion->resetsTorso )
				{
					entity->scalex = 1.0;
					entity->scaley = 1.0;
					entity->scalez = 1.0;
					pivot(entity, species, 1);
				}
				if ( has(part.model) && part.everywhere )
				{
					entity->sprite = ownModel(part.model, *my, myStats);
				}
				else if ( has(part.model) )
				{
					if ( multiplayer != CLIENT )
					{
						if ( !part.wears || !worn(my, myStats, BREASTPLATE_SLOT, myStats->breastplate)
							|| !itemModel(myStats->breastplate, shortItems(*motion, *my), my) )
						{
							entity->sprite = ownModel(part.model, *my, myStats);
						}
						else
						{
							entity->sprite = itemModel(myStats->breastplate, shortItems(*motion, *my), my);
						}
						sync(my, entity, bodypart, false);
					}
					if ( !part.clientDefaults.empty() ) { keepHostModel(my, entity, part, bodypart, myStats, hooks); }
				}
				if ( part.armoredWidth > 0.0 )
				{
					// A client only has the model to go by.
					const bool wide = multiplayer != CLIENT
						? worn(my, myStats, BREASTPLATE_SLOT, myStats->breastplate) && itemModel(myStats->breastplate, shortItems(*motion, *my), my)
						: armored(part, entity->sprite);
					if ( wide )
					{
						entity->scalex = part.armoredWidth;
						entity->scaley = part.armoredWidth;
					}
				}
				if ( part.armoredDepth > 0.0 )
				{
					const bool wide = multiplayer != CLIENT
						? worn(my, myStats, BREASTPLATE_SLOT, myStats->breastplate) && itemModel(myStats->breastplate, shortItems(*motion, *my), my)
						: armored(part, entity->sprite);
					if ( wide ) { entity->scaley = part.armoredDepth; }
				}
				attach(my, entity, species, LIMB_HUMANOID_TORSO, *motion);
				if ( part.scale > 0.0 )
				{
					entity->scalex = part.scale;
					entity->scaley = part.scale;
					entity->scalez = part.scale;
				}
				break;
			}
			case LIMB_HUMANOID_RIGHTLEG:
			case LIMB_HUMANOID_LEFTLEG:
			{
				const bool right = bodypart == LIMB_HUMANOID_RIGHTLEG;
				const MotionPart& part = right ? motion->rightLeg : motion->leftLeg;
				if ( motion->legPivots ) { pivot(entity, species, right ? 2 : 3); }
				if ( has(part.model) && part.everywhere )
				{
					entity->sprite = ownModel(part.model, *my, myStats);
				}
				else if ( has(part.model) )
				{
					if ( multiplayer != CLIENT )
					{
						if ( !part.wears || !worn(my, myStats, BOOTS_SLOT, myStats->shoes) )
						{
							entity->sprite = ownModel(part.model, *my, myStats);
						}
						else
						{
							my->setBootSprite(entity, right ? SPRITE_BOOT_RIGHT_OFFSET : SPRITE_BOOT_LEFT_OFFSET);
						}
						sync(my, entity, bodypart, false);
					}
					if ( !part.clientDefaults.empty() ) { keepHostModel(my, entity, part, bodypart, myStats, hooks); }
				}
				attach(my, entity, species, bodypart, *motion);
				break;
			}
			case LIMB_HUMANOID_RIGHTARM:
				arm(my, myStats, entity, species, motion->rightArm, bodypart, hooks);
				attach(my, entity, species, bodypart, *motion);
				entity->yaw += MONSTER_WEAPONYAW;
				break;
			case LIMB_HUMANOID_LEFTARM:
				shieldarm = entity;
				arm(my, myStats, entity, species, motion->leftArm, bodypart, hooks);
				attach(my, entity, species, bodypart, *motion);
				if ( motion->shieldRaise )
				{
					MONSTER_SHIELDYAW = my->monsterDefend && my->monsterAttack == 0 ? PI / 5 : 0;
					entity->yaw += MONSTER_SHIELDYAW;
				}
				break;
			case LIMB_HUMANOID_WEAPON:
				if ( multiplayer != CLIENT )
				{
					if ( myStats->weapon == nullptr || myStats->getEffectActive(EFF_INVISIBLE) || wearingring ) //TODO: isInvisible()?
					{
						entity->flags[INVISIBLE] = true;
					}
					else
					{
						entity->flags[INVISIBLE] = itemCategory(myStats->weapon) == SPELLBOOK;
						showHeld(my, myStats, entity, WEAPON_SLOT, myStats->weapon);
					}
					sync(my, entity, bodypart, true);
				}
				else if ( entity->sprite <= 0 )
				{
					entity->flags[INVISIBLE] = true;
				}
				if ( weaponarm != nullptr )
				{
					my->handleHumanoidWeaponLimb(entity, weaponarm);
				}
				break;
			case LIMB_HUMANOID_SHIELD:
				if ( multiplayer != CLIENT )
				{
					if ( myStats->shield == nullptr )
					{
						entity->flags[INVISIBLE] = true;
						entity->sprite = 0;
					}
					else
					{
						entity->flags[INVISIBLE] = false;
						showHeld(my, myStats, entity, OFFHAND_SLOT, myStats->shield);
						if ( motion->quiverModel && itemTypeIsQuiver(myStats->shield->type) )
						{
							if ( motion->quiverByHead ) { entity->handleQuiverThirdPersonModel(*myStats, my->sprite); }
							else { entity->handleQuiverThirdPersonModel(*myStats); }
						}
					}
					if ( myStats->getEffectActive(EFF_INVISIBLE) || wearingring ) //TODO: isInvisible()?
					{
						entity->flags[INVISIBLE] = true;
					}
					sync(my, entity, bodypart, true);
				}
				else if ( entity->sprite <= 0 )
				{
					entity->flags[INVISIBLE] = true;
				}
				if ( hooks.shield ) { hooks.shield(*my, *entity, shieldarm); }
				else { my->handleHumanoidShieldLimb(entity, shieldarm); }
				followArm(shieldarm, entity);
				break;
			case LIMB_HUMANOID_CLOAK:
				if ( motion->cloakPivot >= 0 ) { pivot(entity, species, motion->cloakPivot); }
				if ( multiplayer != CLIENT )
				{
					if ( !worn(my, myStats, CLOAK_SLOT, myStats->cloak) || myStats->getEffectActive(EFF_INVISIBLE) || wearingring ) //TODO: isInvisible()?
					{
						entity->flags[INVISIBLE] = true;
					}
					else
					{
						entity->flags[INVISIBLE] = false;
						entity->sprite = itemModel(myStats->cloak);
					}
					sync(my, entity, bodypart, true);
				}
				else if ( entity->sprite <= 0 )
				{
					entity->flags[INVISIBLE] = true;
				}
				entity->x -= cos(my->yaw) * motion->cloakBack;
				entity->y -= sin(my->yaw) * motion->cloakBack;
				if ( motion->armoredBack != 0.0 && torso && armored(motion->torso, torso->sprite) )
				{
					entity->x -= cos(my->yaw) * motion->armoredBack;
					entity->y -= sin(my->yaw) * motion->armoredBack;
				}
				entity->yaw += PI / 2;
				if ( motion->cloakMounted ) { Bodies::mount(*my, *entity, species, LIMB_HUMANOID_CLOAK); }
				break;
			case LIMB_HUMANOID_HELMET:
				helmet = entity;
				pivot(entity, species, 9);
				entity->pitch = my->pitch;
				entity->roll = 0;
				if ( multiplayer != CLIENT )
				{
					entity->sprite = itemModel(myStats->helmet);
					entity->flags[INVISIBLE] = !worn(my, myStats, HELMET_SLOT, myStats->helmet)
						|| myStats->getEffectActive(EFF_INVISIBLE) || wearingring; //TODO: isInvisible()?
					sync(my, entity, bodypart, true);
				}
				else if ( entity->sprite <= 0 )
				{
					entity->flags[INVISIBLE] = true;
				}
				my->setHelmetLimbOffset(entity);
				if ( motion->helmetScale > 0.0 )
				{
					entity->scalex = motion->helmetScale;
					entity->scaley = motion->helmetScale;
					entity->scalez = motion->helmetScale;
				}
				break;
			case LIMB_HUMANOID_MASK:
				pivot(entity, species, 10);
				entity->pitch = my->pitch;
				entity->roll = PI / 2;
				if ( multiplayer != CLIENT )
				{
					entity->flags[INVISIBLE] = !worn(my, myStats, MASK_SLOT, myStats->mask)
						|| myStats->getEffectActive(EFF_INVISIBLE) || wearingring; //TODO: isInvisible()?
					if ( myStats->mask != nullptr )
					{
						if ( myStats->mask->type == TOOL_GLASSES )
						{
							entity->sprite = 165; // GlassesWorn.vox
						}
						else if ( myStats->mask->type == MONOCLE )
						{
							entity->sprite = 1196; // monocleWorn.vox
						}
						else
						{
							entity->sprite = itemModel(myStats->mask);
						}
					}
					sync(my, entity, bodypart, true);
				}
				else if ( entity->sprite <= 0 )
				{
					entity->flags[INVISIBLE] = true;
				}

				if ( motion->glassesFit && (entity->sprite == 165 || entity->sprite == 1196) )
				{
					entity->focalx = limbs[species][10][0] + .25; // .25
					entity->focaly = limbs[species][10][1] + motion->glassesSide;
					entity->focalz = limbs[species][10][2]; // .25
					if ( entity->sprite == 1196 ) // MonocleWorn.vox
					{
						entity->focalx += motion->monocle[0];
						entity->focalz += motion->monocle[1];
					}
				}
				else if ( motion->shamanFit && entity->sprite == items[MASK_SHAMAN].index )
				{
					entity->roll = 0;
					my->setHelmetLimbOffset(entity);
					my->setHelmetLimbOffsetWithMask(helmet, entity);
				}
				else if ( motion->maskOffsets
					&& EquipmentModelOffsets.modelOffsetExists(static_cast<Monster>(species), entity->sprite, my->sprite) )
				{
					my->setHelmetLimbOffset(entity);
					my->setHelmetLimbOffsetWithMask(helmet, entity);
				}
				else
				{
					entity->focalx = limbs[species][10][0] + .35; // .35
					entity->focaly = limbs[species][10][1] + motion->maskSide;
					entity->focalz = limbs[species][10][2]; // .25
				}
				break;
			default:
				if ( hooks.extra ) { hooks.extra(*my, *entity, bodypart, dist); }
				break;
		}
	}
	// rotate shield a bit
	node_t* shieldNode = list_Node(&my->children, LIMB_HUMANOID_SHIELD);
	if ( shieldNode )
	{
		Entity* shieldEntity = static_cast<Entity*>(shieldNode->element);
		const HeldLook* const look = heldLook(shieldEntity->sprite);
		if ( shieldEntity->sprite != items[TOOL_TORCH].index && shieldEntity->sprite != items[TOOL_LANTERN].index
			&& shieldEntity->sprite != items[TOOL_CRYSTALSHARD].index && !(look && look->followArm) )
		{
			shieldEntity->yaw -= PI / 6;
		}
	}
	if ( my->monsterAttack > 0 && my->monsterAttack <= MONSTER_POSE_MAGIC_CAST3 )
	{
		my->monsterAttackTime++;
	}
	else if ( my->monsterAttack == 0 )
	{
		my->monsterAttackTime = 0;
	}
}
}
}
