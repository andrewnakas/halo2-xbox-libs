// The behaviors of the actors: 78 records get the mask of the states in which an actor may take them.
// The low ten bits of a mask stand for the levels of alertness 0 to 9, the next three for on foot, driver and passenger; an actor needs
// one bit of each kind. The masks are globals of their own (g_actor_behavior_..._mask), finished at compile time, and are copied here.
// A trigger chooses a behavior, a group chooses among its children, a joint behavior is for several actors at once.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

// what all kinds of behaviors begin with
struct s_slot_handler
{
	short index;                    // 0x0: the type of the behavior
	short kind;                     // 0x2: trigger, group, action, ...
	long mask;                      // 0x4
};
CHECK_SIZE(s_slot_handler, 0x8);

extern s_slot_handler g_actor_behavior_default, g_actor_behavior_rally_group, g_actor_behavior_dive_trigger,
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
	g_actor_behavior_vehicle_board, g_actor_behavior_keep_distance, g_actor_behavior_smash_obstacle,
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
	g_actor_behavior_prop_spacing_mask, g_actor_behavior_smash_obstacle_mask, g_actor_behavior_aggression_mask,
	g_actor_behavior_swarm_scatter_mask, g_actor_behavior_swarm_attack_mask, g_actor_behavior_swarm_hold_distance_mask,
	g_actor_behavior_swarm_claim_body_mask, g_actor_behavior_provoke_ally_mask;

// The states for the default fallback behavior group for actors.
// @retail 0x377990
void set_actor_behavior_default_mask()
{
	g_actor_behavior_default.mask = g_actor_behavior_default_mask;
}

// The states for the rally behavior group that transitions back into combat.
// @retail 0x3779a0
void set_actor_behavior_rally_group_mask()
{
	g_actor_behavior_rally_group.mask = g_actor_behavior_rally_mask;
}

// The states for the trigger behavior that makes an actor dive away from danger.
// @retail 0x3779b0
void set_actor_behavior_dive_trigger_mask()
{
	g_actor_behavior_dive_trigger.mask = g_actor_behavior_dive_trigger_mask;
}

// The states for the behavior that moves an actor out of an approaching threat path.
// @retail 0x3779c0
void set_actor_behavior_avoid_threat_mask()
{
	g_actor_behavior_avoid_threat.mask = g_actor_behavior_avoid_threat_mask;
}

// The states for the behavior that makes a vehicle driver evade an approaching threat.
// @retail 0x3779d0
void set_actor_behavior_driver_evasion_mask()
{
	g_actor_behavior_driver_evasion.mask = g_actor_behavior_driver_evasion_mask;
}

// The states for the behavior that pursues a target and executes a melee strike.
// @retail 0x3779e0
void set_actor_behavior_melee_mask()
{
	g_actor_behavior_melee.mask = g_actor_behavior_melee_mask;
}

// The states for the behavior that launches an actor into a leaping melee attack.
// @retail 0x3779f0
void set_actor_behavior_leap_melee_mask()
{
	g_actor_behavior_leap_melee.mask = g_actor_behavior_leap_melee_mask;
}

// The states for the behavior that boosts a vehicle along a heading to ram a target.
// @retail 0x377a00
void set_actor_behavior_vehicle_ram_mask()
{
	g_actor_behavior_vehicle_ram.mask = g_actor_behavior_vehicle_ram_mask;
}

// The states for the behavior that drives a vehicle toward a target to charge or ram it.
// @retail 0x377a10
void set_actor_behavior_vehicle_charging_mask()
{
	g_actor_behavior_vehicle_charging.mask = g_actor_behavior_vehicle_charge_mask;
}

// The states for the behavior that exposes an actor from cover to aim and fire.
// @retail 0x377a20
void set_actor_behavior_peek_mask()
{
	g_actor_behavior_peek.mask = g_actor_behavior_cover_mask;
}

// The states for the behavior that moves an actor into cover and waits until safe.
// @retail 0x377a30
void set_actor_behavior_cover_mask()
{
	g_actor_behavior_cover.mask = g_actor_behavior_cover_mask;
}

// The states for the behavior that repositions a vehicle to its preferred combat range.
// @retail 0x377a40
void set_actor_behavior_vehicle_reposition_mask()
{
	g_actor_behavior_vehicle_reposition.mask = g_actor_behavior_vehicle_reposition_mask;
}

