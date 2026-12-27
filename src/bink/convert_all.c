// The converters as they were compiled: convert.c and all pixel formats in one source file, each format in a section of its
// own. The functions that copy a whole picture need this file: they pass the first argument of the static function
// convert_picture in a register, which the compiler does only when it sees all callers. Each part also compiles alone.
// @flags /O2
#include "convert.c"

#include "convert_end.h"
#include "convert_rgb32.c"
#include "convert_end.h"
#include "convert_rgba32.c"
#include "convert_end.h"
#include "convert_rgb16.c"
#include "convert_end.h"
#include "convert_rgba4444.c"
#include "convert_end.h"
#include "convert_rgba5551.c"
#include "convert_end.h"
#include "convert_yuy2.c"
