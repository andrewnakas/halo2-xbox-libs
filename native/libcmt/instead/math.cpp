//== in front
extern "C" unsigned short crt_control_word;       // see float_control.cpp here
//== _frnd
	switch (crt_control_word & k_x87_rounding)
	{
	case k_x87_nearest: result = rint(x); break;
	case k_x87_down: result = __builtin_floor(x); break;
	case k_x87_up: result = __builtin_ceil(x); break;
	default: result = trunc(x); break;
	}