// The states for the trigger that rallies an actor when a visible target comes within range.
// @retail 0x377a50
void set_actor_behavior_rally_range_mask()
{
	g_actor_behavior_rally_range.mask = g_actor_behavior_rally_range_trigger_mask;
}

// The states for the trigger that rallies an actor when enemy attention falls below the threshold.
// @retail 0x377a60
void set_actor_behavior_rally_attention_mask()
{
	g_actor_behavior_rally_attention.mask = g_actor_behavior_rally_attention_trigger_mask;
}

// The states for the joint behavior that invites clump members to rally together.
// @retail 0x377a70
void set_actor_behavior_joint_rally_mask()
{
	g_actor_behavior_joint_rally.mask = g_actor_behavior_joint_rally_mask;
}

// The states for the behavior group that watches the threat path while waiting during retreat.
// @retail 0x377a80
void set_actor_behavior_retreat_wait_mask()
{
	g_actor_behavior_retreat_wait.mask = g_actor_behavior_retreat_wait_mask;
}

// The states for the trigger that toggles an actor crouch state from threat thresholds.
// @retail 0x377a90
void set_actor_behavior_crouch_trigger_mask()
{
	g_actor_behavior_crouch_trigger.mask = g_actor_behavior_crouch_trigger_mask;
}

// The states for the trigger that plans a leading grenade throw at a vehicle target.
// @retail 0x377aa0
void set_actor_behavior_vehicle_grenade_mask()
{
	g_actor_behavior_vehicle_grenade.mask = g_actor_behavior_vehicle_grenade_trigger_mask;
}

// The states for the trigger that plans a grenade throw at a target on foot.
// @retail 0x377ab0
void set_actor_behavior_infantry_grenade_mask()
{
	g_actor_behavior_infantry_grenade.mask = g_actor_behavior_infantry_grenade_trigger_mask;
}

// The states for the trigger that plays a sideways evade animation against a target.
// @retail 0x377ac0
void set_actor_behavior_evade_trigger_mask()
{
	g_actor_behavior_evade_trigger.mask = g_actor_behavior_evade_trigger_mask;
}

// The states for the main combat behavior group that dispatches combat actions.
// @retail 0x377ad0
void set_actor_behavior_combat_mask()
{
	g_actor_behavior_combat.mask = g_actor_behavior_combat_mask;
}

// The states for the behavior that chooses firing positions and shoots at a visible target.
// @retail 0x377ae0
void set_actor_behavior_ranged_attack_mask()
{
	g_actor_behavior_ranged_attack.mask = g_actor_behavior_ranged_attack_mask;
}

// The states for the behavior that moves an actor to a safe position away from a threat.
// @retail 0x377af0
void set_actor_behavior_retreat_mask()
{
	g_actor_behavior_retreat.mask = g_actor_behavior_retreat_mask;
}

// The states for the behavior that keeps an actor moving near a friendly squad leader.
// @retail 0x377b00
void set_actor_behavior_follow_leader_mask()
{
	g_actor_behavior_follow_leader.mask = g_actor_behavior_follow_mask;
}

// The states for the joint behavior that arranges a group of actors into a formation.
// @retail 0x377b10
void set_actor_behavior_formation_mask()
{
	g_actor_behavior_formation.mask = g_actor_behavior_formation_mask;
}

// The states for the standby behavior group for patrolling, holding post or idling.
// @retail 0x377b20
void set_actor_behavior_standby_mask()
{
	g_actor_behavior_standby.mask = g_actor_behavior_standby_mask;
}

// The states for the behavior that moves toward and inspects a lost target trail.
// @retail 0x377b30
void set_actor_behavior_track_target_mask()
{
	g_actor_behavior_track_target.mask = g_actor_behavior_tracking_mask;
}

// The states for the postcombat behavior that visits and reacts to a fallen enemy.
// @retail 0x377b40
void set_actor_behavior_enemy_body_mask()
{
	g_actor_behavior_enemy_body.mask = g_actor_behavior_enemy_body_mask;
}

// The states for the postcombat behavior that walks to and faces a fallen ally.
// @retail 0x377b50
void set_actor_behavior_ally_body_mask()
{
	g_actor_behavior_ally_body.mask = g_actor_behavior_ally_body_mask;
}

