// Sets the default, the smallest and the largest horizontal field of view (fov) of a camera, in radians. A header of the game defines the
// three constants, and 40 of its sources include that header, so there are 40 copies of each, with a function for every copy.
// The game reads only six of them, and these have names of their own: the default of copy 1, for a view that has no camera; all three
// of copy 17, for the cameras in general; and the two limits of copy 32, for the camera of the first person. The others have a number.
// Begin with the three values below, then read set_camera_default_fov and the two functions after it: they set copy 17.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, see initializers_lib.h.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"

#define k_default_fov DEGREES(70.0f)
#define k_minimum_fov DEGREES(1.0f)
#define k_maximum_fov DEGREES(110.0f)

extern float g_view_default_horizontal_fov, g_minimum_fov_1, g_maximum_fov_1;
extern float g_default_fov_2, g_minimum_fov_2, g_maximum_fov_2;
extern float g_default_fov_3, g_minimum_fov_3, g_maximum_fov_3;
extern float g_default_fov_4, g_minimum_fov_4, g_maximum_fov_4;
extern float g_default_fov_5, g_minimum_fov_5, g_maximum_fov_5;
extern float g_default_fov_6, g_minimum_fov_6, g_maximum_fov_6;
extern float g_default_fov_7, g_minimum_fov_7, g_maximum_fov_7;
extern float g_default_fov_8, g_minimum_fov_8, g_maximum_fov_8;
extern float g_default_fov_9, g_minimum_fov_9, g_maximum_fov_9;
extern float g_default_fov_10, g_minimum_fov_10, g_maximum_fov_10;
extern float g_default_fov_11, g_minimum_fov_11, g_maximum_fov_11;
extern float g_default_fov_12, g_minimum_fov_12, g_maximum_fov_12;
extern float g_default_fov_13, g_minimum_fov_13, g_maximum_fov_13;
extern float g_default_fov_14, g_minimum_fov_14, g_maximum_fov_14;
extern float g_default_fov_15, g_minimum_fov_15, g_maximum_fov_15;
extern float g_default_fov_16, g_minimum_fov_16, g_maximum_fov_16;
extern float g_camera_default_fov, g_camera_minimum_fov, g_camera_maximum_fov;
extern float g_default_fov_18, g_minimum_fov_18, g_maximum_fov_18;
extern float g_default_fov_19, g_minimum_fov_19, g_maximum_fov_19;
extern float g_default_fov_20, g_minimum_fov_20, g_maximum_fov_20;
extern float g_default_fov_21, g_minimum_fov_21, g_maximum_fov_21;
extern float g_default_fov_22, g_minimum_fov_22, g_maximum_fov_22;
extern float g_default_fov_23, g_minimum_fov_23, g_maximum_fov_23;
extern float g_default_fov_24, g_minimum_fov_24, g_maximum_fov_24;
extern float g_default_fov_25, g_minimum_fov_25, g_maximum_fov_25;
extern float g_default_fov_26, g_minimum_fov_26, g_maximum_fov_26;
extern float g_default_fov_27, g_minimum_fov_27, g_maximum_fov_27;
extern float g_default_fov_28, g_minimum_fov_28, g_maximum_fov_28;
extern float g_default_fov_29, g_minimum_fov_29, g_maximum_fov_29;
extern float g_default_fov_30, g_minimum_fov_30, g_maximum_fov_30;
extern float g_default_fov_31, g_minimum_fov_31, g_maximum_fov_31;
extern float g_default_fov_32, g_first_person_camera_minimum_fov, g_first_person_camera_maximum_fov;
extern float g_default_fov_33, g_minimum_fov_33, g_maximum_fov_33;
extern float g_default_fov_34, g_minimum_fov_34, g_maximum_fov_34;
extern float g_default_fov_35, g_minimum_fov_35, g_maximum_fov_35;
extern float g_default_fov_36, g_minimum_fov_36, g_maximum_fov_36;
extern float g_default_fov_37, g_minimum_fov_37, g_maximum_fov_37;
extern float g_default_fov_38, g_minimum_fov_38, g_maximum_fov_38;
extern float g_default_fov_39, g_minimum_fov_39, g_maximum_fov_39;
extern float g_default_fov_40, g_minimum_fov_40, g_maximum_fov_40;

