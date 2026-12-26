// The colour conversion of the movie player as it was compiled: the driver and all pixel formats in one source file, each format in a
// section of its own. The functions that copy a whole picture need this file: they pass the first argument of the driver's static
// function 3e9c70 in a register, which the compiler does only when it sees all callers. The parts also compile alone.
// @flags /O2
#include "3e97e0.c"

#define function_3e9c70 copy_picture_3e9c70

#include "convert_end.h"
#include "3ecfc0.c"
#include "convert_end.h"
#include "3ee160.c"
#include "convert_end.h"
#include "3ef5c0.c"
#include "convert_end.h"
#include "3f0820.c"
#include "convert_end.h"
#include "3f1d00.c"
#include "convert_end.h"
#include "3f3220.c"
