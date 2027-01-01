// Sets in which states an actor, a character that the game controls, may take 78 of its behaviors. Each function copies a mask of
// states from a global, g_actor_behavior_..._mask, into the record of the behavior. The compiler has filled in the masks.
// Begin with s_actor_behavior_header and the first function: the others do the same for other behaviors.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, see initializers_lib.h.
//
// Bits 0 to 9 of a mask stand for the levels of alertness 0 to 9, bit 10 for an actor on foot, bit 11 for a driver, bit 12 for a
// passenger. An actor may take the behavior if the bit of its level and the bit of its way of moving are both set. Three masks serve two
// behaviors each: peek and cover, the two groups after a fight, and the triggers for a player's vehicle and for the vehicle that was left.
//
// Words used here:
//   trigger          a test that suggests a behavior, or asks at once for a single act such as a grenade throw
//   group            a behavior that chooses among others, its children
//   joint behavior   one that several actors take part in
//   clump            a group of nearby actors of one team, who share what they see
//   target           the enemy that an actor has chosen
//   to rally         of actors that wait after a retreat: to go back into the fight
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

// What the record of every behavior begins with.
struct s_actor_behavior_header
{
	short index;                    // 0x0: the type of the behavior
	short kind;                     // 0x2: 0 a trigger, 1 a group, 2 any other
	long mask;                      // 0x4: the states in which an actor may take it
};
CHECK_SIZE(s_actor_behavior_header, 0x8);

extern s_actor_behavior_header g_actor_behavior_default, g_actor_behavior_rally_group, g_actor_behavior_dive_trigger,
	g_actor_behavior_avoid_threat, g_actor_behavior_driver_evasion, g_actor_behavior_melee, g_actor_behavior_leap_melee,
	g_actor_behavior_vehicle_ram, g_actor_behavior_vehicle_charging, g_actor_behavior_peek, g_actor_behavior_cover,
	g_actor_behavior_vehicle_reposition, g_actor_behavior_rally_range, g_actor_behavior_rally_attention,
	g_actor_behavior_joint_rally, g_actor_behavior_retreat_wait, g_actor_behavior_crouch_trigger,
	g_actor_behavior_vehicle_grenade, g_actor_behavior_infantry_grenade, g_actor_behavior_evade_trigger,
	g_actor_behavior_combat, g_actor_behavior_ranged_attack, g_actor_behavior_retreat, g_actor_behavior_follow_leader,
	g_actor_behavior_formation, g_actor_behavior_standby, g_actor_behavior_track_target, g_actor_behavior_enemy_body,
	g_actor_behavior_ally_body, g_actor_behavior_postcombat, g_actor_behavior_postcombat_allies,
	g_actor_behavior_inspect_trigger, g_actor_behavior_grenade_probe, g_actor_behavior_joint_search,
	g_actor_behavior_retreat_overheat, g_actor_behavior_retreat_outmatched, g_actor_behavior_retreat_pressure,
	g_actor_behavior_retreat_shield, g_actor_behavior_retreat_proximity, g_actor_behavior_retreat_rally,
	g_actor_behavior_retreat_group, g_actor_behavior_target_search, g_actor_behavior_after_search,
	g_actor_behavior_share_sightings, g_actor_behavior_search_area, g_actor_behavior_cover_melee,
	g_actor_behavior_cover_vehicle, g_actor_behavior_cover_pressure, g_actor_behavior_cover_rear,
	g_actor_behavior_cover_group, g_actor_behavior_impulse_reaction, g_actor_behavior_suppressive_fire,
	g_actor_behavior_stalk, g_actor_behavior_inspect, g_actor_behavior_vehicle_crouch, g_actor_behavior_player_vehicle,
	g_actor_behavior_vehicle_reentry, g_actor_behavior_vehicle_seek, g_actor_behavior_vehicle_enter,
	g_actor_behavior_vehicle_exit, g_actor_behavior_vehicle_escape, g_actor_behavior_vehicle_combat, g_actor_behavior_wait,
	g_actor_behavior_vehicle_flip, g_actor_behavior_shoot_obstacle, g_actor_behavior_shoot_blocker,
	g_actor_behavior_blocker_leap, g_actor_behavior_cover_regroup, g_actor_behavior_support_ally,
	g_actor_behavior_vehicle_board, g_actor_behavior_close_approach, g_actor_behavior_smash_obstacle,
	g_actor_behavior_aggression, g_actor_behavior_swarm_scatter, g_actor_behavior_swarm_attack,
	g_actor_behavior_swarm_hold_distance, g_actor_behavior_swarm_claim_body, g_actor_behavior_provoke_ally;

