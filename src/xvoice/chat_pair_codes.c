// Chat codec: a pair of values becomes two numbers (pair_quantize) and comes back (pair_dequantize): vector quantization in two stages.
// The first number is the place of a near pair in a table, the second one that of a correction in another table. Each pair of the first
// table has a rotation and a scale of its own for the corrections, and can use a separate correction table. The encoder tries the two nearest
// pairs of the first table, each with its best correction, and keeps the two numbers that come closest.
// @flags /O2 /QIf
#include "chat_codec.h"

#define k_largest_float 3.40282e38f

// Returns the table of the second stage: `other` if the first number is one of the special ones, else `usual`.
static __inline const float *choose_table(int code, const float *usual, const float *other, int special_count, const int *special)
{
	int i;

	for (i = 0; i < special_count; i++)
		if (special[i] == code)
			return other;
	return usual;
}

// Returns the square of the distance between two pairs.
static __inline float distance_2(const float *a, const float *b)
{
	float sum, d;

	d = a[0] - b[0];
	sum = d * d;
	d = a[1] - b[1];
	sum += d * d;
	return sum;
}

// Takes the turn and the scale of the second table back: as complex numbers, divides a pair by the conjugate of `rotation`.
static __inline void turn_back(const float *from, const float *rotation, float *to)
{
	float scale = 1.0f / (rotation[0] * rotation[0] + rotation[1] * rotation[1]);
	float x = (from[0] * rotation[0] - from[1] * rotation[1]) * scale;
	float y = ((from[1] * rotation[0]) + from[0] * rotation[1]) * scale;

	to[0] = x;
	to[1] = y;
}

// Adds the pair `code` of the second table to `values`, with the turn and the scale of `rotation` taken back: the last step of both
// functions, so that the encoder has the same pair as the decoder.
#define ADD_SECOND_PAIR(code, table, count, rotation, values) \
	pair_get(code, table, count, rest); \
	turn_back(rest, rotation, turned); \
	values[0] += turned[0]; \
	values[1] += turned[1];

// Makes the pair for two numbers: one from the first table, plus one from the second, turned and scaled by what belongs to the
// first number.
// @retail 0x352570
void pair_dequantize(int *codes, float *values, int count, const float *table, const float *rotations, int count_2, const float *table_2,
	const float *special_table_2, int special_count, const int *special)
{
	float rest[2];
	float turned[2];

	pair_get(codes[0], table, count, values);
	ADD_SECOND_PAIR(codes[1], choose_table(codes[0], table_2, special_table_2, special_count, special), count_2,
		&rotations[codes[0] * 2], values)
}

// Finds the places of the `kept` nearest pairs in a table, the nearest first. `kept` is at most 2.
// @retail 0x352640
static void pair_find_best(const float *values, const float *table, int count, int kept, int *indices)
{
	float best[2];
	float distance;
	int i, k;

	for (k = 0; k < kept; k++)
	{
		indices[k] = 0;
		best[k] = k_largest_float;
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

// Finds the two numbers for a pair of values: tries the `kept` nearest pairs of the first table (1 or 2 of them), each with
// the best one of the second. `values` is then what the decoder will have.
// @retail 0x3527e0
void pair_quantize(int *codes, float *values, int kept, int count, const float *table, const float *rotations, int count_2,
	const float *table_2, const float *special_table_2, int special_count, const int *special)
{
	int indices[2];
	float result[2];
	float vector[2];
	float rest[2];
	float turned[2];
	float a, b, distance;
	float best = k_largest_float;
	const float *second_table;
	int i, code, code_2;

	pair_find_best(values, table, count, kept, indices);
	for (i = 0; i < kept; i++)
	{
		code = indices[i];
		pair_get(code, table, count, vector);
		// what the first table left over, turned and scaled: times the conjugate of the rotation; there the second table is searched
		a = values[0] - vector[0];
		b = values[1] - vector[1];
		rest[0] = a * rotations[code * 2] + b * rotations[code * 2 + 1];
		rest[1] = b * rotations[code * 2] - a * rotations[code * 2 + 1];
		second_table = choose_table(code, table_2, special_table_2, special_count, special);
		code_2 = pair_find_nearest(rest, second_table, count_2);
		ADD_SECOND_PAIR(code_2, second_table, count_2, &rotations[code * 2], vector)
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
