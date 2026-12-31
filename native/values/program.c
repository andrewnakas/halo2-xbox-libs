// Shows the reader at work, for its test: a small list of values, which test_values.py puts into an executable of its own making, and what has come into the
// variables. The first argument is the path of the executable; without one values_read asks the environment.
#include "values.h"

static const int k_ours = 7;

struct s_row
{
	unsigned char small;
	unsigned short middle;
	const int *place;                  // of a variable of this program
	const char *text;
	unsigned int large;
	unsigned char last;
};

NUMBERS(unsigned char, g_bytes, 3, 0x379c64)
NUMBERS(unsigned short, g_words, 5, 0x3873a2)
NUMBERS(float, g_floats, 4, 0x3a0630)
NUMBERS(double, g_doubles, 2, 0x3ccfe8)
NUMBERS(char, g_letters, 6, 0x3e0402)
FILLED(struct s_row, g_rows, 3) = { { .place = &k_ours }, { .place = 0 }, { .place = &k_ours } };
RECORDS(g_rows, 3, 0x4086c0, "bwatdb")

int main(int count, char **arguments)
{
	const char *wrong = values_read(count > 1 ? arguments[1] : 0);

	if (wrong != NULL)
	{
		printf("%s\n", wrong);
		return 1;
	}
	printf("bytes %d %d %d\n", g_bytes[0], g_bytes[1], g_bytes[2]);
	printf("words %d %d %d %d %d\n", g_words[0], g_words[1], g_words[2], g_words[3], g_words[4]);
	printf("floats %g %g %g %g\n", g_floats[0], g_floats[1], g_floats[2], g_floats[3]);
	printf("doubles %.17g %.17g\n", g_doubles[0], g_doubles[1]);
	printf("letters %.6s\n", g_letters);
	for (int i = 0; i < 3; i++)
	{
		const struct s_row *row = &filled_g_rows[i];
		printf("row %d %d %d %s %u %d\n", row->small, row->middle, row->place ? *row->place : 0, row->text ? row->text : "none", row->large, row->last);
	}
	return 0;
}