extern long g_actor_behavior_default_mask, g_actor_behavior_rally_mask, g_actor_behavior_dive_trigger_mask,
	g_actor_behavior_avoid_threat_mask, g_actor_behavior_driver_evasion_mask, g_actor_behavior_melee_mask,
	g_actor_behavior_leap_melee_mask, g_actor_behavior_vehicle_ram_mask, g_actor_behavior_vehicle_charge_mask,
	g_actor_behavior_cover_mask, g_actor_behavior_vehicle_reposition_mask, g_actor_behavior_rally_range_trigger_mask,
	g_actor_behavior_rally_attention_trigger_mask, g_actor_behavior_joint_rally_mask, g_actor_behavior_retreat_wait_mask,
	g_actor_behavior_crouch_trigger_mask, g_actor_behavior_vehicle_grenade_trigger_mask,
	g_actor_behavior_infantry_grenade_trigger_mask, g_actor_behavior_evade_trigger_mask, g_actor_behavior_combat_mask,
	g_actor_behavior_ranged_attack_mask, g_actor_behavior_retreat_mask, g_actor_behavior_follow_mask,
	g_actor_behavior_formation_mask, g_actor_behavior_standby_mask, g_actor_behavior_tracking_mask,
	g_actor_behavior_enemy_body_mask, g_actor_behavior_ally_body_mask, g_actor_behavior_postcombat_mask,
	g_actor_behavior_inspect_trigger_mask, g_actor_behavior_grenade_probe_trigger_mask, g_actor_behavior_joint_search_mask,
	g_actor_behavior_retreat_overheat_trigger_mask, g_actor_behavior_retreat_outmatched_trigger_mask,
	g_actor_behavior_retreat_pressure_trigger_mask, g_actor_behavior_retreat_shield_trigger_mask,
	g_actor_behavior_retreat_proximity_trigger_mask, g_actor_behavior_retreat_rally_trigger_mask,
	g_actor_behavior_retreat_group_mask, g_actor_behavior_search_mask, g_actor_behavior_after_search_mask,
	g_actor_behavior_share_sightings_mask, g_actor_behavior_search_area_mask, g_actor_behavior_cover_melee_trigger_mask,
	g_actor_behavior_cover_vehicle_trigger_mask, g_actor_behavior_cover_pressure_trigger_mask,
	g_actor_behavior_cover_rear_trigger_mask, g_actor_behavior_cover_group_mask, g_actor_behavior_impulse_mask,
	g_actor_behavior_suppress_mask, g_actor_behavior_stalk_mask, g_actor_behavior_inspect_mask,
	g_actor_behavior_vehicle_crouch_trigger_mask, g_actor_behavior_vehicle_entry_trigger_mask,
	g_actor_behavior_vehicle_seek_trigger_mask, g_actor_behavior_vehicle_enter_mask,
	g_actor_behavior_vehicle_exit_trigger_mask, g_actor_behavior_vehicle_escape_trigger_mask,
	g_actor_behavior_vehicle_combat_mask, g_actor_behavior_wait_mask, g_actor_behavior_vehicle_flip_mask,
	g_actor_behavior_shoot_obstacle_mask, g_actor_behavior_shoot_blocker_mask, g_actor_behavior_blocker_leap_mask,
	g_actor_behavior_cover_regroup_mask, g_actor_behavior_support_ally_mask, g_actor_behavior_vehicle_board_mask,
	g_actor_behavior_close_approach_mask, g_actor_behavior_smash_obstacle_mask, g_actor_behavior_aggression_mask,
	g_actor_behavior_swarm_scatter_mask, g_actor_behavior_swarm_attack_mask, g_actor_behavior_swarm_hold_distance_mask,
	g_actor_behavior_swarm_claim_body_mask, g_actor_behavior_provoke_ally_mask;

