// Runs with the C library of the console: its functions have the prefix crt_ here, because the C library of the PC has the others.
#include <float.h>
#include "runs.h"

struct crt_stream;
extern "C"
{
	crt_stream *crt_fopen(const char *name, const char *mode);
	int crt_fclose(crt_stream *stream);
	size_t crt_fread(void *to, size_t size, size_t count, crt_stream *stream);
	size_t crt_fwrite(const void *from, size_t size, size_t count, crt_stream *stream);
	char *crt_fgets(char *to, int size, crt_stream *stream);
	int crt_fscanf(crt_stream *stream, const char *format, ...);
	int crt_fseek(crt_stream *stream, long offset, int origin);
	long crt_ftell(crt_stream *stream);
	int crt_fflush(crt_stream *stream);
	int crt_snprintf(char *to, size_t size, const char *format, ...);
	int _sopen(const char *name, int flags, int sharing, int mode);
	int _write(int file, const void *from, unsigned int count);
	int _read(int file, void *to, unsigned int count);
	long _lseek(int file, long offset, int origin);
	int _close(int file);
	int *_errno();
	void *crt_malloc(size_t size);
	void *crt_calloc(size_t count, size_t size);
	void *crt_realloc(void *memory, size_t size);
	void crt_free(void *memory);
	size_t _msize(void *memory);
	void crt_qsort(void *rows, size_t count, size_t size, int (*compare)(const void *, const void *));
	double crt_pow(double x, double y);
	double crt_exp(double x);
	double crt_sinh(double x);
	void crt_srand(unsigned int seed);
	int crt_rand();
	char *crt_strtok(char *text, const char *between);
}
enum { k_read_and_write = 2, k_make = 0x100, k_binary = 0x8000, k_shared = 0x40, k_may_write = 0x180 };         // for _sopen: _O_RDWR and others

void streams()
{
	char line[80], word[20] = "";
	int number = 0, more = 0;
	crt_stream *stream = crt_fopen("T:\\lines.txt", "w");

	say("opened: %d\n", stream != 0);
	for (int i = 0; i < 300; i++)                       // more than a buffer holds
	{
		const int length = crt_snprintf(line, sizeof(line), "line %d has %x\n", i, i * i);
		if (crt_fwrite(line, 1, length, stream) != (size_t)length)
			say("not all is written\n");
	}
	say("at %d\n", (int)crt_ftell(stream));
	say("closed: %d\n", crt_fclose(stream));
	stream = crt_fopen("T:\\lines.txt", "r+");
	say("the first line: %s", crt_fgets(line, sizeof(line), stream));
	say("then %d things", crt_fscanf(stream, "%19s %d has %x", word, &number, &more));
	say(": %s %d %x\n", word, number, more);
	say("near the end: %d", crt_fseek(stream, -20, SEEK_END));
	say(", at %d\n", (int)crt_ftell(stream));
	while (crt_fgets(line, sizeof(line), stream) != 0)
		say("  %s", line);
	say("none: %d", crt_fopen("T:\\none.txt", "r") != 0);
	say(", errno %d\n", *_errno());
	crt_fclose(stream);
	// a file by its number
	const int file = _sopen("T:\\bytes.dat", k_read_and_write | k_make | k_binary, k_shared, k_may_write);
	say("a file: %d\n", file);
	say("written: %d\n", _write(file, "0123456789", 10));
	say("to %d", (int)_lseek(file, 4, SEEK_SET));
	say(", read %d", _read(file, word, 3));
	say(": %.3s\n", word);
	say("closed: %d\n", _close(file));
	say("closed twice: %d", _close(file));
	say(", errno %d\n", *_errno());
}

static int compare_numbers(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int compare_texts(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

void texts()
{
	char text[200], words[] = "one, two;three";
	int numbers[20];
	const char *names[] = { "pear", "apple", "fig", "cherry", "date" };       // rows that are as long as an address

	crt_snprintf(text, sizeof(text), "%d %5u|%-6x|%08.3f %e %g %c %s %.2s %I64d", -5, 77, 255, 3.14159, 12345.678, 0.0001, 'x', "text", "cut", -0x123456789aLL);
	say("%s\n", text);
	say("too long: %d\n", crt_snprintf(text, 4, "%d", 1234567));
	crt_srand(5);
	for (int &number : numbers)
		number = crt_rand() % 1000;
	crt_qsort(numbers, 20, sizeof(int), compare_numbers);
	for (int number : numbers)
		say("%d ", number);
	crt_qsort(names, 5, sizeof(names[0]), compare_texts);
	for (const char *name : names)
		say("%s ", name);
	for (char *word = crt_strtok(words, ",; "); word != 0; word = crt_strtok(0, ",; "))
		say("[%s]", word);
	say("\n");
}

static DWORD WINAPI has_its_own(void *)
{
	say("a new thread has errno %d", *_errno());
	crt_srand(9);
	say(", and its own random numbers: %d\n", crt_rand());
	*_errno() = 7;
	return 0;
}

void memory_of_c()
{
	char *memory = (char *)crt_malloc(100);
	say("a block of %u bytes: %d\n", (unsigned)_msize(memory), memory != 0);
	fill(memory, 100, 'm');
	memory = (char *)crt_realloc(memory, 50000);
	say("longer: %u, it has its content: %d\n", (unsigned)_msize(memory), is_filled(memory, 100, 'm'));
	crt_free(memory);
	memory = (char *)crt_calloc(30, 7);
	say("empty: %d\n", is_filled(memory, 210, 0));
	crt_free(memory);
	int *many = new int[1000];
	many[999] = 5;
	say("new: %d\n", many[999]);
	delete[] many;
	// each thread has its own errno and its own random numbers
	crt_srand(3);
	*_errno() = 5;
	HANDLE thread = CreateThread(0, 0, has_its_own, 0, 0, 0);
	WaitForSingleObject(thread, INFINITE);
	CloseHandle(thread);
	say("here errno is still %d", *_errno());
	say(", and the next number %d\n", crt_rand());
}

// Compares a result with that of the console, which comes from test_libcmt.py. Ends the program if it is further away than it may be: all builds could have the
// same fault. The step is the smallest one from a `double` to the next. Where a `long double` has no more than its 53 bits, as on an ARM with 32 bits and in
// what gcc builds (native/include/rounding.h), some hundred steps are allowed.
static void compare_result(const char *name, double result, int64 of_the_console)
{
#ifdef __clang__
	const int64 k_most_steps = LDBL_MANT_DIG > 53 ? 1 : 500;
#else
	const int64 k_most_steps = 500;
#endif
	int64 bits;

	memcpy(&bits, &result, sizeof(bits));
	const bool good = bits - of_the_console <= k_most_steps && of_the_console - bits <= k_most_steps;
	say("%s is as on the console: %d\n", name, good);
	if (!good)
		program_ends(1);
}

void mathematics()
{
	compare_result("pow", crt_pow(4.4, 160.3), 0x5558f6f36525ac83LL);
	compare_result("exp", crt_exp(300.7), 0x5b0c3714f17ae743LL);
	compare_result("sinh", crt_sinh(20.3), 0x41b3848660139d52LL);
}
