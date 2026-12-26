// Low-rate speech codec: vector quantization in two stages of two values; the second stage works on what the first left over, turned
// by the angle that belongs to the first code.
// @flags /O2 /QIf
#include "nelly_lib.h"

int Dim2VectorQuantize(const float *values, const float *table, int count);
void Dim2VectorLUT(int code, const float *table, int count, float *values);

static __inline const float *choose_table(int code, const float *usual, const float *other, int special_count, const int *special)
{
	int i;

	for (i = 0; i < special_count; i++)
		if (special[i] == code)
			return other;
	return usual;
}

static __inline float distance_2(const float *a, const float *b)
{
	float sum, d;

	d = a[0] - b[0];
	sum = d * d;
	d = a[1] - b[1];
	sum += d * d;
	return sum;
}

// divides by the rotation, a complex number
static __inline void turn_back(const float *from, const float *rotation, float *to)
{
	float scale = 1.0f / (rotation[0] * rotation[0] + rotation[1] * rotation[1]);
	float x = (from[0] * rotation[0] - from[1] * rotation[1]) * scale;
	float y = ((from[1] * rotation[0]) + from[0] * rotation[1]) * scale;

	to[0] = x;
	to[1] = y;
}

void RS2StageVQ2Dec(int *codes, float *values, int count, const float *table, const float *rotations, int count_2, const float *table_2a,
	const float *table_2b, int special_count, const int *special)
{
	float rest[2];
	float turned[2];

	Dim2VectorLUT(codes[0], table, count, values);
	Dim2VectorLUT(codes[1], choose_table(codes[0], table_2a, table_2b, special_count, special), count_2, rest);
	turn_back(rest, &rotations[codes[0] * 2], turned);
	values[0] += turned[0];
	values[1] += turned[1];
}

static void function_352640(const float *values, const float *table, int count, int kept, int *indices)
{
	float best[2];
	float distance;
	int i, k;

	for (k = 0; k < kept; k++)
	{
		indices[k] = 0;
		best[k] = 3.40282e38f;
	}
	for (i = 0; i < count; i++)
	{
		distance = distance_2(values, table);
		table += 2;
		if (distance < best[kept - 1])
		{
			for (k = kept - 1; k > 0 && distance <= best[k - 1]; k--)
			{
				best[k] = best[k - 1];
				indices[k] = indices[k - 1];
			}
			best[k] = distance;
			indices[k] = i;
		}
	}
}

void RS2StageVQ2Enc(int *codes, float *values, int kept, int count, const float *table, const float *rotations, int count_2,
	const float *table_2a, const float *table_2b, int special_count, const int *special)
{
	int indices[2];
	float result[2];
	float vector[2];
	float rest[2];
	float turned[2];
	float a, b, distance;
	float best = 3.40282e38f;
	const float *table_2;
	int i, code, code_2;

	function_352640(values, table, count, kept, indices);
	for (i = 0; i < kept; i++)
	{
		code = indices[i];
		Dim2VectorLUT(code, table, count, vector);
		a = values[0] - vector[0];
		b = values[1] - vector[1];
		rest[0] = a * rotations[code * 2] + b * rotations[code * 2 + 1];
		rest[1] = b * rotations[code * 2] - a * rotations[code * 2 + 1];
		table_2 = choose_table(code, table_2a, table_2b, special_count, special);
		code_2 = Dim2VectorQuantize(rest, table_2, count_2);
		Dim2VectorLUT(code_2, table_2, count_2, rest);
		turn_back(rest, &rotations[code * 2], turned);
		vector[0] += turned[0];
		vector[1] += turned[1];
		distance = distance_2(values, vector);
		if (distance < best)
		{
			best = distance;
			codes[0] = code;
			codes[1] = code_2;
			result[0] = vector[0];
			result[1] = vector[1];
		}
	}
	values[0] = result[0];
	values[1] = result[1];
}