// Sets the states for the group that an actor falls back to when no other behavior fits.
// @retail 0x377990
void set_actor_behavior_default_mask()
{
	g_actor_behavior_default.mask = g_actor_behavior_default_mask;
}

// Sets the states for the group in which an actor that has waited after a retreat goes back into the fight.
// @retail 0x3779a0
void set_actor_behavior_rally_group_mask()
{
	g_actor_behavior_rally_group.mask = g_actor_behavior_rally_mask;
}

// Sets the states for the trigger that makes an actor dive out of the path of a hazard.
// @retail 0x3779b0
void set_actor_behavior_dive_trigger_mask()
{
	g_actor_behavior_dive_trigger.mask = g_actor_behavior_dive_trigger_mask;
}

// Sets the states for the behavior that takes an actor on foot away from a nearby hazard.
// @retail 0x3779c0
void set_actor_behavior_avoid_threat_mask()
{
	g_actor_behavior_avoid_threat.mask = g_actor_behavior_avoid_threat_mask;
}

// Sets the states for the behavior with which the driver of a vehicle evades a hazard.
// @retail 0x3779d0
void set_actor_behavior_driver_evasion_mask()
{
	g_actor_behavior_driver_evasion.mask = g_actor_behavior_driver_evasion_mask;
}

// Sets the states for the behavior that runs up to a target and strikes it.
// @retail 0x3779e0
void set_actor_behavior_melee_mask()
{
	g_actor_behavior_melee.mask = g_actor_behavior_melee_mask;
}

// Sets the states for the behavior that leaps at a target to strike it.
// @retail 0x3779f0
void set_actor_behavior_leap_melee_mask()
{
	g_actor_behavior_leap_melee.mask = g_actor_behavior_leap_melee_mask;
}

// Sets the states for the behavior that rams a target: the vehicle boosts along a fixed heading.
// @retail 0x377a00
void set_actor_behavior_vehicle_ram_mask()
{
	g_actor_behavior_vehicle_ram.mask = g_actor_behavior_vehicle_ram_mask;
}

// Sets the states for the behavior that drives a vehicle at a target. It can pass on to the one that rams.
// @retail 0x377a10
void set_actor_behavior_vehicle_charging_mask()
{
	g_actor_behavior_vehicle_charging.mask = g_actor_behavior_vehicle_charge_mask;
}

// Sets the states for the behavior that leans out of cover to aim and fire. The mask is that of the cover itself.
// @retail 0x377a20
void set_actor_behavior_peek_mask()
{
	g_actor_behavior_peek.mask = g_actor_behavior_cover_mask;
}

// Sets the states for the behavior that takes an actor into cover, where it waits.
// @retail 0x377a30
void set_actor_behavior_cover_mask()
{
	g_actor_behavior_cover.mask = g_actor_behavior_cover_mask;
}

// Sets the states for the behavior that drives a vehicle to another firing position, preferably one farther from the target than the range
// that the vehicle prefers.
// @retail 0x377a40
void set_actor_behavior_vehicle_reposition_mask()
{
	g_actor_behavior_vehicle_reposition.mask = g_actor_behavior_vehicle_reposition_mask;
}

// Sets the states for the trigger that starts a rally when a target that the actor sees comes close enough.
// @retail 0x377a50
void set_actor_behavior_rally_range_mask()
{
	g_actor_behavior_rally_range.mask = g_actor_behavior_rally_range_trigger_mask;
}

// Sets the states for the trigger that starts a rally when a target pays the actor too little attention.
// @retail 0x377a60
void set_actor_behavior_rally_attention_mask()
{
	g_actor_behavior_rally_attention.mask = g_actor_behavior_rally_attention_trigger_mask;
}

// Sets the states for the joint behavior in which actors of a clump rally together.
// @retail 0x377a70
void set_actor_behavior_joint_rally_mask()
{
	g_actor_behavior_joint_rally.mask = g_actor_behavior_joint_rally_mask;
}

// Sets the states for the group in which an actor waits after a retreat and watches where the threat may come from.
// @retail 0x377a80
void set_actor_behavior_retreat_wait_mask()
{
	g_actor_behavior_retreat_wait.mask = g_actor_behavior_retreat_wait_mask;
}

