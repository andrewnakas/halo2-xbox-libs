//== #define COLOR_ONCE
#define COLOR_ONCE(y, b, g, r, alpha) ((*alpha << 8 | PART_32(y, r)) << 8 | y[g]) << 8 | PART_32(y, b)     // as in convert_rgb32.c
