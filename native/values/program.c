// Tries the reader out for test_values.py: takes a small list of values from the executable that the test makes up, and says of which variables it has read
// something else than the test has put there. It says no more than their names, because somebody may start it with a real executable. The first argument is the
// path of the file; without one values_read asks the environment.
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
// Byte fields need no padding. The next record starts at an odd address.
typedef char triple[3];
WRITABLE(triple, g_triples, 2);
RECORDS(g_triples, 2, 0x3e0402, "bbb")
WRITABLE(struct s_row, g_rows, 3) = { { .place = &k_ours }, { .place = 0 }, { .place = &k_ours } };
RECORDS(g_rows, 3, 0x4086c0, "bwatdb")
// In a packed record the word follows the byte immediately. The next record starts seven bytes later.
typedef unsigned char packed_row[7];
WRITABLE(packed_row, g_packed, 2);
RECORDS(g_packed, 2, 0x408700, "pbwd")

// What the test puts there: IN_MEMORY in test_values.py.
static const unsigned char k_bytes[3] = { 1, 2, 250 };
static const unsigned short k_words[5] = { 10, 20, 30, 40, 50000 };
static const float k_floats[4] = { 0.5f, -1.25f, 3, 1e10f };
static const double k_doubles[2] = { 0.1, -2e-300 };
static const char k_letters[6] = { 'n', 'u', 'm', 'b', 'e', 'r' };
static const packed_row k_packed[2] = { { 1, 2, 3, 4, 5, 6, 7 }, { 8, 9, 10, 11, 12, 13, 14 } };
static const struct s_row k_rows[3] = { { 5, 500, &k_ours, "first", 50000, 55 }, { 6, 600, 0, 0, 60000, 66 }, { 7, 700, &k_ours, "second one", 70000, 77 } };

static int is_same_row(const struct s_row *a, const struct s_row *b)
{
	return a->small == b->small && a->middle == b->middle && a->place == b->place && a->large == b->large && a->last == b->last
		&& (a->text == NULL || b->text == NULL ? a->text == b->text : strcmp(a->text, b->text) == 0);
}

static int g_others;                   // variables with other values

static void look_at(const char *name, int is_right)
{
	if (!is_right)
		printf("%s has another value than the test has put there\n", name);
	g_others += !is_right;
}

int main(int count, char **arguments)
{
	const char *wrong = values_read(count > 1 ? arguments[1] : NULL);

	if (wrong != NULL)
	{
		printf("%s\n", wrong);
		return 1;
	}
	// A layout check always needs a file. A second read can use the values already loaded.
	look_at("empty path", values_check_executable("") != NULL);
	look_at("cached values", values_read("") == NULL);
#define LOOK_AT(name, right) look_at(#name, sizeof(name) == sizeof(right) && memcmp(name, right, sizeof(right)) == 0)
	LOOK_AT(g_bytes, k_bytes);
	LOOK_AT(g_words, k_words);
	LOOK_AT(g_floats, k_floats);
	LOOK_AT(g_doubles, k_doubles);
	LOOK_AT(g_letters, k_letters);
	LOOK_AT(writable_g_triples, k_letters);
	LOOK_AT(writable_g_packed, k_packed);
	for (int i = 0; i < 3; i++)
		look_at("g_rows", is_same_row(&writable_g_rows[i], &k_rows[i]));
	if (g_others == 0)
		printf("all values have come\n");
	return g_others == 0 ? 0 : 3;
}