// Sets the states for the trigger that lets an actor crouch or stand up, by the level of the threat.
// @retail 0x377a90
void set_actor_behavior_crouch_trigger_mask()
{
	g_actor_behavior_crouch_trigger.mask = g_actor_behavior_crouch_trigger_mask;
}

// Sets the states for the trigger that plans a grenade throw ahead of a target in a vehicle.
// @retail 0x377aa0
void set_actor_behavior_vehicle_grenade_mask()
{
	g_actor_behavior_vehicle_grenade.mask = g_actor_behavior_vehicle_grenade_trigger_mask;
}

// Sets the states for the trigger that plans a grenade throw at a target that is not in a vehicle.
// @retail 0x377ab0
void set_actor_behavior_infantry_grenade_mask()
{
	g_actor_behavior_infantry_grenade.mask = g_actor_behavior_infantry_grenade_trigger_mask;
}

// Sets the states for the trigger that asks for a dodge to the side.
// @retail 0x377ac0
void set_actor_behavior_evade_trigger_mask()
{
	g_actor_behavior_evade_trigger.mask = g_actor_behavior_evade_trigger_mask;
}

// Sets the states for the group in which an actor fights an enemy.
// @retail 0x377ad0
void set_actor_behavior_combat_mask()
{
	g_actor_behavior_combat.mask = g_actor_behavior_combat_mask;
}

// Sets the states for the behavior that takes firing positions and shoots at a target.
// @retail 0x377ae0
void set_actor_behavior_ranged_attack_mask()
{
	g_actor_behavior_ranged_attack.mask = g_actor_behavior_ranged_attack_mask;
}

// Sets the states for the behavior that takes an actor to a safe position, away from a threat.
// @retail 0x377af0
void set_actor_behavior_retreat_mask()
{
	g_actor_behavior_retreat.mask = g_actor_behavior_retreat_mask;
}

// Sets the states for the behavior that keeps the actors of a squad near the one that leads it.
// @retail 0x377b00
void set_actor_behavior_follow_leader_mask()
{
	g_actor_behavior_follow_leader.mask = g_actor_behavior_follow_mask;
}

// Sets the states for the joint behavior in which actors gather in formation around a leader and advance with it.
// @retail 0x377b10
void set_actor_behavior_formation_mask()
{
	g_actor_behavior_formation.mask = g_actor_behavior_formation_mask;
}

// Sets the states for the group in which an actor that is not alert patrols, stays in the area of its squad, holds a position or rests.
// @retail 0x377b20
void set_actor_behavior_standby_mask()
{
	g_actor_behavior_standby.mask = g_actor_behavior_standby_mask;
}

// Sets the states for the behavior that goes to where a lost target was last known to be.
// @retail 0x377b30
void set_actor_behavior_track_target_mask()
{
	g_actor_behavior_track_target.mask = g_actor_behavior_tracking_mask;
}

// Sets the states for the behavior after a fight that goes to the body of an enemy and fires at it.
// @retail 0x377b40
void set_actor_behavior_enemy_body_mask()
{
	g_actor_behavior_enemy_body.mask = g_actor_behavior_enemy_body_mask;
}

// Sets the states for the behavior after a fight that goes to the body of an ally and looks at it.
// @retail 0x377b50
void set_actor_behavior_ally_body_mask()
{
	g_actor_behavior_ally_body.mask = g_actor_behavior_ally_body_mask;
}

// Sets the states for the first group after a fight: an actor visits the body of an enemy or holds its position.
// @retail 0x377b60
void set_actor_behavior_postcombat_mask()
{
	g_actor_behavior_postcombat.mask = g_actor_behavior_postcombat_mask;
}

// Sets the states for the second group after a fight: an actor visits the body of an ally, gathers with others or holds its position. The
// mask is that of the first group.
// @retail 0x377b70
void set_actor_behavior_postcombat_allies_mask()
{
	g_actor_behavior_postcombat_allies.mask = g_actor_behavior_postcombat_mask;
}

// Sets the states for the trigger that sends an actor to inspect the place of a target that it tracks (g_actor_behavior_inspect).
// @retail 0x377b80
void set_actor_behavior_inspect_trigger_mask()
{
	g_actor_behavior_inspect_trigger.mask = g_actor_behavior_inspect_trigger_mask;
}