// Sets copy 1 of the default field of view: the one for a view that has no camera.
// @retail 0x3763b0
void set_view_default_horizontal_fov()
{
	g_view_default_horizontal_fov = k_default_fov;
}

// Sets copy 1 of the smallest field of view.
// @retail 0x3763d0
void set_minimum_fov_1()
{
	g_minimum_fov_1 = k_minimum_fov;
}

// Sets copy 1 of the largest field of view.
// @retail 0x3763f0
void set_maximum_fov_1()
{
	g_maximum_fov_1 = k_maximum_fov;
}

// Sets copy 2 of the default field of view.
// @retail 0x3764f0
void set_default_fov_2()
{
	g_default_fov_2 = k_default_fov;
}

// Sets copy 2 of the smallest field of view.
// @retail 0x376510
void set_minimum_fov_2()
{
	g_minimum_fov_2 = k_minimum_fov;
}

// Sets copy 2 of the largest field of view.
// @retail 0x376530
void set_maximum_fov_2()
{
	g_maximum_fov_2 = k_maximum_fov;
}

// Sets copy 3 of the default field of view.
// @retail 0x3765d0
void set_default_fov_3()
{
	g_default_fov_3 = k_default_fov;
}

// Sets copy 3 of the smallest field of view.
// @retail 0x3765f0
void set_minimum_fov_3()
{
	g_minimum_fov_3 = k_minimum_fov;
}

// Sets copy 3 of the largest field of view.
// @retail 0x376610
void set_maximum_fov_3()
{
	g_maximum_fov_3 = k_maximum_fov;
}

// Sets copy 4 of the default field of view.
// @retail 0x376c30
void set_default_fov_4()
{
	g_default_fov_4 = k_default_fov;
}

// Sets copy 4 of the smallest field of view.
// @retail 0x376c50
void set_minimum_fov_4()
{
	g_minimum_fov_4 = k_minimum_fov;
}

// Sets copy 4 of the largest field of view.
// @retail 0x376c70
void set_maximum_fov_4()
{
	g_maximum_fov_4 = k_maximum_fov;
}

// Sets copy 5 of the default field of view.
// @retail 0x376cd0
void set_default_fov_5()
{
	g_default_fov_5 = k_default_fov;
}

// Sets copy 5 of the smallest field of view.
// @retail 0x376cf0
void set_minimum_fov_5()
{
	g_minimum_fov_5 = k_minimum_fov;
}

// Sets copy 5 of the largest field of view.
// @retail 0x376d10
void set_maximum_fov_5()
{
	g_maximum_fov_5 = k_maximum_fov;
}

// Sets copy 6 of the default field of view.
// @retail 0x376d70
void set_default_fov_6()
{
	g_default_fov_6 = k_default_fov;
}

// Sets copy 6 of the smallest field of view.
// @retail 0x376d90
void set_minimum_fov_6()
{
	g_minimum_fov_6 = k_minimum_fov;
}

// Sets copy 6 of the largest field of view.
// @retail 0x376db0
void set_maximum_fov_6()
{
	g_maximum_fov_6 = k_maximum_fov;
}

// Sets copy 7 of the default field of view.
// @retail 0x376ea0
void set_default_fov_7()
{
	g_default_fov_7 = k_default_fov;
}

// Sets copy 7 of the smallest field of view.
// @retail 0x376ec0
void set_minimum_fov_7()
{
	g_minimum_fov_7 = k_minimum_fov;
}

// Sets copy 7 of the largest field of view.
// @retail 0x376ee0
void set_maximum_fov_7()
{
	g_maximum_fov_7 = k_maximum_fov;
}

// Sets copy 8 of the default field of view.
// @retail 0x377010
void set_default_fov_8()
{
	g_default_fov_8 = k_default_fov;
}

// Sets copy 8 of the smallest field of view.
// @retail 0x377030
void set_minimum_fov_8()
{
	g_minimum_fov_8 = k_minimum_fov;
}