// The states for the initial postcombat behavior group for inspecting enemy bodies.
// @retail 0x377b60
void set_actor_behavior_postcombat_mask()
{
	g_actor_behavior_postcombat.mask = g_actor_behavior_postcombat_mask;
}

// The states for the second postcombat behavior group for visiting allies and regrouping.
// @retail 0x377b70
void set_actor_behavior_postcombat_allies_mask()
{
	g_actor_behavior_postcombat_allies.mask = g_actor_behavior_postcombat_mask;
}

// The states for the trigger that starts inspecting a tracked target during search.
// @retail 0x377b80
void set_actor_behavior_inspect_trigger_mask()
{
	g_actor_behavior_inspect_trigger.mask = g_actor_behavior_inspect_trigger_mask;
}

// The states for the trigger that throws a probing grenade at a target last sighting.
// @retail 0x377b90
void set_actor_behavior_grenade_probe_mask()
{
	g_actor_behavior_grenade_probe.mask = g_actor_behavior_grenade_probe_trigger_mask;
}

// The states for the joint behavior group that coordinates clump members searching for a target.
// @retail 0x377ba0
void set_actor_behavior_joint_search_mask()
{
	g_actor_behavior_joint_search.mask = g_actor_behavior_joint_search_mask;
}

// The states for the trigger that initiates retreat when the actor weapon overheats.
// @retail 0x377bb0
void set_actor_behavior_retreat_overheat_mask()
{
	g_actor_behavior_retreat_overheat.mask = g_actor_behavior_retreat_overheat_trigger_mask;
}

// The states for the trigger that initiates retreat when a stronger target watches the actor.
// @retail 0x377bc0
void set_actor_behavior_retreat_outmatched_mask()
{
	g_actor_behavior_retreat_outmatched.mask = g_actor_behavior_retreat_outmatched_trigger_mask;
}

// The states for the trigger that initiates retreat when threat pressure passes the threshold.
// @retail 0x377bd0
void set_actor_behavior_retreat_pressure_mask()
{
	g_actor_behavior_retreat_pressure.mask = g_actor_behavior_retreat_pressure_trigger_mask;
}

// The states for the trigger that initiates retreat when shield vitality drops too low.
// @retail 0x377be0
void set_actor_behavior_retreat_shield_mask()
{
	g_actor_behavior_retreat_shield.mask = g_actor_behavior_retreat_shield_trigger_mask;
}

// The states for the trigger that initiates retreat when a visible target comes too close.
// @retail 0x377bf0
void set_actor_behavior_retreat_proximity_mask()
{
	g_actor_behavior_retreat_proximity.mask = g_actor_behavior_retreat_proximity_trigger_mask;
}

// The states for the trigger that requests a rally when an actor cannot start retreating.
// @retail 0x377c00
void set_actor_behavior_retreat_rally_mask()
{
	g_actor_behavior_retreat_rally.mask = g_actor_behavior_retreat_rally_trigger_mask;
}

// The states for the retreat behavior group coordinating escape, waiting and rallying.
// @retail 0x377c10
void set_actor_behavior_retreat_group_mask()
{
	g_actor_behavior_retreat_group.mask = g_actor_behavior_retreat_group_mask;
}

// The states for the behavior group that coordinates searching for a lost target.
// @retail 0x377c20
void set_actor_behavior_target_search_mask()
{
	g_actor_behavior_target_search.mask = g_actor_behavior_search_mask;
}

// The states for the behavior that moves an actor to a firing position after a search ends.
// @retail 0x377c30
void set_actor_behavior_after_search_mask()
{
	g_actor_behavior_after_search.mask = g_actor_behavior_after_search_mask;
}

// The states for the joint behavior for clump allies to share target sighting reports.
// @retail 0x377c40
void set_actor_behavior_share_sightings_mask()
{
	g_actor_behavior_share_sightings.mask = g_actor_behavior_share_sightings_mask;
}

// The states for the behavior that selects a new area to search for a lost target.
// @retail 0x377c50
void set_actor_behavior_search_area_mask()
{
	g_actor_behavior_search_area.mask = g_actor_behavior_search_area_mask;
}

// The states for the cover trigger that starts melee against a close target on foot.
// @retail 0x377c60
void set_actor_behavior_cover_melee_mask()
{
	g_actor_behavior_cover_melee.mask = g_actor_behavior_cover_melee_trigger_mask;
}

