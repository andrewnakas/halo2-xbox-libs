// Reads the tables of the libraries from the executable of the game, the user's own default.xbe, when a program starts: the sources of the libraries only
// declare them.
//
// A program calls values_read, or values_read_or_end if it cannot go on without them, before the first function of a library. What is read stands in lists: a
// file from_executable.c of a library, such as native/wmadec/from_executable.c, has a line for each variable, with its name, how much it holds, and where the
// executable has that. Only the lists of the libraries that are in the program count.
//
// A line has no value, and nothing here prints one. What the sources leave out on purpose, such as a key, has no line.
#pragma once

#ifdef __cplusplus
#define _Static_assert static_assert
extern "C" {
#endif

// Fills all variables in from the executable at `path`, or if that is null from the one that the variable RETAIL_XBE of the environment names. Returns null, or
// a sentence that tells the user what is wrong and what to do; then the variables must not be used. A program without any list needs no executable. On Windows
// a path is in UTF-8, or in the letters that `main` gets.
const char *values_read(const char *path);

// The same, but if something is wrong it prints the sentence to the standard error output and ends the program with 2.
#ifndef k_around_the_original
void values_read_or_end(void);
#else                                  // the program of a test that calls the original, which has its values
static inline void values_read_or_end(void) {}
#endif

// Tells whether this is the executable that the libraries need, and reads no value. Returns null, or the sentence of values_read.
const char *values_check_executable(const char *path);

// The head of a function that runs by itself before `main`. A library calculates in one what follows from a formula to the last bit; that needs no executable.
#define BEFORE_MAIN(name) __attribute__((constructor)) static void name(void)

// ---- the lines

typedef struct s_value                 // one line
{
	void *variable;
	const char *name;
	unsigned int address;              // of the first record, when the game runs
	unsigned int count;                // of the records, one behind the other
	unsigned int size;                 // of a record here, in bytes. One with addresses is longer where these have 64 bits
	const char *form;                  // what a record consists of, see RECORDS; null if each is one number
	int is_calculated;                 // then nothing is read, and the line is only for the test
	struct s_value *next;
} s_value;

// Puts a line into the list of values_read.
void values_add(s_value *value);

// Returns the first line of the list, for the test that compares all of them with the original: native/tests/compare_values.h.
const s_value *values_first(void);

#define ADD_VALUE(name, variable, count, address, form, is_calculated) \
	BEFORE_MAIN(add_##name) \
	{ \
		static s_value value = { variable, #name, address, count, sizeof(variable[0]), form, is_calculated, 0 }; \
		values_add(&value); \
	}

// A variable that has nothing but numbers of one type, or letters. The line is its definition, too. It stands at a multiple of 16, for the instructions that
// take four floats at once.
#define NUMBERS(type, name, count, address) \
	type name[count] __attribute__((aligned(16))); \
	ADD_VALUE(name, name, count, address, 0, 0)

// Defines a variable that a header may declare as a constant. Here somebody writes to it, so it is none, and has a name of its own, writable_name; the linker
// knows it by the name in the header.
#define WRITABLE(type, name, count) type writable_##name[count] LINKED_AS(name)

// A variable whose records also have addresses. WRITABLE defines it, with names for what it points to, and this line has the rest read. The form has a letter
// for each member of a record:
//   b, w, d   a number of 1, 2 or 4 bytes
//   a         the address of a variable or a function: the reader leaves it alone
//   t         the address of a text that ends with a 0: the member gets the address of a copy in memory
//   p         in front of the others: the members have no gaps between them
#define RECORDS(name, count, address, form) ADD_VALUE(name, writable_##name, count, address, form, 0)

// A variable that is calculated, and where the original has the same numbers.
#define CALCULATED(type, name, variable, count, address) \
	_Static_assert(sizeof(variable[0]) == sizeof(type), #name); \
	ADD_VALUE(name, variable, count, address, 0, 1)

#ifdef __cplusplus
}
#endif
