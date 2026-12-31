// The numbers and texts that the libraries take from the executable of the game, because their sources do not have them: the user's own copy of the game does.
// A file from_executable.c of a library, such as native/wmadec/from_executable.c, has a line for each variable: what it holds, its name, how many there are, and
// where the executable has them. values_read opens the executable and fills all variables in whose lines are in the program. Begin with values_need, which most
// programs call first.
//
// A line has no value, and neither prints values.c one. What a source leaves out on purpose, such as a key, has no line: then the library says so itself.
#pragma once

#ifdef __cplusplus
#define _Static_assert static_assert
extern "C" {
#endif

// Reads all values from the executable at `path`, in place, and closes it. With 0 for the path the variable RETAIL_XBE of the environment says where it is.
// Returns 0, or a sentence that says what is wrong; then the variables must not be used. Without any line in the program it needs no executable.
const char *values_read(const char *path);

// The same for a program that cannot go on without them: if something is wrong, it prints the sentence to the standard error output and ends with 2.
#ifndef k_around_the_original
void values_need(void);
#else                                  // the program of a test that calls the original, which has its values
static inline void values_need(void) {}
#endif

// The head of a function that runs by itself before `main`. A library calculates in one what follows from a formula to the last bit; that needs no executable.
#define AT_THE_START(name) __attribute__((constructor)) static void name(void)

// ---- the lines

typedef struct s_value                 // one line
{
	void *variable;
	const char *name;
	unsigned int address;              // of the first record, when the game runs
	unsigned int count;                // of the records, one behind the other
	unsigned int size;                 // of a record here, in bytes. One with addresses is longer where these have 64 bits
	const char *form;                  // what a record consists of, see RECORDS; 0: numbers of `size` bytes each; "": it is calculated, and nothing is read
	struct s_value *next;
} s_value;

// Puts a line into the list of values_read. Runs by itself before `main`.
void values_note(s_value *value);

// Returns the first line of the list, for the test that compares all of them with the original: native/tests/compare_values.h.
const s_value *values_first(void);

#define NOTE_VALUE(name, variable, count, address, form) \
	AT_THE_START(note_##name) \
	{ \
		static s_value value = { variable, #name, address, count, sizeof(variable[0]), form, 0 }; \
		values_note(&value); \
	}

// A variable that has nothing but numbers of one type, or letters. The line is its definition, too. It stands at a multiple of 16, for the instructions that
// take four floats at once.
#define NUMBERS(type, name, count, address) \
	type name[count] __attribute__((aligned(16))); \
	NOTE_VALUE(name, name, count, address, 0)

// A variable whose records also have addresses. FILLED(type, name, count) defines it, with names for what it points to, and this line has the rest read. The
// form has a letter for each member of a record:
//   b, w, d   a number of 1, 2 or 4 bytes
//   a         the address of a variable or a function: the reader leaves it alone
//   t         the address of a text that ends with a 0: the member gets the address of a copy in memory
//   p         in front of the others: the members have no gaps between them
#define RECORDS(name, count, address, form) NOTE_VALUE(name, filled_##name, count, address, form)

// A variable that is calculated, and where the original has the same numbers. Nothing is read: the line is for the test.
#define CALCULATED(type, name, variable, count, address) \
	_Static_assert(sizeof(variable[0]) == sizeof(type), #name); \
	NOTE_VALUE(name, variable, count, address, "")

// A header may say that the variable is constant. The reader writes to it, so its definition is not: it has a name of its own here, and that one for the linker.
#define FILLED(type, name, count) type filled_##name[count] LINKED_AS(name)

#ifdef __cplusplus
}
#endif