// The states for the cover trigger that fires when recent vehicle damage exceeds the limit.
// @retail 0x377c70
void set_actor_behavior_cover_vehicle_mask()
{
	g_actor_behavior_cover_vehicle.mask = g_actor_behavior_cover_vehicle_trigger_mask;
}

// The states for the cover trigger that rolls for cover from threat, health and shields.
// @retail 0x377c80
void set_actor_behavior_cover_pressure_mask()
{
	g_actor_behavior_cover_pressure.mask = g_actor_behavior_cover_pressure_trigger_mask;
}

// The states for the cover trigger that fires when a serious threat appears behind the actor.
// @retail 0x377c90
void set_actor_behavior_cover_rear_mask()
{
	g_actor_behavior_cover_rear.mask = g_actor_behavior_cover_rear_trigger_mask;
}

// The states for the parent behavior group that manages cover actions and regrouping.
// @retail 0x377ca0
void set_actor_behavior_cover_group_mask()
{
	g_actor_behavior_cover_group.mask = g_actor_behavior_cover_group_mask;
}

// The states for the behavior that plays a timed flinch reaction after a strong impulse.
// @retail 0x377cb0
void set_actor_behavior_impulse_reaction_mask()
{
	g_actor_behavior_impulse_reaction.mask = g_actor_behavior_impulse_mask;
}

// The states for the behavior that fires suppressively at the last known position of a target.
// @retail 0x377cc0
void set_actor_behavior_suppressive_fire_mask()
{
	g_actor_behavior_suppressive_fire.mask = g_actor_behavior_suppress_mask;
}

// The states for the joint behavior for crouching and sneaking toward a slow unaware target.
// @retail 0x377cd0
void set_actor_behavior_stalk_mask()
{
	g_actor_behavior_stalk.mask = g_actor_behavior_stalk_mask;
}

// The states for the behavior that moves to overlook and inspect a lost target location.
// @retail 0x377ce0
void set_actor_behavior_inspect_mask()
{
	g_actor_behavior_inspect.mask = g_actor_behavior_inspect_mask;
}

// The states for the trigger that toggles crouching inside a vehicle from recent damage.
// @retail 0x377cf0
void set_actor_behavior_vehicle_crouch_mask()
{
	g_actor_behavior_vehicle_crouch.mask = g_actor_behavior_vehicle_crouch_trigger_mask;
}

// The states for the trigger that sends an actor into a nearby friendly player vehicle.
// @retail 0x377d00
void set_actor_behavior_player_vehicle_mask()
{
	g_actor_behavior_player_vehicle.mask = g_actor_behavior_vehicle_entry_trigger_mask;
}

// The states for the trigger that returns an actor to a previously assigned vehicle.
// @retail 0x377d10
void set_actor_behavior_vehicle_reentry_mask()
{
	g_actor_behavior_vehicle_reentry.mask = g_actor_behavior_vehicle_entry_trigger_mask;
}

// The states for the trigger that chooses a nearby empty vehicle to enter or flip upright.
// @retail 0x377d20
void set_actor_behavior_vehicle_seek_mask()
{
	g_actor_behavior_vehicle_seek.mask = g_actor_behavior_vehicle_seek_trigger_mask;
}

// The states for the joint behavior for actors choosing seats and entering a vehicle.
// @retail 0x377d30
void set_actor_behavior_vehicle_enter_mask()
{
	g_actor_behavior_vehicle_enter.mask = g_actor_behavior_vehicle_enter_mask;
}

// The states for the trigger that makes a passenger exit a driverless vehicle after waiting.
// @retail 0x377d40
void set_actor_behavior_vehicle_exit_mask()
{
	g_actor_behavior_vehicle_exit.mask = g_actor_behavior_vehicle_exit_trigger_mask;
}

// The states for the trigger that makes an actor bail out of a threatened or failing vehicle.
// @retail 0x377d50
void set_actor_behavior_vehicle_escape_mask()
{
	g_actor_behavior_vehicle_escape.mask = g_actor_behavior_vehicle_escape_trigger_mask;
}

// The states for the behavior that chooses combat positions and fires while driving a vehicle.
// @retail 0x377d60
void set_actor_behavior_vehicle_combat_mask()
{
	g_actor_behavior_vehicle_combat.mask = g_actor_behavior_vehicle_combat_mask;
}

