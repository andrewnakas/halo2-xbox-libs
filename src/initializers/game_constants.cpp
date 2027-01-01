// Sets constants of the game that only one of its sources defines, by subject: what is seen, how far away placements are drawn, how things
// move, how actors and the player look around, cosines, whole numbers. Begin with the placements: there single numbers are made into
// tables. Each of the others stands for itself, and its comment says what the game does with it.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, see initializers_lib.h.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "win32_functions.h"
#include <math.h>

// ---- what is seen

extern float g_visibility_slot_byte_scale, g_fog_default_blend_distance, g_unused_two_thirds, g_camera_maximum_distance,
	g_particle_collision_sweep_fraction;

// Sets the factor that turns a visibility kept in a byte, 0 to 255, into a fraction from 0 to 1.
// @retail 0x376310
void set_visibility_slot_byte_scale()
{
	g_visibility_slot_byte_scale = 1.0f / 255.0f;
}

// Sets the distance over which fog fades, in world units, where the fog or the sky of a place gives none. A place without fog uses it too.
// @retail 0x377110
void set_fog_default_blend_distance()
{
	g_fog_default_blend_distance = 1.0f;
}

// Sets a constant that nothing reads. In memory it is in front of the distance of the fog.
// @retail 0x3770f0
void set_unused_two_thirds()
{
	g_unused_two_thirds = 2.0f / 3.0f;
}

// Sets how far a camera may be from what it follows, in world units.
// @retail 0x3776d0
void set_camera_maximum_distance()
{
	g_camera_maximum_distance = 50000.0f;
}

// Sets how much of a collision test counts at once. The test follows a line that begins one step behind the particle and is twelve steps
// long; a step is the way that the particle goes in one update. A particle bounces only off what the first two steps meet. If something
// is farther along the line, the game tests again in the next update.
// @retail 0x3788f0
void set_particle_collision_sweep_fraction()
{
	g_particle_collision_sweep_fraction = 2.0f / 12.0f;       // two of the twelve steps
}

// ---- placements: small models and flat pieces that a level repeats in many places (header_constants.cpp has their octree). There are
// three classes of them, near, middle and far detail. Each class is drawn up to a distance of its own, in world units, and fades out over
// the last third of it

enum e_detail_class { _detail_near, _detail_middle, _detail_far, k_detail_class_count };

#define k_near_detail 8.0f
#define k_middle_detail 16.0f
#define k_far_detail 24.0f
#define FADE_START(distance) ((distance) * 2.0f / 3.0f)

extern float g_near_detail_fade_start, g_middle_detail_fade_start, g_far_detail_fade_start, g_near_detail_distance,
	g_middle_detail_distance, g_far_detail_distance;

// Sets the distance at which near detail begins to fade.
// @retail 0x376710
void set_near_detail_fade_start()
{
	g_near_detail_fade_start = FADE_START(k_near_detail);
}

// Sets the distance at which middle detail begins to fade.
// @retail 0x376730
void set_middle_detail_fade_start()
{
	g_middle_detail_fade_start = FADE_START(k_middle_detail);
}

// Sets the distance at which far detail begins to fade.
// @retail 0x376750
void set_far_detail_fade_start()
{
	g_far_detail_fade_start = FADE_START(k_far_detail);
}

// Sets the distance up to which near detail is drawn.
// @retail 0x376770
void set_near_detail_distance()
{
	g_near_detail_distance = k_near_detail;
}

// Sets the distance up to which middle detail is drawn.
// @retail 0x376790
void set_middle_detail_distance()
{
	g_middle_detail_distance = k_middle_detail;
}

// Sets the distance up to which far detail is drawn.
// @retail 0x3767b0
void set_far_detail_distance()
{
	g_far_detail_distance = k_far_detail;
}

// One number for each class.
extern float g_placement_fade_start_table[k_detail_class_count], g_placement_draw_distance_table[k_detail_class_count],
	g_placement_fade_scale_table[k_detail_class_count], g_placement_fade_bias_table[k_detail_class_count];