// Sets copy 8 of the largest field of view.
// @retail 0x377050
void set_maximum_fov_8()
{
	g_maximum_fov_8 = k_maximum_fov;
}

// Sets copy 9 of the default field of view.
// @retail 0x377090
void set_default_fov_9()
{
	g_default_fov_9 = k_default_fov;
}

// Sets copy 9 of the smallest field of view.
// @retail 0x3770b0
void set_minimum_fov_9()
{
	g_minimum_fov_9 = k_minimum_fov;
}

// Sets copy 9 of the largest field of view.
// @retail 0x3770d0
void set_maximum_fov_9()
{
	g_maximum_fov_9 = k_maximum_fov;
}

// Sets copy 10 of the default field of view.
// @retail 0x3771d0
void set_default_fov_10()
{
	g_default_fov_10 = k_default_fov;
}

// Sets copy 10 of the smallest field of view.
// @retail 0x3771f0
void set_minimum_fov_10()
{
	g_minimum_fov_10 = k_minimum_fov;
}

// Sets copy 10 of the largest field of view.
// @retail 0x377210
void set_maximum_fov_10()
{
	g_maximum_fov_10 = k_maximum_fov;
}

// Sets copy 11 of the default field of view.
// @retail 0x377221
void set_default_fov_11()
{
	g_default_fov_11 = k_default_fov;
}

// Sets copy 11 of the smallest field of view.
// @retail 0x377232
void set_minimum_fov_11()
{
	g_minimum_fov_11 = k_minimum_fov;
}

// Sets copy 11 of the largest field of view.
// @retail 0x377243
void set_maximum_fov_11()
{
	g_maximum_fov_11 = k_maximum_fov;
}

// Sets copy 12 of the default field of view.
// @retail 0x377300
void set_default_fov_12()
{
	g_default_fov_12 = k_default_fov;
}

// Sets copy 12 of the smallest field of view.
// @retail 0x377320
void set_minimum_fov_12()
{
	g_minimum_fov_12 = k_minimum_fov;
}

// Sets copy 12 of the largest field of view.
// @retail 0x377340
void set_maximum_fov_12()
{
	g_maximum_fov_12 = k_maximum_fov;
}

// Sets copy 13 of the default field of view.
// @retail 0x377360
void set_default_fov_13()
{
	g_default_fov_13 = k_default_fov;
}

// Sets copy 13 of the smallest field of view.
// @retail 0x377380
void set_minimum_fov_13()
{
	g_minimum_fov_13 = k_minimum_fov;
}

// Sets copy 13 of the largest field of view.
// @retail 0x3773a0
void set_maximum_fov_13()
{
	g_maximum_fov_13 = k_maximum_fov;
}

// Sets copy 14 of the default field of view.
// @retail 0x3773c0
void set_default_fov_14()
{
	g_default_fov_14 = k_default_fov;
}

// Sets copy 14 of the smallest field of view.
// @retail 0x3773e0
void set_minimum_fov_14()
{
	g_minimum_fov_14 = k_minimum_fov;
}

// Sets copy 14 of the largest field of view.
// @retail 0x377400
void set_maximum_fov_14()
{
	g_maximum_fov_14 = k_maximum_fov;
}

// Sets copy 15 of the default field of view.
// @retail 0x377510
void set_default_fov_15()
{
	g_default_fov_15 = k_default_fov;
}

// Sets copy 15 of the smallest field of view.
// @retail 0x377530
void set_minimum_fov_15()
{
	g_minimum_fov_15 = k_minimum_fov;
}

// Sets copy 15 of the largest field of view.
// @retail 0x377550
void set_maximum_fov_15()
{
	g_maximum_fov_15 = k_maximum_fov;
}

// Sets copy 16 of the default field of view.
// @retail 0x377590
void set_default_fov_16()
{
	g_default_fov_16 = k_default_fov;
}

// Sets copy 16 of the smallest field of view.
// @retail 0x3775b0
void set_minimum_fov_16()
{
	g_minimum_fov_16 = k_minimum_fov;
}

// Sets copy 16 of the largest field of view.
// @retail 0x3775d0
void set_maximum_fov_16()
{
	g_maximum_fov_16 = k_maximum_fov;
}

