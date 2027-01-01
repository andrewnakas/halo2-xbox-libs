// Sets constants of the game that the executable has more than once. These include the octree of the placements, turns in radians,
// the delay of sound and the golden ratio.
// Those of the field of view are in field_of_view.cpp.
// A copy that the game reads has a name that says what for. The other copies have a number, and nothing outside of this file reads them;
// nor does anything read the quarter of a turn and the corners of the icosahedron.
// Begin with set_placement_octree_leaf_radius: in the octree the game reads two constants of copy 3.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, see initializers_lib.h.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

// ---- the octree of the placements, 11 copies, in world units; the fifth has no search radius.
// Placements are small models and flat pieces that a level repeats in many places. An octree finds those near the camera: a tree of cubes,
// each divided into eight smaller ones. The smallest cubes are its leaves. Half the edge of a cube is called its radius.
// game_constants.cpp says how far away placements are drawn

#define k_octree_leaf_radius 4.0f
#define k_octree_leaf_scale (1.0f / (2.0f * k_octree_leaf_radius))      // one over the edge of a leaf
#define k_octree_search_radius 40.0f          // half the edge of the cube around the camera in which leaves are looked for
#define k_square_root_of_2 1.41421354f
#define HALF_FACE_DIAGONAL(radius) ((radius) * k_square_root_of_2)      // of a cube with half an edge of `radius`

extern float g_octree_leaf_radius_1, g_octree_leaf_scale_1, g_octree_leaf_half_face_diagonal_1, g_octree_search_radius_1;
extern float g_octree_leaf_radius_2, g_octree_leaf_scale_2, g_octree_leaf_half_face_diagonal_2, g_octree_search_radius_2;
extern float g_placement_octree_leaf_radius, g_octree_leaf_scale_3,
	g_octree_leaf_half_face_diagonal_3, g_placement_octree_search_radius;
extern float g_octree_leaf_radius_4, g_octree_leaf_scale_4, g_octree_leaf_half_face_diagonal_4, g_octree_search_radius_4;
extern float g_octree_leaf_radius_5, g_octree_leaf_scale_5, g_octree_leaf_half_face_diagonal_5;
extern float g_octree_leaf_radius_6, g_octree_leaf_scale_6, g_octree_leaf_half_face_diagonal_6, g_octree_search_radius_6;
extern float g_octree_leaf_radius_7, g_octree_leaf_scale_7, g_octree_leaf_half_face_diagonal_7, g_octree_search_radius_7;
extern float g_octree_leaf_radius_8, g_octree_leaf_scale_8, g_octree_leaf_half_face_diagonal_8, g_octree_search_radius_8;
extern float g_octree_leaf_radius_9, g_octree_leaf_scale_9, g_octree_leaf_half_face_diagonal_9, g_octree_search_radius_9;
extern float g_octree_leaf_radius_10, g_octree_leaf_scale_10, g_octree_leaf_half_face_diagonal_10, g_octree_search_radius_10;
extern float g_octree_leaf_radius_11, g_octree_leaf_scale_11, g_octree_leaf_half_face_diagonal_11, g_octree_search_radius_11;

// Sets copy 1 of half the edge of a leaf.
// @retail 0x376330
void set_octree_leaf_radius_1()
{
	g_octree_leaf_radius_1 = k_octree_leaf_radius;
}

// Sets copy 1 of one over the edge of a leaf.
// @retail 0x376350
void set_octree_leaf_scale_1()
{
	g_octree_leaf_scale_1 = k_octree_leaf_scale;
}

// Stores copy 1 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x376370
void set_octree_leaf_half_face_diagonal_1()
{
	g_octree_leaf_half_face_diagonal_1 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_1);
}

// Stores copy 1 of half the width of the octree search cube in world units.
// @retail 0x376390
void set_octree_search_radius_1()
{
	g_octree_search_radius_1 = k_octree_search_radius;
}

// Sets copy 2 of half the edge of a leaf.
// @retail 0x376460
void set_octree_leaf_radius_2()
{
	g_octree_leaf_radius_2 = k_octree_leaf_radius;
}

// Sets copy 2 of one over the edge of a leaf.
// @retail 0x376480
void set_octree_leaf_scale_2()
{
	g_octree_leaf_scale_2 = k_octree_leaf_scale;
}

// Stores copy 2 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x3764a0
void set_octree_leaf_half_face_diagonal_2()
{
	g_octree_leaf_half_face_diagonal_2 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_2);
}

// Stores copy 2 of half the width of the octree search cube in world units.
// @retail 0x3764c0
void set_octree_search_radius_2()
{
	g_octree_search_radius_2 = k_octree_search_radius;
}

