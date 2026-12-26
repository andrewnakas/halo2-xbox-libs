// The audio decoder's transforms: Takuya Ooura's split-radix FFT package (version of 1999, "You may use, copy, modify this code for
// any purpose and without fee") in orig/fftsg.c, built with single precision and file-local functions. Two changes there, both
// from retail: 0.5 is 0.5f and atan(1.0) is written out.
// @flags /O2
// @symbol makewt 0x36d450
// @symbol makect 0x36d5a0
// @symbol bitrv2 0x36d620
// @symbol bitrv2conj 0x36da60
// @symbol bitrv216 0x36df20
// @symbol bitrv216neg 0x36e000
// @symbol bitrv208 0x36e130
// @symbol bitrv208neg 0x36e180
// @symbol cftf1st 0x36e200
// @symbol cftb1st 0x36ea60
// @symbol cftmdl1 0x36f2e0
// @symbol cftmdl2 0x36f6b0
// @symbol cftf161 0x36fc20
// @symbol cftf162 0x3701b0
// @symbol cftf081 0x370800
// @symbol cftf082 0x3709f0
// @symbol cftf040 0x370c10
// @symbol cftb040 0x370cb0
// @symbol rftfsub 0x370d50
// @symbol rftbsub 0x370e10
// @symbol dctsub 0x370ed0
// @symbol cftfx41 0x3710b0
// @symbol cftexp1 0x371120
// @symbol cftexp2 0x371520
// @symbol cftrec1 0x3719c0
// @symbol cftrec2 0x371a60
// @symbol cftfsub 0x371b00
// @symbol cftbsub 0x371c30
// @symbol rdft 0x371d60
// @symbol ddct 0x371ea0

#include <math.h>
#define double float
#define REAL float
// file-local, except for the two entries: that is what gives them their register arguments
#define rdft __stdcall rdft
#define ddct __stdcall ddct
#include "orig/fft_static.h"
#include "orig/fftsg.c"
