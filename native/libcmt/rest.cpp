// What the mathematics of the C library asks for and no source gives that is built here. What the library asks of `crt` besides, and does without in a program
// that has no `crt`, is in the folder alone/.
#include "crt_math.h"

extern "C"
{
	// The control word says how results are rounded and which errors are only reported by the result; k_x87_usual is what the console begins with.
	unsigned short crt_control_word = k_x87_usual, crt_status_word;

	void _87except(int operation, _exception *error, unsigned short *control_word);

	// Gets the errors of the functions in in_c/libcmt/math_*.c. The original's assembly gives them to _87except with a record like this.
	double math_error(int operation, int error, double x, double y, double result)
	{
		_exception record = { error, 0, x, y, result };
		_87except(operation, &record, &crt_control_word);
		return record.retval;
	}
}
