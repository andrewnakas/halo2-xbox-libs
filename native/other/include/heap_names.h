// Read after port.h in front of these sources: the names that the base library needs, and one of its own for a function that the C library of a PC has, too.
#pragma once
#include "base_names.h"

#define atexit(function) title_atexit(function)
