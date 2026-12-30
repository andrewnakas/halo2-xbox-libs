// The transforms of the track decoder: Takuya Ooura's split-radix FFT package (version of 1999, "You may use, copy, modify this
// code for any purpose and without fee") in orig/fftsg.c, built with single precision and file-local functions. Two changes
// there, because the original's code has them: 0.5 is 0.5f and atan(1.0) is written out. Begin with rdft and ddct; the package's
// comments say what they calculate.
//
// The complex transform goes in steps. A step combines values that lie a quarter of the data apart; then each quarter is
// transformed by itself. Such a part is of the first or of the second kind; the two take different factors from the table. The
// quarters of a part of the first kind are of the kinds 1, 2, 1, 1, and those of the second kind 1, 2, 1, 2.
// @flags /O2
// @symbol makewt 0x36d450        fills the table of cosines and sines for the complex transform
// @symbol makect 0x36d5a0        fills the table of cosines for rdft and ddct
// @symbol bitrv2 0x36d620        puts each complex value where its index points with the bits in reversed order
// @symbol bitrv2conj 0x36da60    the same, and turns the sign of the imaginary parts
// @symbol bitrv216 0x36df20      the order of bitrv2 for 16 complex values, their signs stay
// @symbol bitrv216neg 0x36e000   the order that the backward transform needs, for 16 complex values
// @symbol bitrv208 0x36e130      the order of bitrv2 for 8 complex values, their signs stay
// @symbol bitrv208neg 0x36e180   the order that the backward transform needs, for 8 complex values
// @symbol cftf1st 0x36e200       first step of the forward transform
// @symbol cftb1st 0x36ea60       first step of the backward transform
// @symbol cftmdl1 0x36f2e0       a middle step, first kind
// @symbol cftmdl2 0x36f6b0       a middle step, second kind, with other factors
// @symbol cftf161 0x36fc20       a transform of 16 values, first kind
// @symbol cftf162 0x3701b0       a transform of 16 values, second kind
// @symbol cftf081 0x370800       a transform of 8 values, first kind
// @symbol cftf082 0x3709f0       a transform of 8 values, second kind
// @symbol cftf040 0x370c10       a forward transform of 4 values
// @symbol cftb040 0x370cb0       a backward transform of 4 values
// @symbol rftfsub 0x370d50       from the complex to the real transform, forward
// @symbol rftbsub 0x370e10       from the real to the complex transform, backward
// @symbol dctsub 0x370ed0        turns between the cosine transform and the real one
// @symbol cftfx41 0x3710b0       the last steps for 64 or 128 numbers, which are 32 or 64 complex values
// @symbol cftexp1 0x371120       all steps after the first, one after the other, first kind
// @symbol cftexp2 0x371520       the same for the second kind
// @symbol cftrec1 0x3719c0       the same as cftexp1 for long ones: one step, then cftrec1 or cftrec2 for each quarter
// @symbol cftrec2 0x371a60       the same as cftexp2 for long ones: one step, then cftrec1 or cftrec2 for each quarter
// @symbol cftfsub 0x371b00       the whole complex transform, forward
// @symbol cftbsub 0x371c30       the whole complex transform, backward
// @symbol rdft 0x371d60          the Fourier transform of real values, forward or backward; an entry
// @symbol ddct 0x371ea0          the cosine transform, forward or backward; an entry

#include <math.h>
#define double float

// file-local, except for the two entries: that is what gives them their register arguments
#define rdft __stdcall rdft
#define ddct __stdcall ddct
#include "orig/fft_static.h"
#include "orig/fftsg.c"
