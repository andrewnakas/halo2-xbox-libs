// What the files that other_processor.py makes for a library give to other_processor.c.
#include <stdint.h>
#include <string.h>

typedef uint64_t (*call)(const uint64_t *arguments);

extern const call g_calls[];          // a function for each C version that a test calls directly: it takes the arguments out of the numbers
extern const int g_call_count;
extern void *const g_variables[];     // the global variables that the tests set or read
extern const int g_variable_count;

static inline float float_of(uint64_t bits)
{
	uint32_t low = (uint32_t)bits;
	float value;

	memcpy(&value, &low, sizeof value);
	return value;
}

static inline double double_of(uint64_t bits)
{
	double value;

	memcpy(&value, &bits, sizeof value);
	return value;
}

static inline uint64_t bits_of_float(float value)
{
	uint32_t bits;

	memcpy(&bits, &value, sizeof bits);
	return bits;
}

static inline uint64_t bits_of_double(double value)
{
	uint64_t bits;

	memcpy(&bits, &value, sizeof bits);
	return bits;
}