// Sets copy 17 of the default field of view: the one that the cameras start with.
// @retail 0x377670
void set_camera_default_fov()
{
	g_camera_default_fov = k_default_fov;
}

// Sets copy 17 of the smallest field of view: the lower limit for all cameras.
// @retail 0x377690
void set_camera_minimum_fov()
{
	g_camera_minimum_fov = k_minimum_fov;
}

// Sets copy 17 of the largest field of view: the upper limit for all cameras.
// @retail 0x3776b0
void set_camera_maximum_fov()
{
	g_camera_maximum_fov = k_maximum_fov;
}

// Sets copy 18 of the default field of view.
// @retail 0x3776f0
void set_default_fov_18()
{
	g_default_fov_18 = k_default_fov;
}

// Sets copy 18 of the smallest field of view.
// @retail 0x377710
void set_minimum_fov_18()
{
	g_minimum_fov_18 = k_minimum_fov;
}

// Sets copy 18 of the largest field of view.
// @retail 0x377730
void set_maximum_fov_18()
{
	g_maximum_fov_18 = k_maximum_fov;
}

// Sets copy 19 of the default field of view.
// @retail 0x377770
void set_default_fov_19()
{
	g_default_fov_19 = k_default_fov;
}

// Sets copy 19 of the smallest field of view.
// @retail 0x377790
void set_minimum_fov_19()
{
	g_minimum_fov_19 = k_minimum_fov;
}

// Sets copy 19 of the largest field of view.
// @retail 0x3777b0
void set_maximum_fov_19()
{
	g_maximum_fov_19 = k_maximum_fov;
}

// Sets copy 20 of the default field of view.
// @retail 0x377830
void set_default_fov_20()
{
	g_default_fov_20 = k_default_fov;
}

// Sets copy 20 of the smallest field of view.
// @retail 0x377850
void set_minimum_fov_20()
{
	g_minimum_fov_20 = k_minimum_fov;
}

// Sets copy 20 of the largest field of view.
// @retail 0x377870
void set_maximum_fov_20()
{
	g_maximum_fov_20 = k_maximum_fov;
}

// Sets copy 21 of the default field of view.
// @retail 0x3778d0
void set_default_fov_21()
{
	g_default_fov_21 = k_default_fov;
}

// Sets copy 21 of the smallest field of view.
// @retail 0x3778f0
void set_minimum_fov_21()
{
	g_minimum_fov_21 = k_minimum_fov;
}

// Sets copy 21 of the largest field of view.
// @retail 0x377910
void set_maximum_fov_21()
{
	g_maximum_fov_21 = k_maximum_fov;
}

// Sets copy 22 of the default field of view.
// @retail 0x377930
void set_default_fov_22()
{
	g_default_fov_22 = k_default_fov;
}

// Sets copy 22 of the smallest field of view.
// @retail 0x377950
void set_minimum_fov_22()
{
	g_minimum_fov_22 = k_minimum_fov;
}

// Sets copy 22 of the largest field of view.
// @retail 0x377970
void set_maximum_fov_22()
{
	g_maximum_fov_22 = k_maximum_fov;
}

// Sets copy 23 of the default field of view.
// @retail 0x377e00
void set_default_fov_23()
{
	g_default_fov_23 = k_default_fov;
}

// Sets copy 23 of the smallest field of view.
// @retail 0x377e20
void set_minimum_fov_23()
{
	g_minimum_fov_23 = k_minimum_fov;
}

// Sets copy 23 of the largest field of view.
// @retail 0x377e40
void set_maximum_fov_23()
{
	g_maximum_fov_23 = k_maximum_fov;
}

// Sets copy 24 of the default field of view.
// @retail 0x377e60
void set_default_fov_24()
{
	g_default_fov_24 = k_default_fov;
}

// Sets copy 24 of the smallest field of view.
// @retail 0x377e80
void set_minimum_fov_24()
{
	g_minimum_fov_24 = k_minimum_fov;
}

// Sets copy 24 of the largest field of view.
// @retail 0x377ea0
void set_maximum_fov_24()
{
	g_maximum_fov_24 = k_maximum_fov;
}

