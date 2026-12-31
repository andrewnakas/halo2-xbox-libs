//== #define COLOR
// `y` points into g_parts_32, and with a color difference of -258 to a place in front of it. The original finds a 0 there.
#define PART_32(y, difference) ((y) + (difference) < g_parts_32 ? 0 : (y)[difference])
#define COLOR(y, b, g, r, alpha) (PART_32(y, r) << 8 | y[g]) << 8 | PART_32(y, b)
