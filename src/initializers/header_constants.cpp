// Constants of the game that the executable has more than once, because a header defines them for each source that includes it or because
// several sources define the same: the octree of the placed models, turns in radians, the delay of sound, the golden ratio. Those of the
// field of view stand in field_of_view.cpp. Most copies are never read; those that the game reads have the name that it gives them, the
// others have a number.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

// ---- the octree of the placed models, 11 copies, in world units; the fifth has no search radius.
// Its leaves are cubes; half of a cube's edge is called its radius

#define k_octree_leaf_radius 4.0f
#define k_octree_search_radius 40.0f          // around the camera
#define k_square_root_of_2 1.41421354f

extern float g_octree_leaf_radius_1, g_octree_leaf_scale_1, g_octree_leaf_diagonal_1, g_octree_search_radius_1;
extern float g_octree_leaf_radius_2, g_octree_leaf_scale_2, g_octree_leaf_diagonal_2, g_octree_search_radius_2;
extern float g_placement_octree_leaf_radius, g_octree_leaf_scale_3, g_octree_leaf_diagonal_3, g_placement_octree_search_radius;
extern float g_octree_leaf_radius_4, g_octree_leaf_scale_4, g_octree_leaf_diagonal_4, g_octree_search_radius_4;
extern float g_octree_leaf_radius_5, g_octree_leaf_scale_5, g_octree_leaf_diagonal_5;
extern float g_octree_leaf_radius_6, g_octree_leaf_scale_6, g_octree_leaf_diagonal_6, g_octree_search_radius_6;
extern float g_octree_leaf_radius_7, g_octree_leaf_scale_7, g_octree_leaf_diagonal_7, g_octree_search_radius_7;
extern float g_octree_leaf_radius_8, g_octree_leaf_scale_8, g_octree_leaf_diagonal_8, g_octree_search_radius_8;
extern float g_octree_leaf_radius_9, g_octree_leaf_scale_9, g_octree_leaf_diagonal_9, g_octree_search_radius_9;
extern float g_octree_leaf_radius_10, g_octree_leaf_scale_10, g_octree_leaf_diagonal_10, g_octree_search_radius_10;
extern float g_octree_leaf_radius_11, g_octree_leaf_scale_11, g_octree_leaf_diagonal_11, g_octree_search_radius_11;

// Copy 1 of half the edge of a leaf.
// @retail 0x376330
void set_octree_leaf_radius_1()
{
	g_octree_leaf_radius_1 = k_octree_leaf_radius;
}