// Sets the states for the trigger that plans a grenade throw at the place where a target was last seen.
// @retail 0x377b90
void set_actor_behavior_grenade_probe_mask()
{
	g_actor_behavior_grenade_probe.mask = g_actor_behavior_grenade_probe_trigger_mask;
}

// Sets the states for the joint group in which actors of a clump search for a target.
// @retail 0x377ba0
void set_actor_behavior_joint_search_mask()
{
	g_actor_behavior_joint_search.mask = g_actor_behavior_joint_search_mask;
}

// Sets the states for the trigger that starts a retreat while the actor's weapon is overheated.
// @retail 0x377bb0
void set_actor_behavior_retreat_overheat_mask()
{
	g_actor_behavior_retreat_overheat.mask = g_actor_behavior_retreat_overheat_trigger_mask;
}

// Sets the states for the trigger that starts a retreat when a stronger target pays attention to the actor.
// @retail 0x377bc0
void set_actor_behavior_retreat_outmatched_mask()
{
	g_actor_behavior_retreat_outmatched.mask = g_actor_behavior_retreat_outmatched_trigger_mask;
}

// Sets the states for the trigger that starts a retreat when the threat, smoothed over time, is too great for the actor.
// @retail 0x377bd0
void set_actor_behavior_retreat_pressure_mask()
{
	g_actor_behavior_retreat_pressure.mask = g_actor_behavior_retreat_pressure_trigger_mask;
}

// Sets the states for the trigger that starts a retreat when the actor's shield is low.
// @retail 0x377be0
void set_actor_behavior_retreat_shield_mask()
{
	g_actor_behavior_retreat_shield.mask = g_actor_behavior_retreat_shield_trigger_mask;
}

// Sets the states for the trigger that starts a retreat when a target comes too close.
// @retail 0x377bf0
void set_actor_behavior_retreat_proximity_mask()
{
	g_actor_behavior_retreat_proximity.mask = g_actor_behavior_retreat_proximity_trigger_mask;
}

// Sets the states for the trigger that asks for a rally when an actor wants to retreat but cannot.
// @retail 0x377c00
void set_actor_behavior_retreat_rally_mask()
{
	g_actor_behavior_retreat_rally.mask = g_actor_behavior_retreat_rally_trigger_mask;
}

// Sets the states for the group in which an actor retreats: it gets away, waits and rallies.
// @retail 0x377c10
void set_actor_behavior_retreat_group_mask()
{
	g_actor_behavior_retreat_group.mask = g_actor_behavior_retreat_group_mask;
}

// Sets the states for the group in which an actor searches for a lost target.
// @retail 0x377c20
void set_actor_behavior_target_search_mask()
{
	g_actor_behavior_target_search.mask = g_actor_behavior_search_mask;
}

// Sets the states for the behavior that takes an actor back to a firing position after a search.
// @retail 0x377c30
void set_actor_behavior_after_search_mask()
{
	g_actor_behavior_after_search.mask = g_actor_behavior_after_search_mask;
}

// Sets the states for the joint behavior in which actors that search for one target exchange where they last saw it.
// @retail 0x377c40
void set_actor_behavior_share_sightings_mask()
{
	g_actor_behavior_share_sightings.mask = g_actor_behavior_share_sightings_mask;
}

// Sets the states for the behavior that chooses a new place to search for a lost target.
// @retail 0x377c50
void set_actor_behavior_search_area_mask()
{
	g_actor_behavior_search_area.mask = g_actor_behavior_search_area_mask;
}

// Sets the states for the trigger that lets an actor in cover start a melee attack on a target close by.
// @retail 0x377c60
void set_actor_behavior_cover_melee_mask()
{
	g_actor_behavior_cover_melee.mask = g_actor_behavior_cover_melee_trigger_mask;
}

// Sets the states for the trigger that sends a driver into cover after much damage to the vehicle.
// @retail 0x377c70
void set_actor_behavior_cover_vehicle_mask()
{
	g_actor_behavior_cover_vehicle.mask = g_actor_behavior_cover_vehicle_trigger_mask;
}

// Sets the states for the trigger that by chance sends an actor into cover when the threat is great and its health and shield are low.
// @retail 0x377c80
void set_actor_behavior_cover_pressure_mask()
{
	g_actor_behavior_cover_pressure.mask = g_actor_behavior_cover_pressure_trigger_mask;
}

