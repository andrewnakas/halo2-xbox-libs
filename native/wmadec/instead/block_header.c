//== in front
// wmadec_lib.h declares a function of this name, and this source has a static one of its own
#include "wmadec_lib.h"
#define float_truncate truncate_here
//== float_truncate
	return (int)value;