// Sets copy 3 of half the edge of a leaf: the size by which the search knows that a cube is a leaf.
// @retail 0x376550
void set_placement_octree_leaf_radius()
{
	g_placement_octree_leaf_radius = k_octree_leaf_radius;
}

// Sets copy 3 of one over the edge of a leaf.
// @retail 0x376570
void set_octree_leaf_scale_3()
{
	g_octree_leaf_scale_3 = k_octree_leaf_scale;
}

// Stores copy 3 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x376590
void set_octree_leaf_half_face_diagonal_3()
{
	g_octree_leaf_half_face_diagonal_3 = HALF_FACE_DIAGONAL(g_placement_octree_leaf_radius);
}

// Sets copy 3 of the search radius: the search looks at the leaves in a cube around the camera, half of whose edge this is.
// @retail 0x3765b0
void set_placement_octree_search_radius()
{
	g_placement_octree_search_radius = k_octree_search_radius;
}

// Sets copy 4 of half the edge of a leaf.
// @retail 0x376630
void set_octree_leaf_radius_4()
{
	g_octree_leaf_radius_4 = k_octree_leaf_radius;
}

// Sets copy 4 of one over the edge of a leaf.
// @retail 0x376650
void set_octree_leaf_scale_4()
{
	g_octree_leaf_scale_4 = k_octree_leaf_scale;
}

// Stores copy 4 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x376670
void set_octree_leaf_half_face_diagonal_4()
{
	g_octree_leaf_half_face_diagonal_4 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_4);
}

// Stores copy 4 of half the width of the octree search cube in world units.
// @retail 0x376690
void set_octree_search_radius_4()
{
	g_octree_search_radius_4 = k_octree_search_radius;
}

// Sets copy 5 of half the edge of a leaf.
// @retail 0x3766b0
void set_octree_leaf_radius_5()
{
	g_octree_leaf_radius_5 = k_octree_leaf_radius;
}

// Sets copy 5 of one over the edge of a leaf.
// @retail 0x3766d0
void set_octree_leaf_scale_5()
{
	g_octree_leaf_scale_5 = k_octree_leaf_scale;
}

// Stores copy 5 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x3766f0
void set_octree_leaf_half_face_diagonal_5()
{
	g_octree_leaf_half_face_diagonal_5 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_5);
}

// Sets copy 6 of half the edge of a leaf.
// @retail 0x376920
void set_octree_leaf_radius_6()
{
	g_octree_leaf_radius_6 = k_octree_leaf_radius;
}

// Sets copy 6 of one over the edge of a leaf.
// @retail 0x376940
void set_octree_leaf_scale_6()
{
	g_octree_leaf_scale_6 = k_octree_leaf_scale;
}

// Stores copy 6 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x376960
void set_octree_leaf_half_face_diagonal_6()
{
	g_octree_leaf_half_face_diagonal_6 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_6);
}

// Stores copy 6 of half the width of the octree search cube in world units.
// @retail 0x376980
void set_octree_search_radius_6()
{
	g_octree_search_radius_6 = k_octree_search_radius;
}

// Sets copy 7 of half the edge of a leaf.
// @retail 0x376f90
void set_octree_leaf_radius_7()
{
	g_octree_leaf_radius_7 = k_octree_leaf_radius;
}

// Sets copy 7 of one over the edge of a leaf.
// @retail 0x376fb0
void set_octree_leaf_scale_7()
{
	g_octree_leaf_scale_7 = k_octree_leaf_scale;
}

// Stores copy 7 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x376fd0
void set_octree_leaf_half_face_diagonal_7()
{
	g_octree_leaf_half_face_diagonal_7 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_7);
}

// Stores copy 7 of half the width of the octree search cube in world units.
// @retail 0x376ff0
void set_octree_search_radius_7()
{
	g_octree_search_radius_7 = k_octree_search_radius;
}

// Sets copy 8 of half the edge of a leaf.
// @retail 0x377150
void set_octree_leaf_radius_8()
{
	g_octree_leaf_radius_8 = k_octree_leaf_radius;
}

// Sets copy 8 of one over the edge of a leaf.
// @retail 0x377170
void set_octree_leaf_scale_8()
{
	g_octree_leaf_scale_8 = k_octree_leaf_scale;
}

// Stores copy 8 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x377190
void set_octree_leaf_half_face_diagonal_8()
{
	g_octree_leaf_half_face_diagonal_8 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_8);
}

// Stores copy 8 of half the width of the octree search cube in world units.
// @retail 0x3771b0
void set_octree_search_radius_8()
{
	g_octree_search_radius_8 = k_octree_search_radius;
}