// The states for the behavior group that holds position for a random duration from tag bounds.
// @retail 0x377d70
void set_actor_behavior_wait_mask()
{
	g_actor_behavior_wait.mask = g_actor_behavior_wait_mask;
}

// The states for the joint behavior that positions actors beside an overturned vehicle to flip it.
// @retail 0x377d80
void set_actor_behavior_vehicle_flip_mask()
{
	g_actor_behavior_vehicle_flip.mask = g_actor_behavior_vehicle_flip_mask;
}

// The states for the behavior that shoots a destructible obstacle blocking the actor path.
// @retail 0x377d90
void set_actor_behavior_shoot_obstacle_mask()
{
	g_actor_behavior_shoot_obstacle.mask = g_actor_behavior_shoot_obstacle_mask;
}

// The states for the behavior that shoots a destructible object hiding the actor target.
// @retail 0x377da0
void set_actor_behavior_shoot_blocker_mask()
{
	g_actor_behavior_shoot_blocker.mask = g_actor_behavior_shoot_blocker_mask;
}

// The states for the behavior that leaps onto an object blocking access to the actor target.
// @retail 0x377db0
void set_actor_behavior_blocker_leap_mask()
{
	g_actor_behavior_blocker_leap.mask = g_actor_behavior_blocker_leap_mask;
}

// The states for the joint behavior for nearby allies to coordinate leaving cover together.
// @retail 0x377dc0
void set_actor_behavior_cover_regroup_mask()
{
	g_actor_behavior_cover_regroup.mask = g_actor_behavior_cover_regroup_mask;
}

// The states for the behavior that provides covering fire for an ally against a shared target.
// @retail 0x377dd0
void set_actor_behavior_support_ally_mask()
{
	g_actor_behavior_support_ally.mask = g_actor_behavior_support_ally_mask;
}

// The states for the behavior that boards an enemy vehicle to strike or eject the rider.
// @retail 0x377de0
void set_actor_behavior_vehicle_board_mask()
{
	g_actor_behavior_vehicle_board.mask = g_actor_behavior_vehicle_board_mask;
}

// The states for the behavior that keeps an actor at a safe standoff distance from enemy targets.
// @retail 0x377df0
void set_actor_behavior_keep_distance_mask()
{
	g_actor_behavior_keep_distance.mask = g_actor_behavior_prop_spacing_mask;
}

// The states for the trigger that requests a melee smash against a blocking obstacle in reach.
// @retail 0x378560
void set_actor_behavior_smash_obstacle_mask()
{
	g_actor_behavior_smash_obstacle.mask = g_actor_behavior_smash_obstacle_mask;
}

// The states for the trigger that enables aggressive melee pursuit without threat evasion.
// @retail 0x378570
void set_actor_behavior_aggression_mask()
{
	g_actor_behavior_aggression.mask = g_actor_behavior_aggression_mask;
}

// The states for the swarm behavior that scatters creatures away after heavy losses.
// @retail 0x378580
void set_actor_behavior_swarm_scatter_mask()
{
	g_actor_behavior_swarm_scatter.mask = g_actor_behavior_swarm_scatter_mask;
}

// The states for the swarm behavior that drives creatures to rush and leap at the target.
// @retail 0x378590
void set_actor_behavior_swarm_attack_mask()
{
	g_actor_behavior_swarm_attack.mask = g_actor_behavior_swarm_attack_mask;
}

// The states for the swarm behavior that keeps creatures back while an ally fights close by.
// @retail 0x3785a0
void set_actor_behavior_swarm_hold_distance_mask()
{
	g_actor_behavior_swarm_hold_distance.mask = g_actor_behavior_swarm_hold_distance_mask;
}

// The states for the swarm trigger that sends the nearest free creature to claim a dead biped.
// @retail 0x3785b0
void set_actor_behavior_swarm_claim_body_mask()
{
	g_actor_behavior_swarm_claim_body.mask = g_actor_behavior_swarm_claim_body_mask;
}

// The states for the joint behavior where two clump actors approach, face and gesture.
// @retail 0x3785c0
void set_actor_behavior_provoke_ally_mask()
{
	g_actor_behavior_provoke_ally.mask = g_actor_behavior_provoke_ally_mask;
}
