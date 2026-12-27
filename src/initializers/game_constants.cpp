// Constants of the game that only one of its sources defines, by subject: single numbers and the small tables made of them.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include <math.h>

// ---- what is seen

extern float g_visibility_slot_byte_scale, g_fog_default_blend_distance, g_unused_two_thirds, g_camera_maximum_distance,
	g_particle_collision_sweep_fraction;

// Turns a visibility that is kept in a byte into a fraction.
// @retail 0x376310
void set_visibility_slot_byte_scale()
{
	g_visibility_slot_byte_scale = 1.0f / 255.0f;
}

// The distance over which fog fades in, in world units, where a cluster or a sky gives none.
// @retail 0x377110
void set_fog_default_blend_distance()
{
	g_fog_default_blend_distance = 1.0f;
}

// Two thirds. It stands before the distance of the fog, and nothing reads it.
// @retail 0x3770f0
void set_unused_two_thirds()
{
	g_unused_two_thirds = 0.666666687f;
}

// How far a camera may move back from what it follows, in world units.
// @retail 0x3776d0
void set_camera_maximum_distance()
{
	g_camera_maximum_distance = 50000.0f;
}

// A hit of a particle counts within this part of a sweep over twelve steps: one sixth.
// @retail 0x3788f0
void set_particle_collision_sweep_fraction()
{
	g_particle_collision_sweep_fraction = 2.0f / 12.0f;
}

// ---- distances of the ground detail, in world units. The last third of each distance is for fading out

#define k_near_detail 8.0f
#define k_middle_detail 16.0f
#define k_far_detail 24.0f

extern float g_near_detail_fade_start, g_middle_detail_fade_start, g_far_detail_fade_start, g_near_detail_distance,
	g_middle_detail_distance, g_far_detail_distance;

// Where near detail begins to fade.
// @retail 0x376710
void set_near_detail_fade_start()
{
	g_near_detail_fade_start = k_near_detail * 2.0f / 3.0f;
}

// Where middle detail begins to fade.
// @retail 0x376730
void set_middle_detail_fade_start()
{
	g_middle_detail_fade_start = k_middle_detail * 2.0f / 3.0f;
}

// Where far detail begins to fade.
// @retail 0x376750
void set_far_detail_fade_start()
{
	g_far_detail_fade_start = k_far_detail * 2.0f / 3.0f;
}

// The distance up to which near detail is drawn.
// @retail 0x376770
void set_near_detail_distance()
{
	g_near_detail_distance = k_near_detail;
}

// The distance up to which middle detail is drawn.
// @retail 0x376790
void set_middle_detail_distance()
{
	g_middle_detail_distance = k_middle_detail;
}

// The distance up to which far detail is drawn.
// @retail 0x3767b0
void set_far_detail_distance()
{
	g_far_detail_distance = k_far_detail;
}

// by class: near, middle, far
extern float g_placement_fade_start_table[3], g_placement_draw_distance_table[3], g_placement_fade_scale_table[3],
	g_placement_fade_bias_table[3];

// Puts the three distances at which detail begins to fade into a table.
// @retail 0x3767d0
void set_placement_fade_start_table()
{
	g_placement_fade_start_table[0] = g_near_detail_fade_start;
	g_placement_fade_start_table[1] = g_middle_detail_fade_start;
	g_placement_fade_start_table[2] = g_far_detail_fade_start;
}

// Puts the three distances up to which detail is drawn into a table.
// @retail 0x376810
void set_placement_draw_distance_table()
{
	g_placement_draw_distance_table[0] = g_near_detail_distance;
	g_placement_draw_distance_table[1] = g_middle_detail_distance;
	g_placement_draw_distance_table[2] = g_far_detail_distance;
}

// One over the length of the fade. At a distance d the detail is drawn with the strength bias - d * scale.
// @retail 0x376850
void set_placement_fade_scale_table()
{
	g_placement_fade_scale_table[0] = 1.0f / (g_near_detail_distance - g_near_detail_fade_start);
	g_placement_fade_scale_table[1] = 1.0f / (g_middle_detail_distance - g_middle_detail_fade_start);
	g_placement_fade_scale_table[2] = 1.0f / (g_far_detail_distance - g_far_detail_fade_start);
}

// The bias that goes with the scale: the strength is 0 at the end of the fade and 1 at its start.
// @retail 0x3768c0
void set_placement_fade_bias_table()
{
	g_placement_fade_bias_table[0] = g_near_detail_distance / (g_near_detail_distance - g_near_detail_fade_start);
	g_placement_fade_bias_table[1] = g_middle_detail_distance / (g_middle_detail_distance - g_middle_detail_fade_start);
	g_placement_fade_bias_table[2] = g_far_detail_distance / (g_far_detail_distance - g_far_detail_fade_start);
}

// ---- how things move

extern float g_unit_animation_periodic_weight_scale, g_unit_animation_channel_weight_scale, g_havok_minimum_mass_ratio,
	g_character_physics_flight_rest_turn_rate;