// Sets copy 9 of half the edge of a leaf.
// @retail 0x3775f0
void set_octree_leaf_radius_9()
{
	g_octree_leaf_radius_9 = k_octree_leaf_radius;
}

// Sets copy 9 of one over the edge of a leaf.
// @retail 0x377610
void set_octree_leaf_scale_9()
{
	g_octree_leaf_scale_9 = k_octree_leaf_scale;
}

// Stores copy 9 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x377630
void set_octree_leaf_half_face_diagonal_9()
{
	g_octree_leaf_half_face_diagonal_9 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_9);
}

// Stores copy 9 of half the width of the octree search cube in world units.
// @retail 0x377650
void set_octree_search_radius_9()
{
	g_octree_search_radius_9 = k_octree_search_radius;
}

// Sets copy 10 of half the edge of a leaf.
// @retail 0x378720
void set_octree_leaf_radius_10()
{
	g_octree_leaf_radius_10 = k_octree_leaf_radius;
}

// Sets copy 10 of one over the edge of a leaf.
// @retail 0x378740
void set_octree_leaf_scale_10()
{
	g_octree_leaf_scale_10 = k_octree_leaf_scale;
}

// Stores copy 10 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x378760
void set_octree_leaf_half_face_diagonal_10()
{
	g_octree_leaf_half_face_diagonal_10 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_10);
}

// Stores copy 10 of half the width of the octree search cube in world units.
// @retail 0x378780
void set_octree_search_radius_10()
{
	g_octree_search_radius_10 = k_octree_search_radius;
}

// Sets copy 11 of half the edge of a leaf.
// @retail 0x378800
void set_octree_leaf_radius_11()
{
	g_octree_leaf_radius_11 = k_octree_leaf_radius;
}

// Sets copy 11 of one over the edge of a leaf.
// @retail 0x378820
void set_octree_leaf_scale_11()
{
	g_octree_leaf_scale_11 = k_octree_leaf_scale;
}

// Stores copy 11 of the distance from the center of a leaf face to a corner in world units.
// @retail 0x378840
void set_octree_leaf_half_face_diagonal_11()
{
	g_octree_leaf_half_face_diagonal_11 = HALF_FACE_DIAGONAL(g_octree_leaf_radius_11);
}

// Stores copy 11 of half the width of the octree search cube in world units.
// @retail 0x378860
void set_octree_search_radius_11()
{
	g_octree_search_radius_11 = k_octree_search_radius;
}

// ---- turns in radians

#define k_full_turn_radians (2.0f * k_pi)

extern float g_placement_full_turn_radians, g_angle_wrap_period, g_angle_wrap_limit, g_vector_half_turn_radians,
	g_vector_full_turn_radians, g_full_turn_4, g_half_turn_3, g_quarter_turn,
	g_full_turn_5, g_half_turn_4, g_full_turn_6, g_half_turn_5,
	g_polygon2d_full_turn_radians;

// Sets copy 1 of a full turn: the renderer turns the packed rotation of a placement into radians with it.
// @retail 0x3769a0
void set_placement_full_turn_radians()
{
	g_placement_full_turn_radians = k_full_turn_radians;
}

// Sets copy 2 of a full turn: what is added to or taken from the difference of two angles to go the shorter way round.
// @retail 0x376cb0
void set_angle_wrap_period()
{
	g_angle_wrap_period = k_full_turn_radians;
}

// Sets copy 1 of half a turn: if the difference of two angles is as large as this, the other way round is taken.
// @retail 0x376c90
void set_angle_wrap_limit()
{
	g_angle_wrap_limit = k_pi;
}

// Sets copy 2 of half a turn: for the angle between two vectors, and the largest angle of a rotation about an axis.
// @retail 0x376f70
void set_vector_half_turn_radians()
{
	g_vector_half_turn_radians = k_pi;
}

// Sets copy 3 of a full turn: a rotation of more than half a turn becomes the shorter one about the opposite axis.
// @retail 0x376f50
void set_vector_full_turn_radians()
{
	g_vector_full_turn_radians = k_full_turn_radians;
}

// Stores copy 4 of a full turn in radians.
// @retail 0x3772b0
void set_full_turn_4()
{
	g_full_turn_4 = k_full_turn_radians;
}

// Stores copy 3 of half a turn in radians.
// @retail 0x377290
void set_half_turn_3()
{
	g_half_turn_3 = k_pi;
}

// Sets a quarter of a turn. Nothing reads it.
// @retail 0x377270
void set_quarter_turn()
{
	g_quarter_turn = k_pi / 2.0f;
}