// Puts the three distances at which detail begins to fade into a table. Nothing reads this table.
// @retail 0x3767d0
void set_placement_fade_start_table()
{
	g_placement_fade_start_table[_detail_near] = g_near_detail_fade_start;
	g_placement_fade_start_table[_detail_middle] = g_middle_detail_fade_start;
	g_placement_fade_start_table[_detail_far] = g_far_detail_fade_start;
}

// Puts the three distances up to which detail is drawn into a table.
// @retail 0x376810
void set_placement_draw_distance_table()
{
	g_placement_draw_distance_table[_detail_near] = g_near_detail_distance;
	g_placement_draw_distance_table[_detail_middle] = g_middle_detail_distance;
	g_placement_draw_distance_table[_detail_far] = g_far_detail_distance;
}

// Sets the scale of the fade for each class: one over the distance over which it fades out. While it fades, a placement that is d units
// away is drawn with the opacity bias - d * scale.
// @retail 0x376850
void set_placement_fade_scale_table()
{
	g_placement_fade_scale_table[_detail_near] = 1.0f / (g_near_detail_distance - g_near_detail_fade_start);
	g_placement_fade_scale_table[_detail_middle] = 1.0f / (g_middle_detail_distance - g_middle_detail_fade_start);
	g_placement_fade_scale_table[_detail_far] = 1.0f / (g_far_detail_distance - g_far_detail_fade_start);
}

// Sets the bias that goes with the scale, for each class: with it the opacity is 1 where the fade starts and 0 where it ends.
// @retail 0x3768c0
void set_placement_fade_bias_table()
{
	g_placement_fade_bias_table[_detail_near] = g_near_detail_distance / (g_near_detail_distance - g_near_detail_fade_start);
	g_placement_fade_bias_table[_detail_middle] = g_middle_detail_distance / (g_middle_detail_distance - g_middle_detail_fade_start);
	g_placement_fade_bias_table[_detail_far] = g_far_detail_distance / (g_far_detail_distance - g_far_detail_fade_start);
}

// ---- how things move

extern float g_unit_animation_periodic_weight_scale, g_unit_animation_channel_weight_scale,
	g_character_physics_flight_rest_turn_rate;      // the game's own sources define these
extern float g_havok_minimum_mass_ratio;      // the game's own sources define it

#define k_animation_weight_scale (1.0f / 128.0f)

// Sets the factor that turns a weight kept in a signed byte, in units of 1/128, into a number: for the animation that moves the lips with a
// sound.
// @retail 0x376d30
void set_unit_animation_periodic_weight_scale()
{
	g_unit_animation_periodic_weight_scale = k_animation_weight_scale;
}

// Sets the same factor for weights kept in unsigned bytes: for the channels, the 13 named poses between which a unit fades.
// @retail 0x376d50
void set_unit_animation_channel_weight_scale()
{
	g_unit_animation_channel_weight_scale = k_animation_weight_scale;
}

// Sets the smallest ratio between the masses of two touching bodies that the physics takes as it is, 1 to 16. If the ratio is smaller, the
// contact makes the light body act as if it were heavier.
// @retail 0x377750
void set_havok_minimum_mass_ratio()
{
	g_havok_minimum_mass_ratio = 1.0f / 16.0f;
}

// Sets the turning speed, in radians a second, below which a flying character that hardly moves keeps its direction.
// @retail 0x377ed0
void set_character_physics_flight_rest_turn_rate()
{
	g_character_physics_flight_rest_turn_rate = DEGREES(2.0f);
}

// ---- how the actors and the player look around

extern float g_player_look_test_pitch, g_ai_central_cone_angle, g_actor_idle_look_pitch_limit, g_unused_idle_look_angle_1,
	g_unused_idle_look_angle_2, g_actor_idle_look_yaw_range, g_actor_idle_look_pitch_range;
extern float g_ai_outward_ring_angles[2];

// Sets the pitch from which on scripts count a player as looking up or down.
// @retail 0x3777d0
void set_player_look_test_pitch()
{
	g_player_look_test_pitch = DEGREES(15.0f);
}