// Turns a weight that is kept in a signed byte into a fraction, for periodic animation layers.
// @retail 0x376d30
void set_unit_animation_periodic_weight_scale()
{
	g_unit_animation_periodic_weight_scale = 1.0f / 128.0f;
}

// The same for the weights of animation channels.
// @retail 0x376d50
void set_unit_animation_channel_weight_scale()
{
	g_unit_animation_channel_weight_scale = 1.0f / 128.0f;
}

// The smallest ratio of the masses of two touching bodies, 1 to 16, that needs no scaling.
// @retail 0x377750
void set_havok_minimum_mass_ratio()
{
	g_havok_minimum_mass_ratio = 1.0f / 16.0f;
}

// A flying character that turns slower than this keeps its direction.
// @retail 0x377ed0
void set_character_physics_flight_rest_turn_rate()
{
	g_character_physics_flight_rest_turn_rate = DEGREES(2.0f);
}

// ---- how the actors and the player look around

extern float g_player_look_test_pitch, g_ai_central_cone_angle, g_actor_idle_look_pitch_limit, g_unused_idle_look_angle_1,
	g_unused_idle_look_angle_2, g_actor_idle_look_yaw_range, g_actor_idle_look_pitch_range;

// From this pitch on, scripts count a player as looking up or down.
// @retail 0x3777d0
void set_player_look_test_pitch()
{
	g_player_look_test_pitch = DEGREES(15.0f);
}

// Half the angle of the cone with the central directions that the artificial intelligence samples.
// @retail 0x3785d0
void set_ai_central_cone_angle()
{
	g_ai_central_cone_angle = DEGREES(3.0f);
}

// The greatest pitch of an idle look that is chosen around the direction in which the actor stands.
// @retail 0x378620
void set_actor_idle_look_pitch_limit()
{
	g_actor_idle_look_pitch_limit = DEGREES(10.0f);
}

// An angle among those of the idle looks. Nothing reads it.
// @retail 0x378640
void set_unused_idle_look_angle_1()
{
	g_unused_idle_look_angle_1 = DEGREES(20.0f);
}

// Another one. Nothing reads it.
// @retail 0x378660
void set_unused_idle_look_angle_2()
{
	g_unused_idle_look_angle_2 = DEGREES(20.0f);
}

// How far to each side an idle look may stray from the direction of idle aiming.
// @retail 0x378680
void set_actor_idle_look_yaw_range()
{
	g_actor_idle_look_yaw_range = DEGREES(10.0f);
}

// How far up and down it may stray.
// @retail 0x3786a0
void set_actor_idle_look_pitch_range()
{
	g_actor_idle_look_pitch_range = DEGREES(5.0f);
}

extern float g_ai_outward_ring_angles[2];

// The angles from straight ahead of two rings of directions around that cone.
// @retail 0x3785f0
void set_ai_outward_ring_angles()
{
	g_ai_outward_ring_angles[0] = DEGREES(30.0f);
	g_ai_outward_ring_angles[1] = DEGREES(55.0f);
}

// ---- cosines

#pragma intrinsic(cos)
#define k_two_degrees 0.034906586856492394

extern float g_impact_matching_normal_cosine, g_cosine_of_2_degrees_1, g_cosine_of_2_degrees_2;

// Two contact normals with a greater cosine count as the same impact. The number was surely meant as 45 degrees, but cos takes
// radians: the result is 0.525, the cosine of 58 degrees. As in the original.
// @retail 0x378170
void set_impact_matching_normal_cosine()
{
	g_impact_matching_normal_cosine = (float)cos(45.0);
}

// The cosine of two degrees. Nothing reads it.
// @retail 0x379080
void set_cosine_of_2_degrees_1()
{
	g_cosine_of_2_degrees_1 = (float)cos(k_two_degrees);
}

// The same once more. Nothing reads it.
// @retail 0x379090
void set_cosine_of_2_degrees_2()
{
	g_cosine_of_2_degrees_2 = (float)cos(k_two_degrees);
}

// ---- whole numbers

extern long g_placement_visible_node_count, g_unused_zero;

// No cell of the placed models is visible yet.
// @retail 0x3764e0
void set_placement_visible_node_count()
{
	g_placement_visible_node_count = 0;
}

// A zero among constants of headers. Nothing reads it.
// @retail 0x378880
void set_unused_zero()
{
	g_unused_zero = 0;
}

word __stdcall htons(word port);        // into the byte order of the network
extern word g_online_result_upload_port, g_unused_web_port;

// The port of the server that takes the results of a game.
// @retail 0x376bc0
void set_online_result_upload_port()
{
	g_online_result_upload_port = htons(1000);
}

// The port of web servers. Nothing reads it.
// @retail 0x376be0
void set_unused_web_port()
{
	g_unused_web_port = htons(80);
}

extern "C" dword __stdcall GetCurrentThreadId();
extern dword g_start_thread_id;

// The thread that runs this code. Nothing reads it.
// @retail 0x377ef0
void set_start_thread_id()
{
	g_start_thread_id = GetCurrentThreadId();
}
