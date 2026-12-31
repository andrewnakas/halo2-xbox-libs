// Where the original throws an exception, because there is no memory for a new object. No run comes here: a compiler of today has machinery of its own for
// that.
#include "console.h"

namespace std { void _Nomemory() { stop_with("there is no memory for a new object", 0); } }
