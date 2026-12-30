// The Fourier transform inside of the audio decoder.
//
// The C version of the assembly in src/wmadec/transform.c. (fourier_transform there is C already and gives the same, but for the last bits and for
// two numbers alone, see below.)
#include <math.h>
#include "decoder.h"

// The sines and cosines of the angles 0, a, 2a, 3a ... Each comes from the two before it:
//   cos((k + 1) * a) = cos((k - 1) * a) - 2 * sin(a) * sin(k * a),  sin((k + 1) * a) = sin((k - 1) * a) + 2 * sin(a) * cos(k * a)
typedef struct s_angles
{
	float cosine, sine;                  // of the next angle
	float next_cosine, next_sine;        // of the one after it
	float twice;                         // 2 * sin(a)
} s_angles;

static void step_angle(s_angles *angles)
{
	float cosine = angles->cosine - angles->twice * angles->next_sine;
	float sine = angles->sine + angles->twice * angles->next_cosine;

	angles->cosine = angles->next_cosine;
	angles->sine = angles->next_sine;
	angles->next_cosine = cosine;
	angles->next_sine = sine;
}

// Replaces two complex numbers by their sum and their difference.
static void sum_and_difference(float *p, float *q)
{
	float re = p[0] - q[0], im = p[1] - q[1];

	p[0] += q[0];
	p[1] += q[1];
	q[0] = re;
	q[1] = im;
}

// Turns a complex number by an angle.
static void turn(float *q, float cosine, float sine)
{
	float re = q[0], im = q[1];

	q[0] = re * cosine - im * sine;
	q[1] = im * cosine + re * sine;
}

static void exchange(float *p, float *q)
{
	float re = p[0], im = p[1];

	p[0] = q[0];
	p[1] = q[1];
	q[0] = re;
	q[1] = im;
}

// Calculates the Fourier transform of n = 2^bits complex numbers z in place, each a real part and then an imaginary part: result number m is the sum
// of z[k] * e^(-2*pi*j*k*m/n) over all k, where j is the imaginary unit.
// Stands for fourier_transform_sse (0x3911d1). That one hands over to fourier_transform if `values` is at no multiple of 16 bytes, so there the last
// bits differ from these. As in the original two numbers (bits = 1) at a multiple of 16 stay as they are, which is not their transform; the smallest
// block has 64.
void fourier_transform_sse(float *values, int bits)
{
	int count = 1 << bits, step, i, j;
	double angle = -3.141592653589793 / count, sine = sin(angle), cosine = cos(angle);

	if (count < 2 || (count == 2 && (uintptr_t)values % 16 == 0))
	{
		return;
	}

	// Each pass makes of the transform of a block of `step` numbers two transforms of half as many. Of two numbers that lie half a block apart the
	// sum goes to the first half, whose transform gives the block's results with even numbers, and the difference to the second one, which gives
	// those with odd numbers. The difference of the pair j is turned clockwise by j parts of a circle of `step`, so for the next pass the angle is
	// twice as large.
	for (step = count; step > 2; step /= 2)
	{
		int half = step / 2;
		double twice = 2.0 * sine, single = sine;
		s_angles angles;

		sine = cosine * twice;
		cosine = 1.0 - single * twice;
		angles.cosine = 1.0f;
		angles.sine = 0.0f;
		angles.next_cosine = (float)cosine;
		angles.next_sine = (float)sine;
		angles.twice = (float)(2.0 * sine);
		for (j = 0; j < half; j++)
		{
			for (i = j; i < count; i += step)
			{
				float *p = values + 2 * i, *q = values + 2 * (i + half);

				sum_and_difference(p, q);
				if (j > 0)
				{
					turn(q, angles.cosine, angles.sine);
				}
				else
				{
					// The angle 0. The original adds 0, which makes a 0 of a -0.
					q[0] += 0.0f;
					q[1] += 0.0f;
				}
			}
			step_angle(&angles);
		}
	}

	// The last pass is for neighbors and turns nothing.
	for (i = 0; i < count; i += 2)
	{
		sum_and_difference(values + 2 * i, values + 2 * (i + 1));
	}

	// The results lie in bit-reversed order now: each goes to the place whose number has the same bits backward. j is i backward: it is counted up
	// from its highest bit.
	for (i = 0, j = 0; i < count; i++)
	{
		int bit = count / 2;

		if (i < j)
		{
			exchange(values + 2 * i, values + 2 * j);
		}
		while (bit > 0 && (j & bit) != 0)
		{
			j -= bit;
			bit /= 2;
		}
		j += bit;
	}
}