// Stores copy 5 of a full turn in radians.
// @retail 0x377572
void set_full_turn_5()
{
	g_full_turn_5 = k_full_turn_radians;
}

// Stores copy 4 of half a turn in radians.
// @retail 0x377561
void set_half_turn_4()
{
	g_half_turn_4 = k_pi;
}

// Stores copy 6 of a full turn in radians.
// @retail 0x377810
void set_full_turn_6()
{
	g_full_turn_6 = k_full_turn_radians;
}

// Stores copy 5 of half a turn in radians.
// @retail 0x3777f0
void set_half_turn_5()
{
	g_half_turn_5 = k_pi;
}

// Sets copy 7 of a full turn: added to negative angles in the search for the convex hull of a polygon.
// @retail 0x378200
void set_polygon2d_full_turn_radians()
{
	g_polygon2d_full_turn_radians = k_full_turn_radians;
}

// ---- the time that sound takes for one world unit, in milliseconds

#define k_meters_per_unit 3.048f              // ten feet
#define k_speed_of_sound 340.0f               // meters in a second
#define k_sound_delay_per_unit (k_meters_per_unit * 1000.0f / k_speed_of_sound)

extern float g_sound_delay_per_unit, g_sound_delay_per_unit_2, g_sound_delay_per_unit_3, g_sound_delay_per_unit_4,
	g_sound_delay_per_unit_5, g_sound_delay_per_unit_6;

// Sets copy 1 of the delay of sound: the one by which the game delays a sound that is far from the listener.
// @retail 0x377070
void set_sound_delay_per_unit()
{
	g_sound_delay_per_unit = k_sound_delay_per_unit;
}

// Stores copy 2 of the sound travel time in milliseconds per world unit.
// @retail 0x377890
void set_sound_delay_per_unit_2()
{
	g_sound_delay_per_unit_2 = k_sound_delay_per_unit;
}

// Stores copy 3 of the sound travel time in milliseconds per world unit.
// @retail 0x377f10
void set_sound_delay_per_unit_3()
{
	g_sound_delay_per_unit_3 = k_sound_delay_per_unit;
}

// Stores copy 4 of the sound travel time in milliseconds per world unit.
// @retail 0x377f90
void set_sound_delay_per_unit_4()
{
	g_sound_delay_per_unit_4 = k_sound_delay_per_unit;
}

// Stores copy 5 of the sound travel time in milliseconds per world unit.
// @retail 0x377fb0
void set_sound_delay_per_unit_5()
{
	g_sound_delay_per_unit_5 = k_sound_delay_per_unit;
}

// Stores copy 6 of the sound travel time in milliseconds per world unit.
// @retail 0x377fd0
void set_sound_delay_per_unit_6()
{
	g_sound_delay_per_unit_6 = k_sound_delay_per_unit;
}

// ---- the golden ratio, and an icosahedron made with it

#define k_golden_ratio 1.61803401f            // (1 + the square root of 5) / 2

struct s_point { float x, y, z; };
CHECK_SIZE(s_point, 0xc);
extern float g_golden_ratio_1, g_golden_ratio_1_again, g_golden_ratio_2, g_golden_ratio_2_again;
extern s_point g_icosahedron_corners[12];

// Sets one corner of g_icosahedron_corners.
#define SET_CORNER(i, a, b, c) g_icosahedron_corners[i].x = a; g_icosahedron_corners[i].y = b; g_icosahedron_corners[i].z = c;

// Stores (1 + sqrt(5)) / 2 as the first golden ratio constant.
// @retail 0x3784e0
void set_golden_ratio_1()
{
	g_golden_ratio_1 = k_golden_ratio;
}

// Copies the first golden ratio constant after set_golden_ratio_1 initializes it.
// @retail 0x3784c0
void set_golden_ratio_1_again()
{
	g_golden_ratio_1_again = g_golden_ratio_1;
}

// Stores (1 + sqrt(5)) / 2 as the second golden ratio constant.
// @retail 0x378a80
void set_golden_ratio_2()
{
	g_golden_ratio_2 = k_golden_ratio;
}

// Copies the second golden ratio constant after set_golden_ratio_2 initializes it.
// @retail 0x378910
void set_golden_ratio_2_again()
{
	g_golden_ratio_2_again = g_golden_ratio_2;
}

// Sets the 12 corners of an icosahedron, a body with 20 equal triangles, around the origin: (0, +-g, +-1) with the golden ratio g, and the
// same with x, y and z exchanged in a circle. Nothing reads them.
// @retail 0x378930
void set_icosahedron_corners()
{
	float const g = g_golden_ratio_2;
	float const minus_g = -g;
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
