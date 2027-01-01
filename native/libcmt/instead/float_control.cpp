//== in front
// The control word and the status word of the coprocessor. Not every processor has one, so here they are two variables: they tell the functions of
// this library how to round and what to report (_frnd in math.cpp, math_error in native/libcmt/rest.cpp), but calculations do not change them.
extern "C" unsigned short crt_control_word, crt_status_word;
//== _clearfp
	status = crt_status_word;
	crt_status_word = 0;
//== _control87
	control = crt_control_word;
//== _control87, piece 2
	crt_control_word = (unsigned short)changed;
//== _statfp
	status = crt_status_word;
//== _clrfp
	status = crt_status_word;
	crt_status_word = 0;
//== _ctrlfp
	old = crt_control_word;
//== _ctrlfp, piece 2
	crt_control_word = (unsigned short)now;
//== _set_statfp, all of it
	crt_status_word |= flags;
//== _fpmath
	crt_status_word = 0;