// Copy 1 of one over the edge of a leaf.
// @retail 0x376350
void set_octree_leaf_scale_1()
{
	g_octree_leaf_scale_1 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 1 of half the diagonal of a face.
// @retail 0x376370
void set_octree_leaf_diagonal_1()
{
	g_octree_leaf_diagonal_1 = g_octree_leaf_radius_1 * k_square_root_of_2;
}

// Copy 1 of the search radius.
// @retail 0x376390
void set_octree_search_radius_1()
{
	g_octree_search_radius_1 = k_octree_search_radius;
}

// Copy 2 of half the edge of a leaf.
// @retail 0x376460
void set_octree_leaf_radius_2()
{
	g_octree_leaf_radius_2 = k_octree_leaf_radius;
}

// Copy 2 of one over the edge of a leaf.
// @retail 0x376480
void set_octree_leaf_scale_2()
{
	g_octree_leaf_scale_2 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 2 of half the diagonal of a face.
// @retail 0x3764a0
void set_octree_leaf_diagonal_2()
{
	g_octree_leaf_diagonal_2 = g_octree_leaf_radius_2 * k_square_root_of_2;
}

// Copy 2 of the search radius.
// @retail 0x3764c0
void set_octree_search_radius_2()
{
	g_octree_search_radius_2 = k_octree_search_radius;
}

// Copy 3 of half the edge of a leaf: the one that the search reads.
// @retail 0x376550
void set_placement_octree_leaf_radius()
{
	g_placement_octree_leaf_radius = k_octree_leaf_radius;
}

// Copy 3 of one over the edge of a leaf.
// @retail 0x376570
void set_octree_leaf_scale_3()
{
	g_octree_leaf_scale_3 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 3 of half the diagonal of a face.
// @retail 0x376590
void set_octree_leaf_diagonal_3()
{
	g_octree_leaf_diagonal_3 = g_placement_octree_leaf_radius * k_square_root_of_2;
}

// Copy 3 of the search radius: the one that the search reads.
// @retail 0x3765b0
void set_placement_octree_search_radius()
{
	g_placement_octree_search_radius = k_octree_search_radius;
}

// Copy 4 of half the edge of a leaf.
// @retail 0x376630
void set_octree_leaf_radius_4()
{
	g_octree_leaf_radius_4 = k_octree_leaf_radius;
}

// Copy 4 of one over the edge of a leaf.
// @retail 0x376650
void set_octree_leaf_scale_4()
{
	g_octree_leaf_scale_4 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 4 of half the diagonal of a face.
// @retail 0x376670
void set_octree_leaf_diagonal_4()
{
	g_octree_leaf_diagonal_4 = g_octree_leaf_radius_4 * k_square_root_of_2;
}

// Copy 4 of the search radius.
// @retail 0x376690
void set_octree_search_radius_4()
{
	g_octree_search_radius_4 = k_octree_search_radius;
}

// Copy 5 of half the edge of a leaf.
// @retail 0x3766b0
void set_octree_leaf_radius_5()
{
	g_octree_leaf_radius_5 = k_octree_leaf_radius;
}

// Copy 5 of one over the edge of a leaf.
// @retail 0x3766d0
void set_octree_leaf_scale_5()
{
	g_octree_leaf_scale_5 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 5 of half the diagonal of a face.
// @retail 0x3766f0
void set_octree_leaf_diagonal_5()
{
	g_octree_leaf_diagonal_5 = g_octree_leaf_radius_5 * k_square_root_of_2;
}

// Copy 6 of half the edge of a leaf.
// @retail 0x376920
void set_octree_leaf_radius_6()
{
	g_octree_leaf_radius_6 = k_octree_leaf_radius;
}

// Copy 6 of one over the edge of a leaf.
// @retail 0x376940
void set_octree_leaf_scale_6()
{
	g_octree_leaf_scale_6 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 6 of half the diagonal of a face.
// @retail 0x376960
void set_octree_leaf_diagonal_6()
{
	g_octree_leaf_diagonal_6 = g_octree_leaf_radius_6 * k_square_root_of_2;
}

// Copy 6 of the search radius.
// @retail 0x376980
void set_octree_search_radius_6()
{
	g_octree_search_radius_6 = k_octree_search_radius;
}

// Copy 7 of half the edge of a leaf.
// @retail 0x376f90
void set_octree_leaf_radius_7()
{
	g_octree_leaf_radius_7 = k_octree_leaf_radius;
}

// Copy 7 of one over the edge of a leaf.
// @retail 0x376fb0
void set_octree_leaf_scale_7()
{
	g_octree_leaf_scale_7 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 7 of half the diagonal of a face.
// @retail 0x376fd0
void set_octree_leaf_diagonal_7()
{
	g_octree_leaf_diagonal_7 = g_octree_leaf_radius_7 * k_square_root_of_2;
}

// Copy 7 of the search radius.
// @retail 0x376ff0
void set_octree_search_radius_7()
{
	g_octree_search_radius_7 = k_octree_search_radius;
}

// Copy 8 of half the edge of a leaf.
// @retail 0x377150
void set_octree_leaf_radius_8()
{
	g_octree_leaf_radius_8 = k_octree_leaf_radius;
}

// Copy 8 of one over the edge of a leaf.
// @retail 0x377170
void set_octree_leaf_scale_8()
{
	g_octree_leaf_scale_8 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 8 of half the diagonal of a face.
// @retail 0x377190
void set_octree_leaf_diagonal_8()
{
	g_octree_leaf_diagonal_8 = g_octree_leaf_radius_8 * k_square_root_of_2;
}

// Copy 8 of the search radius.
// @retail 0x3771b0
void set_octree_search_radius_8()
{
	g_octree_search_radius_8 = k_octree_search_radius;
}

// Copy 9 of half the edge of a leaf.
// @retail 0x3775f0
void set_octree_leaf_radius_9()
{
	g_octree_leaf_radius_9 = k_octree_leaf_radius;
}

// Copy 9 of one over the edge of a leaf.
// @retail 0x377610
void set_octree_leaf_scale_9()
{
	g_octree_leaf_scale_9 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 9 of half the diagonal of a face.
// @retail 0x377630
void set_octree_leaf_diagonal_9()
{
	g_octree_leaf_diagonal_9 = g_octree_leaf_radius_9 * k_square_root_of_2;
}

// Copy 9 of the search radius.
// @retail 0x377650
void set_octree_search_radius_9()
{
	g_octree_search_radius_9 = k_octree_search_radius;
}

// Copy 10 of half the edge of a leaf.
// @retail 0x378720
void set_octree_leaf_radius_10()
{
	g_octree_leaf_radius_10 = k_octree_leaf_radius;
}

// Copy 10 of one over the edge of a leaf.
// @retail 0x378740
void set_octree_leaf_scale_10()
{
	g_octree_leaf_scale_10 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 10 of half the diagonal of a face.
// @retail 0x378760
void set_octree_leaf_diagonal_10()
{
	g_octree_leaf_diagonal_10 = g_octree_leaf_radius_10 * k_square_root_of_2;
}

// Copy 10 of the search radius.
// @retail 0x378780
void set_octree_search_radius_10()
{
	g_octree_search_radius_10 = k_octree_search_radius;
}

// Copy 11 of half the edge of a leaf.
// @retail 0x378800
void set_octree_leaf_radius_11()
{
	g_octree_leaf_radius_11 = k_octree_leaf_radius;
}

// Copy 11 of one over the edge of a leaf.
// @retail 0x378820
void set_octree_leaf_scale_11()
{
	g_octree_leaf_scale_11 = 1.0f / (2.0f * k_octree_leaf_radius);
}

// Copy 11 of half the diagonal of a face.
// @retail 0x378840
void set_octree_leaf_diagonal_11()
{
	g_octree_leaf_diagonal_11 = g_octree_leaf_radius_11 * k_square_root_of_2;
}

// Copy 11 of the search radius.
// @retail 0x378860
void set_octree_search_radius_11()
{
	g_octree_search_radius_11 = k_octree_search_radius;
}

// ---- turns in radians

extern float g_placement_full_turn_radians, g_angle_wrap_period, g_angle_wrap_limit, g_vector_half_turn_radians,
	g_vector_full_turn_radians, g_full_turn_4, g_half_turn_3, g_quarter_turn,
	g_full_turn_5, g_half_turn_4, g_full_turn_6, g_half_turn_5,
	g_polygon2d_full_turn_radians;

// Copy 1 of a full turn: turns the packed rotation of a model into radians.
// @retail 0x3769a0
void set_placement_full_turn_radians()
{
	g_placement_full_turn_radians = 2.0f * k_pi;
}

// Copy 2 of a full turn: the period when an angle is wrapped.
// @retail 0x376cb0
void set_angle_wrap_period()
{
	g_angle_wrap_period = 2.0f * k_pi;
}

// Copy 1 of half a turn: the limit when an angle is wrapped.
// @retail 0x376c90
void set_angle_wrap_limit()
{
	g_angle_wrap_limit = k_pi;
}

// Copy 2 of half a turn: for the angle between two vectors.
// @retail 0x376f70
void set_vector_half_turn_radians()
{
	g_vector_half_turn_radians = k_pi;
}

// Copy 3 of a full turn: for rotations about an axis.
// @retail 0x376f50
void set_vector_full_turn_radians()
{
	g_vector_full_turn_radians = 2.0f * k_pi;
}

// Copy 4 of a full turn.
// @retail 0x3772b0
void set_full_turn_4()
{
	g_full_turn_4 = 2.0f * k_pi;
}

// Copy 3 of half a turn.
// @retail 0x377290
void set_half_turn_3()
{
	g_half_turn_3 = k_pi;
}

// A quarter of a turn.
// @retail 0x377270
void set_quarter_turn()
{
	g_quarter_turn = k_pi / 2.0f;
}

// Copy 5 of a full turn.
// @retail 0x377572
void set_full_turn_5()
{
	g_full_turn_5 = 2.0f * k_pi;
}

// Copy 4 of half a turn.
// @retail 0x377561
void set_half_turn_4()
{
	g_half_turn_4 = k_pi;
}

// Copy 6 of a full turn.
// @retail 0x377810
void set_full_turn_6()
{
	g_full_turn_6 = 2.0f * k_pi;
}

// Copy 5 of half a turn.
// @retail 0x3777f0
void set_half_turn_5()
{
	g_half_turn_5 = k_pi;
}

// Copy 7 of a full turn: for the convex hull of a polygon.
// @retail 0x378200
void set_polygon2d_full_turn_radians()
{
	g_polygon2d_full_turn_radians = 2.0f * k_pi;
}

// ---- the time that sound takes for one world unit, in milliseconds

#define k_meters_per_unit 3.048f              // ten feet
#define k_speed_of_sound 340.0f               // meters in a second
#define k_sound_delay_per_unit (k_meters_per_unit * 1000.0f / k_speed_of_sound)

extern float g_sound_delay_per_unit, g_sound_delay_per_unit_2, g_sound_delay_per_unit_3, g_sound_delay_per_unit_4,
	g_sound_delay_per_unit_5, g_sound_delay_per_unit_6;

// Copy 1 of the delay of sound: delays the sounds that are far from the listener.
// @retail 0x377070
void set_sound_delay_per_unit()
{
	g_sound_delay_per_unit = k_sound_delay_per_unit;
}

// Copy 2 of the delay of sound.
// @retail 0x377890
void set_sound_delay_per_unit_2()
{
	g_sound_delay_per_unit_2 = k_sound_delay_per_unit;
}

// Copy 3 of the delay of sound.
// @retail 0x377f10
void set_sound_delay_per_unit_3()
{
	g_sound_delay_per_unit_3 = k_sound_delay_per_unit;
}

// Copy 4 of the delay of sound.
// @retail 0x377f90
void set_sound_delay_per_unit_4()
{
	g_sound_delay_per_unit_4 = k_sound_delay_per_unit;
}

// Copy 5 of the delay of sound.
// @retail 0x377fb0
void set_sound_delay_per_unit_5()
{
	g_sound_delay_per_unit_5 = k_sound_delay_per_unit;
}

// Copy 6 of the delay of sound.
// @retail 0x377fd0
void set_sound_delay_per_unit_6()
{
	g_sound_delay_per_unit_6 = k_sound_delay_per_unit;
}

// ---- the golden ratio, and an icosahedron made with it

#define k_golden_ratio 1.61803401f

struct s_point { float x, y, z; };
CHECK_SIZE(s_point, 0xc);
extern float g_golden_ratio_1, g_golden_ratio_1_again, g_golden_ratio_2, g_golden_ratio_2_again;
extern s_point g_icosahedron_corners[12];

#define SET_CORNER(i, a, b, c) g_icosahedron_corners[i].x = a; g_icosahedron_corners[i].y = b; g_icosahedron_corners[i].z = c;

// Copy 1 of the golden ratio.
// @retail 0x3784e0
void set_golden_ratio_1()
{
	g_golden_ratio_1 = k_golden_ratio;
}

// A second constant with the value of the first, which is set before this runs.
// @retail 0x3784c0
void set_golden_ratio_1_again()
{
	g_golden_ratio_1_again = g_golden_ratio_1;
}

// Copy 2 of the golden ratio.
// @retail 0x378a80
void set_golden_ratio_2()
{
	g_golden_ratio_2 = k_golden_ratio;
}

// A second constant with the value of the first, which is set before this runs.
// @retail 0x378910
void set_golden_ratio_2_again()
{
	g_golden_ratio_2_again = g_golden_ratio_2;
}

// The corners of an icosahedron around the origin: (0, +-g, +-1) with the golden ratio g, and the same with x, y and z
// exchanged in a circle.
// @retail 0x378930
void set_icosahedron_corners()
{
	float const g = g_golden_ratio_2;
	float const minus_g = 0.0f - g;
	SET_CORNER(0, 0.0f, g, 1.0f)
	SET_CORNER(1, 0.0f, g, -1.0f)
	SET_CORNER(2, 0.0f, minus_g, 1.0f)
	SET_CORNER(3, 0.0f, minus_g, -1.0f)
	SET_CORNER(4, 1.0f, 0.0f, g)
	SET_CORNER(5, 1.0f, 0.0f, minus_g)
	SET_CORNER(6, -1.0f, 0.0f, g)
	SET_CORNER(7, -1.0f, 0.0f, minus_g)
	SET_CORNER(8, g, 1.0f, 0.0f)
	SET_CORNER(9, g, -1.0f, 0.0f)
	SET_CORNER(10, minus_g, 1.0f, 0.0f)
	SET_CORNER(11, minus_g, -1.0f, 0.0f)
}
