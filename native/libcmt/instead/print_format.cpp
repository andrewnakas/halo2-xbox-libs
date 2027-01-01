//== in front
#include "next_argument.h"
//== line: 				if ((flags & _format_octal_zero) && (*text.bytes != '0' || length == 0))
				// the length first: a number without digits has none that could be looked at. The result is the same
				if ((flags & _format_octal_zero) && (length == 0 || *text.bytes != '0'))