// Sets copy 25 of the default field of view.
// @retail 0x377f30
void set_default_fov_25()
{
	g_default_fov_25 = k_default_fov;
}

// Sets copy 25 of the smallest field of view.
// @retail 0x377f50
void set_minimum_fov_25()
{
	g_minimum_fov_25 = k_minimum_fov;
}

// Sets copy 25 of the largest field of view.
// @retail 0x377f70
void set_maximum_fov_25()
{
	g_maximum_fov_25 = k_maximum_fov;
}

// Sets copy 26 of the default field of view.
// @retail 0x377ff0
void set_default_fov_26()
{
	g_default_fov_26 = k_default_fov;
}

// Sets copy 26 of the smallest field of view.
// @retail 0x378010
void set_minimum_fov_26()
{
	g_minimum_fov_26 = k_minimum_fov;
}

// Sets copy 26 of the largest field of view.
// @retail 0x378030
void set_maximum_fov_26()
{
	g_maximum_fov_26 = k_maximum_fov;
}

// Sets copy 27 of the default field of view.
// @retail 0x378050
void set_default_fov_27()
{
	g_default_fov_27 = k_default_fov;
}

// Sets copy 27 of the smallest field of view.
// @retail 0x378070
void set_minimum_fov_27()
{
	g_minimum_fov_27 = k_minimum_fov;
}

// Sets copy 27 of the largest field of view.
// @retail 0x378090
void set_maximum_fov_27()
{
	g_maximum_fov_27 = k_maximum_fov;
}

// Sets copy 28 of the default field of view.
// @retail 0x3780b0
void set_default_fov_28()
{
	g_default_fov_28 = k_default_fov;
}

// Sets copy 28 of the smallest field of view.
// @retail 0x3780d0
void set_minimum_fov_28()
{
	g_minimum_fov_28 = k_minimum_fov;
}

// Sets copy 28 of the largest field of view.
// @retail 0x3780f0
void set_maximum_fov_28()
{
	g_maximum_fov_28 = k_maximum_fov;
}

// Sets copy 29 of the default field of view.
// @retail 0x378110
void set_default_fov_29()
{
	g_default_fov_29 = k_default_fov;
}

// Sets copy 29 of the smallest field of view.
// @retail 0x378130
void set_minimum_fov_29()
{
	g_minimum_fov_29 = k_minimum_fov;
}

// Sets copy 29 of the largest field of view.
// @retail 0x378150
void set_maximum_fov_29()
{
	g_maximum_fov_29 = k_maximum_fov;
}

// Sets copy 30 of the default field of view.
// @retail 0x378180
void set_default_fov_30()
{
	g_default_fov_30 = k_default_fov;
}

// Sets copy 30 of the smallest field of view.
// @retail 0x3781a0
void set_minimum_fov_30()
{
	g_minimum_fov_30 = k_minimum_fov;
}

// Sets copy 30 of the largest field of view.
// @retail 0x3781c0
void set_maximum_fov_30()
{
	g_maximum_fov_30 = k_maximum_fov;
}

// Sets copy 31 of the default field of view.
// @retail 0x378220
void set_default_fov_31()
{
	g_default_fov_31 = k_default_fov;
}

// Sets copy 31 of the smallest field of view.
// @retail 0x378240
void set_minimum_fov_31()
{
	g_minimum_fov_31 = k_minimum_fov;
}

// Sets copy 31 of the largest field of view.
// @retail 0x378260
void set_maximum_fov_31()
{
	g_maximum_fov_31 = k_maximum_fov;
}

// Sets copy 32 of the default field of view.
// @retail 0x378280
void set_default_fov_32()
{
	g_default_fov_32 = k_default_fov;
}

// Sets copy 32 of the smallest field of view: the lower limit for the first person camera.
// @retail 0x3782a0
void set_first_person_camera_minimum_fov()
{
	g_first_person_camera_minimum_fov = k_minimum_fov;
}

// Sets copy 32 of the largest field of view: the upper limit for the first person camera.
// @retail 0x3782c0
void set_first_person_camera_maximum_fov()
{
	g_first_person_camera_maximum_fov = k_maximum_fov;
}

