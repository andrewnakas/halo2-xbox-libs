// Call independent initializers directly. The game owns the order of constructors and the objects they build.
#include <assert.h>
#include "xl.h"

float g_view_default_horizontal_fov, g_camera_default_fov, g_camera_minimum_fov, g_camera_maximum_fov;
float g_first_person_camera_minimum_fov, g_first_person_camera_maximum_fov;
float g_placement_full_turn_radians, g_angle_wrap_period, g_angle_wrap_limit, g_vector_half_turn_radians;
float g_vector_full_turn_radians, g_polygon2d_full_turn_radians, g_sound_delay_per_unit;
float g_placement_octree_leaf_radius, g_placement_octree_search_radius;
float g_placement_draw_distance_table[3], g_placement_fade_scale_table[3], g_placement_fade_bias_table[3];
float g_visibility_slot_byte_scale, g_particle_collision_sweep_fraction;

#define SET(name) do { extern void set_##name(); set_##name(); } while (0)
#define CHECK_FLOAT(name, expected) do { \
	extern float g_##name; g_##name = -50; SET(name); \
	assert(fabs(g_##name - (expected)) < 0.000001); \
} while (0)

// Every view uses the same three horizontal angles in radians.
static void angles()
{
	const double degree = acos(-1.) / 180;
#define VIEW(a, b, c) CHECK_FLOAT(a, 70 * degree); CHECK_FLOAT(b, degree); CHECK_FLOAT(c, 110 * degree)
#define COPY(i) VIEW(default_fov_##i, minimum_fov_##i, maximum_fov_##i)
	VIEW(view_default_horizontal_fov, minimum_fov_1, maximum_fov_1);
	COPY(2); COPY(3); COPY(4); COPY(5); COPY(6); COPY(7); COPY(8); COPY(9); COPY(10);
	COPY(11); COPY(12); COPY(13); COPY(14); COPY(15); COPY(16);
	VIEW(camera_default_fov, camera_minimum_fov, camera_maximum_fov);
	COPY(18); COPY(19); COPY(20); COPY(21); COPY(22); COPY(23); COPY(24); COPY(25);
	COPY(26); COPY(27); COPY(28); COPY(29); COPY(30); COPY(31);
	VIEW(default_fov_32, first_person_camera_minimum_fov, first_person_camera_maximum_fov);
	COPY(33); COPY(34); COPY(35); COPY(36); COPY(37); COPY(38); COPY(39); COPY(40);
	CHECK_FLOAT(placement_full_turn_radians, 360 * degree);
	CHECK_FLOAT(angle_wrap_period, 360 * degree);
	CHECK_FLOAT(angle_wrap_limit, 180 * degree);
	CHECK_FLOAT(vector_half_turn_radians, 180 * degree);
	CHECK_FLOAT(vector_full_turn_radians, 360 * degree);
	CHECK_FLOAT(polygon2d_full_turn_radians, 360 * degree);
	CHECK_FLOAT(quarter_turn, 90 * degree);
}

// A leaf is eight units across. Detail fades linearly from full strength to zero over the last third of its range.
static void placements()
{
#define LEAF(i) CHECK_FLOAT(octree_leaf_radius_##i, 4); CHECK_FLOAT(octree_leaf_scale_##i, 0.125); \
	CHECK_FLOAT(octree_leaf_half_face_diagonal_##i, sqrt(32.))
	LEAF(1); LEAF(2); LEAF(4); LEAF(5); LEAF(6); LEAF(7); LEAF(8); LEAF(9); LEAF(10); LEAF(11);
	CHECK_FLOAT(placement_octree_leaf_radius, 4);
	CHECK_FLOAT(octree_leaf_scale_3, 0.125);
	CHECK_FLOAT(octree_leaf_half_face_diagonal_3, sqrt(32.));
	CHECK_FLOAT(placement_octree_search_radius, 40);
	CHECK_FLOAT(sound_delay_per_unit, 3048. / 340);
	CHECK_FLOAT(visibility_slot_byte_scale, 1. / 255);
	CHECK_FLOAT(particle_collision_sweep_fraction, 1. / 6);
	SET(near_detail_distance);
	SET(middle_detail_distance);
	SET(far_detail_distance);
	SET(near_detail_fade_start);
	SET(middle_detail_fade_start);
	SET(far_detail_fade_start);
	SET(placement_draw_distance_table);
	SET(placement_fade_start_table);
	SET(placement_fade_scale_table);
	SET(placement_fade_bias_table);
	extern float g_placement_fade_start_table[3];
	for (int i = 0; i < 3; ++i)
	{
		const double end = (i + 1) * 8, start = end * 2 / 3;
		const double scale = g_placement_fade_scale_table[i], bias = g_placement_fade_bias_table[i];
		assert(g_placement_draw_distance_table[i] == end && fabs(g_placement_fade_start_table[i] - start) < 1e-6);
		assert(fabs(bias - scale * start - 1) < 1e-6 && fabs(bias - scale * end) < 1e-6);
	}
}

struct s_point { float x, y, z; };
extern s_point g_icosahedron_corners[12];

// A regular icosahedron with edge length two has five neighbors at distance two from every corner.
static void corners()
{
	const double ratio = (1 + sqrt(5.)) / 2;
	CHECK_FLOAT(golden_ratio_1, ratio);
	CHECK_FLOAT(golden_ratio_1_again, ratio);
	CHECK_FLOAT(golden_ratio_2, ratio);
	CHECK_FLOAT(golden_ratio_2_again, ratio);
	SET(icosahedron_corners);
	for (auto a : g_icosahedron_corners)
	{
		int neighbors = 0;
		for (auto b : g_icosahedron_corners)
		{
			double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
			neighbors += fabs(x*x + y*y + z*z - 4) < 1e-6;
		}
		assert(neighbors == 5);
	}
}

struct s_numbered_record { long number, unused_4, unused_8; };
extern s_numbered_record g_numbered_records[4];
extern long g_next_record_number;
struct s_bounds3d { float x0, x1, y0, y1, z0, z1; } g_math_empty_bounds;
struct s_voice_channel { bool active; byte pending_speech[0x16f]; };
struct s_voice_channels { bool initialized; byte pad_1[3]; s_voice_channel channels[16]; } g_voice_channels;
void construct_voice_channels();
void *g_inactive_mode, *g_loopback_mode, *g_chat_mode, *g_mail_mode, *g_voice_processing_mode_table[4];

// Each call consumes four consecutive numbers and preserves the other two fields of each record.
static void records()
{
	long start = 731;
	g_next_record_number = start;
	for (auto &row : g_numbered_records)
		row = { 93, 84, 75 };
	for (int pass = 0; pass < 2; ++pass)
	{
		SET(numbered_records);
		for (auto row : g_numbered_records)
			assert(row.number == start++ && row.unused_4 == 84 && row.unused_8 == 75);
		assert(g_next_record_number == start);
	}
}

// Empty bounds must accept any finite first point as both minimum and maximum.
static void bounds()
{
	SET(math_empty_bounds);
	auto b = g_math_empty_bounds;
	assert(b.x0 == FLT_MAX && b.y0 == FLT_MAX && b.z0 == FLT_MAX);
	assert(b.x1 == -FLT_MAX && b.y1 == -FLT_MAX && b.z1 == -FLT_MAX);
}

// Every channel starts closed. Each mode keeps its own full address.
static void voices()
{
	memset(&g_voice_channels, 1, sizeof(g_voice_channels));
	construct_voice_channels();
	assert(!g_voice_channels.initialized);
	for (auto &channel : g_voice_channels.channels)
		assert(!channel.active && channel.pending_speech[0] == 1);

	int modes[4];
	g_inactive_mode = modes;
	g_loopback_mode = modes + 1;
	g_chat_mode = modes + 2;
	g_mail_mode = modes + 3;
	SET(voice_processing_mode_table);
	for (int i = 0; i < 4; ++i)
		assert(g_voice_processing_mode_table[i] == modes + i);
}

struct s_camera_axis_defaults
{
	long indices[3];
	float scale, initial_value, minimum, maximum;
	bool enabled;
} g_camera_axis_defaults_table[4];

// The axes start centered and unbounded. The first axis keeps its existing input settings.
static void axes()
{
	for (auto &axis : g_camera_axis_defaults_table)
	{
		axis.scale = 9;
		axis.initial_value = 12;
		axis.enabled = &axis == g_camera_axis_defaults_table + 1;
	}
	SET(camera_axis_defaults_table);
	for (int i = 0; i < 4; i++)
	{
		auto a = g_camera_axis_defaults_table[i];
		assert(a.minimum == -FLT_MAX && a.maximum == FLT_MAX && a.enabled == (i != 1));
		assert(a.scale == (i ? 0.075f : 9) && a.initial_value == (i ? 0 : 12));
		if (i)
			assert(a.indices[2] == -1);
	}
}

struct s_actor_behavior_header { short index, kind; long mask; };
// docs/words/initializers.txt names the masks separately from the behaviors.
// Peek and cover, the two postcombat groups and the two vehicle entry triggers share masks.
#define BEHAVIORS(X) \
	X(default, default) \
	X(rally_group, rally) \
	X(dive_trigger, dive_trigger) \
	X(avoid_threat, avoid_threat) \
	X(driver_evasion, driver_evasion) \
	X(melee, melee) \
	X(leap_melee, leap_melee) \
	X(vehicle_ram, vehicle_ram) \
	X(vehicle_charging, vehicle_charge) \
	X(peek, cover) \
	X(cover, cover) \
	X(vehicle_reposition, vehicle_reposition) \
	X(rally_range, rally_range_trigger) \
	X(rally_attention, rally_attention_trigger) \
	X(joint_rally, joint_rally) \
	X(retreat_wait, retreat_wait) \
	X(crouch_trigger, crouch_trigger) \
	X(vehicle_grenade, vehicle_grenade_trigger) \
	X(infantry_grenade, infantry_grenade_trigger) \
	X(evade_trigger, evade_trigger) \
	X(combat, combat) \
	X(ranged_attack, ranged_attack) \
	X(retreat, retreat) \
	X(follow_leader, follow) \
	X(formation, formation) \
	X(standby, standby) \
	X(track_target, tracking) \
	X(enemy_body, enemy_body) \
	X(ally_body, ally_body) \
	X(postcombat, postcombat) \
	X(postcombat_allies, postcombat) \
	X(inspect_trigger, inspect_trigger) \
	X(grenade_probe, grenade_probe_trigger) \
	X(joint_search, joint_search) \
	X(retreat_overheat, retreat_overheat_trigger) \
	X(retreat_outmatched, retreat_outmatched_trigger) \
	X(retreat_pressure, retreat_pressure_trigger) \
	X(retreat_shield, retreat_shield_trigger) \
	X(retreat_proximity, retreat_proximity_trigger) \
	X(retreat_rally, retreat_rally_trigger) \
	X(retreat_group, retreat_group) \
	X(target_search, search) \
	X(after_search, after_search) \
	X(share_sightings, share_sightings) \
	X(search_area, search_area) \
	X(cover_melee, cover_melee_trigger) \
	X(cover_vehicle, cover_vehicle_trigger) \
	X(cover_pressure, cover_pressure_trigger) \
	X(cover_rear, cover_rear_trigger) \
	X(cover_group, cover_group) \
	X(impulse_reaction, impulse) \
	X(suppressive_fire, suppress) \
	X(stalk, stalk) \
	X(inspect, inspect) \
	X(vehicle_crouch, vehicle_crouch_trigger) \
	X(player_vehicle, vehicle_entry_trigger) \
	X(vehicle_reentry, vehicle_entry_trigger) \
	X(vehicle_seek, vehicle_seek_trigger) \
	X(vehicle_enter, vehicle_enter) \
	X(vehicle_exit, vehicle_exit_trigger) \
	X(vehicle_escape, vehicle_escape_trigger) \
	X(vehicle_combat, vehicle_combat) \
	X(wait, wait) \
	X(vehicle_flip, vehicle_flip) \
	X(shoot_obstacle, shoot_obstacle) \
	X(shoot_blocker, shoot_blocker) \
	X(blocker_leap, blocker_leap) \
	X(cover_regroup, cover_regroup) \
	X(support_ally, support_ally) \
	X(vehicle_board, vehicle_board) \
	X(close_approach, close_approach) \
	X(smash_obstacle, smash_obstacle) \
	X(aggression, aggression) \
	X(swarm_scatter, swarm_scatter) \
	X(swarm_attack, swarm_attack) \
	X(swarm_hold_distance, swarm_hold_distance) \
	X(swarm_claim_body, swarm_claim_body) \
	X(provoke_ally, provoke_ally)
#define DECLARE(name, source) \
	s_actor_behavior_header g_actor_behavior_##name = { 7, 1, 0 }; \
	void set_actor_behavior_##name##_mask();
BEHAVIORS(DECLARE)
#undef DECLARE
long g_actor_behavior_default_mask, g_actor_behavior_rally_mask, g_actor_behavior_dive_trigger_mask;
long g_actor_behavior_avoid_threat_mask, g_actor_behavior_driver_evasion_mask, g_actor_behavior_melee_mask;
long g_actor_behavior_leap_melee_mask, g_actor_behavior_vehicle_ram_mask, g_actor_behavior_vehicle_charge_mask;
long g_actor_behavior_cover_mask, g_actor_behavior_vehicle_reposition_mask, g_actor_behavior_rally_range_trigger_mask;
long g_actor_behavior_rally_attention_trigger_mask, g_actor_behavior_joint_rally_mask, g_actor_behavior_retreat_wait_mask;
long g_actor_behavior_crouch_trigger_mask, g_actor_behavior_vehicle_grenade_trigger_mask, g_actor_behavior_infantry_grenade_trigger_mask;
long g_actor_behavior_evade_trigger_mask, g_actor_behavior_combat_mask, g_actor_behavior_ranged_attack_mask;
long g_actor_behavior_retreat_mask, g_actor_behavior_follow_mask, g_actor_behavior_formation_mask;
long g_actor_behavior_standby_mask, g_actor_behavior_tracking_mask, g_actor_behavior_enemy_body_mask;
long g_actor_behavior_ally_body_mask, g_actor_behavior_postcombat_mask, g_actor_behavior_inspect_trigger_mask;
long g_actor_behavior_grenade_probe_trigger_mask, g_actor_behavior_joint_search_mask, g_actor_behavior_retreat_overheat_trigger_mask;
long g_actor_behavior_retreat_outmatched_trigger_mask, g_actor_behavior_retreat_pressure_trigger_mask, g_actor_behavior_retreat_shield_trigger_mask;
long g_actor_behavior_retreat_proximity_trigger_mask, g_actor_behavior_retreat_rally_trigger_mask, g_actor_behavior_retreat_group_mask;
long g_actor_behavior_search_mask, g_actor_behavior_after_search_mask, g_actor_behavior_share_sightings_mask;
long g_actor_behavior_search_area_mask, g_actor_behavior_cover_melee_trigger_mask, g_actor_behavior_cover_vehicle_trigger_mask;
long g_actor_behavior_cover_pressure_trigger_mask, g_actor_behavior_cover_rear_trigger_mask, g_actor_behavior_cover_group_mask;
long g_actor_behavior_impulse_mask, g_actor_behavior_suppress_mask, g_actor_behavior_stalk_mask;
long g_actor_behavior_inspect_mask, g_actor_behavior_vehicle_crouch_trigger_mask, g_actor_behavior_vehicle_entry_trigger_mask;
long g_actor_behavior_vehicle_seek_trigger_mask, g_actor_behavior_vehicle_enter_mask, g_actor_behavior_vehicle_exit_trigger_mask;
long g_actor_behavior_vehicle_escape_trigger_mask, g_actor_behavior_vehicle_combat_mask, g_actor_behavior_wait_mask;
long g_actor_behavior_vehicle_flip_mask, g_actor_behavior_shoot_obstacle_mask, g_actor_behavior_shoot_blocker_mask;
long g_actor_behavior_blocker_leap_mask, g_actor_behavior_cover_regroup_mask, g_actor_behavior_support_ally_mask;
long g_actor_behavior_vehicle_board_mask, g_actor_behavior_close_approach_mask, g_actor_behavior_smash_obstacle_mask;
long g_actor_behavior_aggression_mask, g_actor_behavior_swarm_scatter_mask, g_actor_behavior_swarm_attack_mask;
long g_actor_behavior_swarm_hold_distance_mask, g_actor_behavior_swarm_claim_body_mask, g_actor_behavior_provoke_ally_mask;

static void behaviors()
{
	long bits = 0x400;
#define GIVE(name, source) g_actor_behavior_##source##_mask = ++bits;
	BEHAVIORS(GIVE)
#undef GIVE
#define CHECK(name, source) \
	set_actor_behavior_##name##_mask(); \
	assert(g_actor_behavior_##name.mask == g_actor_behavior_##source##_mask); \
	assert(g_actor_behavior_##name.index == 7 && g_actor_behavior_##name.kind == 1);
	BEHAVIORS(CHECK)
#undef CHECK
}

// Each row needs the constructor for its kind. Both scoreboards have room for 16 rows.
struct s_postgame_player { byte player_row[0x114]; } g_postgame_players[16];
struct s_postgame_team { byte team_row[0x84]; } g_postgame_teams[16];
void postgame_player_constructor() {}
void postgame_team_constructor() {}
void construct_postgame_players();
void construct_postgame_teams();
static int calls;

// Both scoreboards must request their own row constructor.
static void rows()
{
	construct_postgame_players();
	construct_postgame_teams();
	assert(calls == 2);
}

void vector_constructor_iterator(void *rows, long size, long count, void (*constructor)())
{
	assert(count == 16);
	if (!calls++)
		assert(rows == g_postgame_players && size == 0x114 && constructor == postgame_player_constructor);
	else
		assert(rows == g_postgame_teams && size == 0x84 && constructor == postgame_team_constructor);
}

struct c_data_allocator
{
	virtual void *allocate(long size) = 0;
	virtual void deallocate(void *block) = 0;
};
struct s_hash_table { byte table_header[0x34]; c_data_allocator *allocator; };
s_hash_table *g_transparent_plane_table;
void construct_transparent_plane_table();
void destroy_transparent_plane_table();

void (*cleanup)();
extern "C" int title_atexit(void (*function)())
{
	cleanup = function;
	return 0;
}

// The registered destructor returns a table to its allocator exactly once. There is nothing to return for a null table.
static void objects()
{
	struct allocator : c_data_allocator
	{
		int returns = 0;
		void *allocate(long) override { abort(); }
		void deallocate(void *block) override { assert(block == g_transparent_plane_table); ++returns; }
	} owner;
	s_hash_table table = { {}, &owner };
	construct_transparent_plane_table();
	assert(cleanup == destroy_transparent_plane_table);
	cleanup();
	assert(owner.returns == 0);
	g_transparent_plane_table = &table;
	cleanup();
	assert(owner.returns == 1);
	g_transparent_plane_table = 0;
}


// Each entity registers its own exit routine. Weapons return to the item table on destruction.
struct s_virtual_object { const void *const *methods; };
#define ENTITIES(X) \
	X(slayer_globals, slayer_globals) \
	X(ctf_globals, ctf_globals) \
	X(oddball_globals, oddball_globals) \
	X(king_globals, king_globals) \
	X(territories_globals, territories_globals) \
	X(juggernaut_globals, juggernaut_globals) \
	X(game_engine_player, game_engine_player) \
	X(statborg, statborg) \
	X(breakable_surface_group, breakable_surface_group) \
	X(unit, unit) \
	X(item, item) \
	X(generic, generic) \
	X(vehicle, vehicle) \
	X(projectile, projectile) \
	X(weapon, item) \
	X(turret, turret) \
	X(device, device)
#define DECLARE(name, base) \
	s_virtual_object g_simulation_entity_##name; \
	extern const void *const g_simulation_entity_##name##_methods[] = { &g_simulation_entity_##name }; \
	void construct_simulation_entity_##name(); \
	void destroy_simulation_entity_##name();
ENTITIES(DECLARE)
#undef DECLARE

static void entities()
{
#define CHECK(name, base) \
	cleanup = 0; \
	construct_simulation_entity_##name(); \
	assert(cleanup == destroy_simulation_entity_##name); \
	cleanup(); \
	assert(g_simulation_entity_##name.methods == g_simulation_entity_##base##_methods);
	ENTITIES(CHECK)
#undef CHECK
}

s_hash_table *g_font_glyph_lookup_table, *g_firing_position_owners;
static void registrations()
{
#define CHECK(name) do { \
	extern void construct_##name(), destroy_##name(); \
	cleanup = 0; construct_##name(); assert(cleanup == destroy_##name); cleanup(); \
} while (0)
	CHECK(font_glyph_lookup_table);
	CHECK(firing_position_owners);
	CHECK(unknown_object_1);
	CHECK(unknown_object_2);
	CHECK(unknown_object_3);
	CHECK(unknown_object_4);
	CHECK(unknown_object_5);
#undef CHECK
}

float g_unit_animation_channel_weight_scale, g_unit_animation_periodic_weight_scale, g_havok_minimum_mass_ratio;
float g_character_physics_flight_rest_turn_rate, g_player_look_test_pitch, g_ai_central_cone_angle, g_ai_outward_ring_angles[2];
float g_actor_idle_look_pitch_limit, g_actor_idle_look_yaw_range, g_actor_idle_look_pitch_range, g_impact_matching_normal_cosine;
float g_camera_maximum_distance, g_fog_default_blend_distance;
long g_placement_visible_node_count = 101;
extern long g_unused_zero;
extern dword g_start_thread_id;
extern "C" dword GetCurrentThreadId() { return 87; }
extern "C" word title_htons(word port) { return port << 8 | port >> 8; }
extern word g_unused_web_port;
word g_online_result_upload_port;

static void units()
{
	const double degree = acos(-1.) / 180;
	CHECK_FLOAT(half_turn_3, 180 * degree);
	CHECK_FLOAT(half_turn_4, 180 * degree);
	CHECK_FLOAT(half_turn_5, 180 * degree);
	CHECK_FLOAT(full_turn_4, 360 * degree);
	CHECK_FLOAT(full_turn_5, 360 * degree);
	CHECK_FLOAT(full_turn_6, 360 * degree);
#define RADIUS(i) CHECK_FLOAT(octree_search_radius_##i, 40)
	RADIUS(1); RADIUS(2); RADIUS(4); RADIUS(6); RADIUS(7); RADIUS(8); RADIUS(9); RADIUS(10); RADIUS(11);
#define DELAY(i) CHECK_FLOAT(sound_delay_per_unit_##i, 3048. / 340)
	DELAY(2); DELAY(3); DELAY(4); DELAY(5); DELAY(6);
	CHECK_FLOAT(unit_animation_channel_weight_scale, 1. / 128);
	CHECK_FLOAT(unit_animation_periodic_weight_scale, 1. / 128);
	CHECK_FLOAT(havok_minimum_mass_ratio, 1. / 16);
	CHECK_FLOAT(unused_two_thirds, 2. / 3);
	CHECK_FLOAT(character_physics_flight_rest_turn_rate, 2 * degree);
	CHECK_FLOAT(player_look_test_pitch, 15 * degree);
	CHECK_FLOAT(ai_central_cone_angle, 3 * degree);
	CHECK_FLOAT(actor_idle_look_pitch_limit, 10 * degree);
	CHECK_FLOAT(actor_idle_look_yaw_range, 10 * degree);
	CHECK_FLOAT(actor_idle_look_pitch_range, 5 * degree);
	CHECK_FLOAT(unused_idle_look_angle_1, 20 * degree);
	CHECK_FLOAT(unused_idle_look_angle_2, 20 * degree);
	CHECK_FLOAT(cosine_of_2_degrees_1, cos(2 * degree));
	CHECK_FLOAT(cosine_of_2_degrees_2, cos(2 * degree));
	CHECK_FLOAT(impact_matching_normal_cosine, cos(45.)); // radians, as in SLIPS_OF_THE_ORIGINAL
	SET(ai_outward_ring_angles);
	assert(fabs(g_ai_outward_ring_angles[0] - 30 * degree) < 1e-6 && fabs(g_ai_outward_ring_angles[1] - 55 * degree) < 1e-6);
	g_unused_zero = 100;
	SET(unused_zero);
	SET(placement_visible_node_count);
	SET(start_thread_id);
	SET(unused_web_port);
	SET(online_result_upload_port);
	assert(!g_unused_zero && !g_placement_visible_node_count && g_start_thread_id == 87);
	assert(g_unused_web_port == 0x5000 && g_online_result_upload_port != 0);
	SET(camera_maximum_distance);
	SET(fog_default_blend_distance);
	assert(g_camera_maximum_distance > 0 && g_fog_default_blend_distance > 0);
}

struct s_game_engine { int id; } engines[6];
s_game_engine *g_game_engine_ctf_assault = engines, *g_kill_scoring_mode_engine = engines + 1, *g_ball_possession_mode_engine = engines + 2;
s_game_engine *g_game_engine_hill = engines + 3, *g_juggernaut_game_engine = engines + 4, *g_territories_mode_engine = engines + 5;
s_game_engine *g_game_engine_table[11];

short g_havok_default_material_index = 71;
struct s_material_response
{
	word flags, response;
	dword effect[2], reserved;
	short material, padding;
	word alternative, conditions;
	float chance, limits[4];
	dword secondary[2], scale;
	float noise[2];
	dword other[2];
	float friction[4];
} g_projectile_impact_fallback;
void construct_projectile_impact_fallback();

static void tables()
{
	SET(game_engine_table);
	int slots[] = { 1, 2, 3, 4, 7, 8 };
	for (int i = 0; i < 6; i++)
		assert(g_game_engine_table[slots[i]] == engines + i);
	assert(g_game_engine_table[9] == engines);

	// Default material, detonation, no secondary response, effects, noise or friction.
	auto &hit = g_projectile_impact_fallback;
	memset(&hit, 0x55, sizeof(hit));
	construct_projectile_impact_fallback();
	assert(!hit.flags && !hit.response && !hit.alternative && hit.material == 71);
	assert(!hit.conditions && !hit.chance && !hit.noise[0] && !hit.noise[1]);
	assert(!hit.reserved && !hit.padding);
	for (float f : hit.friction)
		assert(!f);
	for (float limit : hit.limits)
		assert(!limit);
	assert(hit.effect[1] == ~0u && hit.secondary[1] == ~0u && hit.other[1] == ~0u);
}

void physics();

int main()
{
	units();
	entities();
	registrations();
	tables();
	physics();
	angles();
	placements();
	corners();
	records();
	bounds();
	voices();
	axes();
	behaviors();
	rows();
	objects();
	puts("checked");
}
