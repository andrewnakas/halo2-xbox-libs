//== in front
// convert.c defines convert_picture as static, and this header declares it without that word. gcc only takes it if the first declaration has it.
#include "bink_lib.h"
struct s_converter;
static void convert_picture(u8 *to, u32 x, u32 y, s32 pitch, u8 *planes, u32 from_x, s32 from_y, u32 width, u32 height,
	u32 plane_width, u32 plane_height, u32 flags, u8 *alpha, struct s_converter *converter);
//== #define BLUE_16
// The index can be -258, see convert_body.h. The original finds a 0 there, as it does at -256.
#define IN_TABLE(i) ((i) < -256 ? -256 : (i))
#define BLUE_16(i) g_blue_16_table[256 + IN_TABLE(i)]
//== #define GREEN_16
#define GREEN_16(i) g_green_16_table[256 + IN_TABLE(i)]
//== #define RED_16
#define RED_16(i) g_red_16_table[256 + IN_TABLE(i)]