// Sets the angle of a cone around straight ahead, from its axis to its edge. The table of forward directions for the artificial
// intelligence has nine directions in it.
// @retail 0x3785d0
void set_ai_central_cone_angle()
{
	g_ai_central_cone_angle = DEGREES(3.0f);
}

// Sets the angles between straight ahead and two rings around that cone. Another table has eight directions on each ring.
// @retail 0x3785f0
void set_ai_outward_ring_angles()
{
	g_ai_outward_ring_angles[0] = DEGREES(30.0f);
	g_ai_outward_ring_angles[1] = DEGREES(55.0f);
}

// Sets the greatest pitch, up or down, of the direction that an idle actor chooses around the way it faces.
// @retail 0x378620
void set_actor_idle_look_pitch_limit()
{
	g_actor_idle_look_pitch_limit = DEGREES(10.0f);
}

// Sets an angle among those of the idle looks. Nothing reads it.
// @retail 0x378640
void set_unused_idle_look_angle_1()
{
	g_unused_idle_look_angle_1 = DEGREES(20.0f);
}

// Sets a second angle among those of the idle looks. Nothing reads it.
// @retail 0x378660
void set_unused_idle_look_angle_2()
{
	g_unused_idle_look_angle_2 = DEGREES(20.0f);
}

// Sets how far to each side the glance of an idle actor may stray from the direction in which it aims.
// @retail 0x378680
void set_actor_idle_look_yaw_range()
{
	g_actor_idle_look_yaw_range = DEGREES(10.0f);
}

// Sets how far up and down the glance of an idle actor may stray from the direction in which it aims.
// @retail 0x3786a0
void set_actor_idle_look_pitch_range()
{
	g_actor_idle_look_pitch_range = DEGREES(5.0f);
}

// ---- cosines

#pragma intrinsic(cos)
#define k_two_degrees 0.034906586856492394     // in radians; the last digits are those of the original

extern float g_impact_matching_normal_cosine, g_cosine_of_2_degrees_1, g_cosine_of_2_degrees_2;

// Sets the cosine above which the normals of two contacts count as alike: contacts of the same things that lie up to four world units apart
// then belong to one impact. As in the original the number is 45, which was probably meant as degrees, but cos takes radians: the result is
// 0.525, so that the normals may be about 58.3 degrees apart.
// @retail 0x378170
void set_impact_matching_normal_cosine()
{
	g_impact_matching_normal_cosine = (float)cos(45.0);
}

// Sets the cosine of two degrees. Nothing reads it.
// @retail 0x379080
void set_cosine_of_2_degrees_1()
{
	g_cosine_of_2_degrees_1 = (float)cos(k_two_degrees);
}

// Sets a second copy of the cosine of two degrees. Nothing reads it.
// @retail 0x379090
void set_cosine_of_2_degrees_2()
{
	g_cosine_of_2_degrees_2 = (float)cos(k_two_degrees);
}

// ---- whole numbers

extern long g_placement_visible_node_count, g_unused_zero;

// Sets how many leaves of the octree of the placements can be seen: none yet.
// @retail 0x3764e0
void set_placement_visible_node_count()
{
	g_placement_visible_node_count = 0;
}

// Sets a zero that is among constants of headers. Nothing reads it.
// @retail 0x378880
void set_unused_zero()
{
	g_unused_zero = 0;
}

extern "C" word __stdcall htons(word port);        // changes a number into the byte order of the network, the high byte first
extern word g_online_result_upload_port, g_unused_web_port;

#define k_result_upload_port 1000
#define k_web_port 80

// Sets the port of the server that takes the results of a game.
// @retail 0x376bc0
void set_online_result_upload_port()
{
	g_online_result_upload_port = htons(k_result_upload_port);
}

// Sets the port of web servers. Nothing reads it.
// @retail 0x376be0
void set_unused_web_port()
{
	g_unused_web_port = htons(k_web_port);
}

extern dword g_start_thread_id;

// Notes the thread that runs this code. Nothing reads it.
// @retail 0x377ef0
void set_start_thread_id()
{
	g_start_thread_id = GetCurrentThreadId();
}