// Sets the states for the trigger that sends a driver into cover when a serious threat is behind it.
// @retail 0x377c90
void set_actor_behavior_cover_rear_mask()
{
	g_actor_behavior_cover_rear.mask = g_actor_behavior_cover_rear_trigger_mask;
}

// Sets the states for the group in which an actor uses cover. When it finds nothing more to do there, it leaves, with others if it can.
// @retail 0x377ca0
void set_actor_behavior_cover_group_mask()
{
	g_actor_behavior_cover_group.mask = g_actor_behavior_cover_group_mask;
}

// Sets the states for the behavior that puts an actor into a reaction pose for a moment after a strong blast.
// @retail 0x377cb0
void set_actor_behavior_impulse_reaction_mask()
{
	g_actor_behavior_impulse_reaction.mask = g_actor_behavior_impulse_mask;
}

// Sets the states for the behavior that keeps firing at the place where a target was last seen.
// @retail 0x377cc0
void set_actor_behavior_suppressive_fire_mask()
{
	g_actor_behavior_suppressive_fire.mask = g_actor_behavior_suppress_mask;
}

// Sets the states for the joint behavior in which actors sneak up on a target that hardly notices them.
// @retail 0x377cd0
void set_actor_behavior_stalk_mask()
{
	g_actor_behavior_stalk.mask = g_actor_behavior_stalk_mask;
}

// Sets the states for the behavior that takes an actor to a lookout over the place where a lost target may be.
// @retail 0x377ce0
void set_actor_behavior_inspect_mask()
{
	g_actor_behavior_inspect.mask = g_actor_behavior_inspect_mask;
}

// Sets the states for the trigger that makes a driver crouch after damage to the vehicle.
// @retail 0x377cf0
void set_actor_behavior_vehicle_crouch_mask()
{
	g_actor_behavior_vehicle_crouch.mask = g_actor_behavior_vehicle_crouch_trigger_mask;
}

// Sets the states for the trigger that sends an actor into a player's vehicle nearby that has a free seat.
// @retail 0x377d00
void set_actor_behavior_player_vehicle_mask()
{
	g_actor_behavior_player_vehicle.mask = g_actor_behavior_vehicle_entry_trigger_mask;
}

// Sets the states for the trigger that sends an actor back into the vehicle that it left when it overturned. The mask is that of the
// trigger above.
// @retail 0x377d10
void set_actor_behavior_vehicle_reentry_mask()
{
	g_actor_behavior_vehicle_reentry.mask = g_actor_behavior_vehicle_entry_trigger_mask;
}

// Sets the states for the trigger that sends an actor to a free vehicle nearby: to get in, or to flip it upright if it is overturned.
// @retail 0x377d20
void set_actor_behavior_vehicle_seek_mask()
{
	g_actor_behavior_vehicle_seek.mask = g_actor_behavior_vehicle_seek_trigger_mask;
}

// Sets the states for the joint behavior in which actors choose seats of a vehicle and get in.
// @retail 0x377d30
void set_actor_behavior_vehicle_enter_mask()
{
	g_actor_behavior_vehicle_enter.mask = g_actor_behavior_vehicle_enter_mask;
}

// Sets the states for the trigger that lets a passenger get out of a vehicle without a driver, some time after getting in.
// @retail 0x377d40
void set_actor_behavior_vehicle_exit_mask()
{
	g_actor_behavior_vehicle_exit.mask = g_actor_behavior_vehicle_exit_trigger_mask;
}

// Sets the states for the trigger that lets a driver or passenger get out of a vehicle in danger.
// @retail 0x377d50
void set_actor_behavior_vehicle_escape_mask()
{
	g_actor_behavior_vehicle_escape.mask = g_actor_behavior_vehicle_escape_trigger_mask;
}

// Sets the states for the behavior with which a driver takes firing positions and shoots at a target.
// @retail 0x377d60
void set_actor_behavior_vehicle_combat_mask()
{
	g_actor_behavior_vehicle_combat.mask = g_actor_behavior_vehicle_combat_mask;
}