// Sets copy 33 of the default field of view.
// @retail 0x3782e0
void set_default_fov_33()
{
	g_default_fov_33 = k_default_fov;
}

// Sets copy 33 of the smallest field of view.
// @retail 0x378300
void set_minimum_fov_33()
{
	g_minimum_fov_33 = k_minimum_fov;
}

// Sets copy 33 of the largest field of view.
// @retail 0x378320
void set_maximum_fov_33()
{
	g_maximum_fov_33 = k_maximum_fov;
}

// Sets copy 34 of the default field of view.
// @retail 0x378340
void set_default_fov_34()
{
	g_default_fov_34 = k_default_fov;
}

// Sets copy 34 of the smallest field of view.
// @retail 0x378360
void set_minimum_fov_34()
{
	g_minimum_fov_34 = k_minimum_fov;
}

// Sets copy 34 of the largest field of view.
// @retail 0x378380
void set_maximum_fov_34()
{
	g_maximum_fov_34 = k_maximum_fov;
}

// Sets copy 35 of the default field of view.
// @retail 0x3783a0
void set_default_fov_35()
{
	g_default_fov_35 = k_default_fov;
}

// Sets copy 35 of the smallest field of view.
// @retail 0x3783c0
void set_minimum_fov_35()
{
	g_minimum_fov_35 = k_minimum_fov;
}

// Sets copy 35 of the largest field of view.
// @retail 0x3783e0
void set_maximum_fov_35()
{
	g_maximum_fov_35 = k_maximum_fov;
}

// Sets copy 36 of the default field of view.
// @retail 0x378400
void set_default_fov_36()
{
	g_default_fov_36 = k_default_fov;
}

// Sets copy 36 of the smallest field of view.
// @retail 0x378420
void set_minimum_fov_36()
{
	g_minimum_fov_36 = k_minimum_fov;
}

// Sets copy 36 of the largest field of view.
// @retail 0x378440
void set_maximum_fov_36()
{
	g_maximum_fov_36 = k_maximum_fov;
}

// Sets copy 37 of the default field of view.
// @retail 0x378460
void set_default_fov_37()
{
	g_default_fov_37 = k_default_fov;
}

// Sets copy 37 of the smallest field of view.
// @retail 0x378480
void set_minimum_fov_37()
{
	g_minimum_fov_37 = k_minimum_fov;
}

// Sets copy 37 of the largest field of view.
// @retail 0x3784a0
void set_maximum_fov_37()
{
	g_maximum_fov_37 = k_maximum_fov;
}

// Sets copy 38 of the default field of view.
// @retail 0x3786c0
void set_default_fov_38()
{
	g_default_fov_38 = k_default_fov;
}

// Sets copy 38 of the smallest field of view.
// @retail 0x3786e0
void set_minimum_fov_38()
{
	g_minimum_fov_38 = k_minimum_fov;
}

// Sets copy 38 of the largest field of view.
// @retail 0x378700
void set_maximum_fov_38()
{
	g_maximum_fov_38 = k_maximum_fov;
}

// Sets copy 39 of the default field of view.
// @retail 0x3787a0
void set_default_fov_39()
{
	g_default_fov_39 = k_default_fov;
}

// Sets copy 39 of the smallest field of view.
// @retail 0x3787c0
void set_minimum_fov_39()
{
	g_minimum_fov_39 = k_minimum_fov;
}

// Sets copy 39 of the largest field of view.
// @retail 0x3787e0
void set_maximum_fov_39()
{
	g_maximum_fov_39 = k_maximum_fov;
}

// Sets copy 40 of the default field of view.
// @retail 0x378890
void set_default_fov_40()
{
	g_default_fov_40 = k_default_fov;
}

// Sets copy 40 of the smallest field of view.
// @retail 0x3788b0
void set_minimum_fov_40()
{
	g_minimum_fov_40 = k_minimum_fov;
}

// Sets copy 40 of the largest field of view.
// @retail 0x3788d0
void set_maximum_fov_40()
{
	g_maximum_fov_40 = k_maximum_fov;
}