// Sets the states for the group that makes an actor hold its position for a random time.
// @retail 0x377d70
void set_actor_behavior_wait_mask()
{
	g_actor_behavior_wait.mask = g_actor_behavior_wait_mask;
}

// Sets the states for the joint behavior in which actors flip an overturned vehicle upright.
// @retail 0x377d80
void set_actor_behavior_vehicle_flip_mask()
{
	g_actor_behavior_vehicle_flip.mask = g_actor_behavior_vehicle_flip_mask;
}

// Sets the states for the behavior that shoots an object in the actor's way.
// @retail 0x377d90
void set_actor_behavior_shoot_obstacle_mask()
{
	g_actor_behavior_shoot_obstacle.mask = g_actor_behavior_shoot_obstacle_mask;
}

// Sets the states for the behavior that shoots an object that hides the target.
// @retail 0x377da0
void set_actor_behavior_shoot_blocker_mask()
{
	g_actor_behavior_shoot_blocker.mask = g_actor_behavior_shoot_blocker_mask;
}

// Sets the states for the behavior that leaps onto an object that hides the target.
// @retail 0x377db0
void set_actor_behavior_blocker_leap_mask()
{
	g_actor_behavior_blocker_leap.mask = g_actor_behavior_blocker_leap_mask;
}

// Sets the states for the joint behavior in which actors wait for one another and leave cover together.
// @retail 0x377dc0
void set_actor_behavior_cover_regroup_mask()
{
	g_actor_behavior_cover_regroup.mask = g_actor_behavior_cover_regroup_mask;
}

// Sets the states for the behavior that gives an ally covering fire against the target of both.
// @retail 0x377dd0
void set_actor_behavior_support_ally_mask()
{
	g_actor_behavior_support_ally.mask = g_actor_behavior_support_ally_mask;
}

// Sets the states for the behavior that boards the vehicle of a target and throws its rider out.
// @retail 0x377de0
void set_actor_behavior_vehicle_board_mask()
{
	g_actor_behavior_vehicle_board.mask = g_actor_behavior_vehicle_board_mask;
}

// Sets the states for the behavior that brings an actor close to its target and lets it crouch there.
// @retail 0x377df0
void set_actor_behavior_close_approach_mask()
{
	g_actor_behavior_close_approach.mask = g_actor_behavior_close_approach_mask;
}

// Sets the states for the trigger that asks for a blow against an obstacle in the actor's way.
// @retail 0x378560
void set_actor_behavior_smash_obstacle_mask()
{
	g_actor_behavior_smash_obstacle.mask = g_actor_behavior_smash_obstacle_mask;
}

// Sets the states for the trigger that makes an actor pursue its target for melee without avoiding hazards.
// @retail 0x378570
void set_actor_behavior_aggression_mask()
{
	g_actor_behavior_aggression.mask = g_actor_behavior_aggression_mask;
}

// Sets the states for the behavior that scatters the creatures of a swarm after many losses.
// @retail 0x378580
void set_actor_behavior_swarm_scatter_mask()
{
	g_actor_behavior_swarm_scatter.mask = g_actor_behavior_swarm_scatter_mask;
}

// Sets the states for the behavior in which the creatures of a swarm run at a target and leap at it.
// @retail 0x378590
void set_actor_behavior_swarm_attack_mask()
{
	g_actor_behavior_swarm_attack.mask = g_actor_behavior_swarm_attack_mask;
}

// Sets the states for the behavior that keeps the creatures of a swarm at a distance while an ally fights the target from close by.
// @retail 0x3785a0
void set_actor_behavior_swarm_hold_distance_mask()
{
	g_actor_behavior_swarm_hold_distance.mask = g_actor_behavior_swarm_hold_distance_mask;
}

// Sets the states for the trigger that sends a free creature of a swarm to a dead body, to revive it.
// @retail 0x3785b0
void set_actor_behavior_swarm_claim_body_mask()
{
	g_actor_behavior_swarm_claim_body.mask = g_actor_behavior_swarm_claim_body_mask;
}

// Sets the states for the joint behavior in which an actor walks up to another one of its clump and the two face each other.
// @retail 0x3785c0
void set_actor_behavior_provoke_ally_mask()
{
	g_actor_behavior_provoke_ally.mask = g_actor_behavior_provoke_ally_mask;
}
