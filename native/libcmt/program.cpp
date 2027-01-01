// Calls the C library: prints into memory, reads texts, calculates, works with strings, sorts, and sets the control word of the coprocessor. A case begins
// with a number that says which part runs.
#include <stdarg.h>
#include "message.h"
#include "crt_names.h"            // from here on FILE and stdin are those of the library
#include "crt_files.h"
#include "crt_format.h"
#include "crt_math.h"
#include "fpieee.h"
#include "compare_values.h"
#include "single_calls.h"

void install_float_conversions();

extern "C"
{
	int crt_snprintf(char *buffer, size_t count, const char *format, ...);
	int crt_sprintf(char *buffer, const char *format, ...);
	int crt_snwprintf(wchar_t *buffer, size_t count, const wchar_t *format, ...);
	int crt_swprintf(wchar_t *buffer, const wchar_t *format, ...);
	int crt_vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
	int crt_vsprintf(char *buffer, const char *format, va_list arguments);
	int crt_vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments);
	int crt_fscanf(FILE *stream, const char *format, ...);
	long crt_atol(const char *text);
	__int64 crt_atoi64(const char *text);
	double crt_sinh(double), crt_cosh(double), crt_tanh(double), crt_exp(double), crt_asin(double), crt_acos(double);
	double crt_fmod(double, double), crt_pow(double, double);
	double crt_ceil(double), crt_floor(double);
}

// ---- printing

enum { _print_bytes, _print_bytes_unlimited, _print_bytes_list, _print_bytes_list_unlimited, _print_wide, _print_wide_unlimited, _print_wide_list };

// Calls _vsnprintf, which takes its arguments as a list.
static int print_list(char *buffer, size_t count, const char *format, ...)
{
	va_list arguments;
	int length;

	va_start(arguments, format);
	length = crt_vsnprintf(buffer, count, format, arguments);
	va_end(arguments);
	return length;
}

// The same for vsprintf.
static int print_list_unlimited(char *buffer, const char *format, ...)
{
	va_list arguments;
	int length;

	va_start(arguments, format);
	length = crt_vsprintf(buffer, format, arguments);
	va_end(arguments);
	return length;
}

// The same for _vsnwprintf.
static int print_wide_list(wchar_t *buffer, size_t count, const wchar_t *format, ...)
{
	va_list arguments;
	int length;

	va_start(arguments, format);
	length = crt_vsnwprintf(buffer, count, format, arguments);
	va_end(arguments);
	return length;
}

// Calls one of the seven functions with the arguments after the format, whose types only the caller knows.
#define PRINT(...) \
	(kind == _print_bytes ? crt_snprintf((char *)buffer, count, (const char *)format, __VA_ARGS__) \
	: kind == _print_bytes_unlimited ? crt_sprintf((char *)buffer, (const char *)format, __VA_ARGS__) \
	: kind == _print_bytes_list ? print_list((char *)buffer, count, (const char *)format, __VA_ARGS__) \
	: kind == _print_bytes_list_unlimited ? print_list_unlimited((char *)buffer, (const char *)format, __VA_ARGS__) \
	: kind == _print_wide ? crt_snwprintf((wchar_t *)buffer, count, (const wchar_t *)format, __VA_ARGS__) \
	: kind == _print_wide_unlimited ? crt_swprintf((wchar_t *)buffer, (const wchar_t *)format, __VA_ARGS__) \
	: print_wide_list((wchar_t *)buffer, count, (const wchar_t *)format, __VA_ARGS__))

// The conversion can take its width and its precision from the arguments; `stars` says how many of these two come first.
#define PRINT_WITH_STARS(value) \
	(stars == 0 ? PRINT(value, 77) : stars == 1 ? PRINT(star[0], value, 77) : PRINT(star[0], star[1], value, 77))

// The message: the function, the characters that the buffer has room for, the numbers for the stars, the format, and the argument: its type as a
// letter, and its bytes. The caller adds 77 after the argument.
static void run_print(void)
{
	uint32_t kind = take_number(), count = take_number(), stars = take_number(), size, letter;
	int star[2], result = 0;
	unsigned char *format, *argument, *buffer;
	uint32_t room = count * (kind >= _print_wide ? 2 : 1) + 64;

	star[0] = take_number();
	star[1] = take_number();
	format = take_block(&size);
	letter = take_number();
	argument = take_block(&size);
	buffer = (unsigned char *)malloc(room);
	memset(buffer, 0xcd, room);
	switch (letter)
	{
	case 'i': result = PRINT_WITH_STARS(*(int *)argument); break;
	case 'l': result = PRINT_WITH_STARS(*(__int64 *)argument); break;
#ifdef __i386__                 // the same eight bytes on the stack, for the reason that next_argument.h gives
	case 'd': result = PRINT_WITH_STARS(*(long long *)argument); break;
#else
	case 'd': result = PRINT_WITH_STARS(*(double *)argument); break;
#endif
	case 's': result = PRINT_WITH_STARS((const char *)argument); break;
	case '0': result = PRINT_WITH_STARS((const char *)0); break;
	case 'z':
	{
		s_counted_string text = { (short)size, (short)size, (char *)argument };

		result = PRINT_WITH_STARS(&text);
		break;
	}
	default: give_up("an argument of an unknown type");
	}
	put_number(result);
	put_block(buffer, room);
	free(buffer);
	free(argument);
	free(format);
}

// ---- reading

#define k_places 4
#define k_place_size 80

// The message: the text and the format. Four places wait for values; the answer is the return value of fscanf, the places and the count left.
static void run_scan(void)
{
	uint32_t size, format_size;
	unsigned char *text = take_block(&size), *format = take_block(&format_size);
	unsigned char places[k_places][k_place_size];
	FILE stream;

	memset(places, 0xcd, sizeof(places));
	memset(&stream, 0, sizeof(stream));
	stream._flag = _IOREAD | _IOSTRG;
	stream._ptr = stream._base = (char *)text;
	stream._cnt = size;
	put_number(crt_fscanf(&stream, (const char *)format, places[0], places[1], places[2], places[3]));
	put_block(places, sizeof(places));
	put_number(stream._cnt);
	free(text);
	free(format);
}

// The message: a text. The answer: the whole number at its beginning, with 32 and with 64 bits.
static void run_whole_numbers(void)
{
	uint32_t size;
	unsigned char *text = take_block(&size);
	__int64 number = crt_atoi64((const char *)text);

	put_number(crt_atol((const char *)text));
	put_block(&number, sizeof(number));
	free(text);
}

// ---- mathematics

static double drop_second(double (*function)(double), double x) { return function(x); }

// The message: which function, and pairs of numbers; functions of one argument take the first. The answer: the results, and errno after each.
static void run_mathematics(void)
{
	static double (*const functions[])(double) = { crt_sinh, crt_cosh, crt_tanh, crt_exp, crt_asin, crt_acos, crt_ceil, crt_floor };
	static double (*const functions_of_two[])(double, double) = { crt_fmod, crt_pow };
	uint32_t which = take_number(), size, count, i;
	double *numbers = (double *)take_block(&size);
	double *results = (double *)malloc(size);
	uint32_t *errors = (uint32_t *)malloc(size);

	count = size / (2 * sizeof(double));
	for (i = 0; i < count; i++)
	{
		double x = numbers[2 * i], y = numbers[2 * i + 1];

		*_errno() = 0;
		results[i] = which < 8 ? drop_second(functions[which], x) : functions_of_two[which - 8](x, y);
		errors[i] = *_errno();
	}
	put_block(results, count * sizeof(double));
	put_block(errors, count * sizeof(uint32_t));
	free(errors);
	free(results);
	free(numbers);
}

// The control word and the status word of the coprocessor.
extern "C" unsigned short crt_control_word, crt_status_word;          // two variables that stand for them, see native/libcmt/instead/float_control.cpp
// what the program's handler puts into the record of an error: a result, the errors that are exceptions from then on, besides those that are already, and the
// ways to round and the precision, both as the record has them
static struct s_handler { double result; uint32_t enabled, modes; } g_handler;
static struct s_raised { uint32_t code, flags, count, operation, cause, enabled, has_second, pad; double first, second, result; } g_raised[100];
static uint32_t g_raised_count;

// What a program does that has asked for an exception in place of a wrong result: it notes the error, and changes the record as g_handler says.
extern "C" void RaiseException(unsigned long code, unsigned long flags, unsigned long count, const void *arguments)
{
	_FPIEEE_RECORD *record = *(_FPIEEE_RECORD *const *)arguments;
	s_raised *raised = &g_raised[g_raised_count++ % 100];

	memset(raised, 0, sizeof(*raised));
	raised->code = code;
	raised->flags = flags;
	raised->count = count;
	raised->operation = record->Operation;
	raised->cause = *(uint32_t *)&record->Cause;
	raised->enabled = *(uint32_t *)&record->Enable;
	raised->first = record->Operand1.Value.Fp64Value;
	raised->has_second = record->Operand2.OperandValid;
	if (raised->has_second)
		raised->second = record->Operand2.Value.Fp64Value;
	raised->result = record->Result.Value.Fp64Value;
	if (raised->result != raised->result)
		raised->result = __builtin_nan("");            // which NaN it is does not matter
	record->Result.Value.Fp64Value = g_handler.result;
	*(uint32_t *)&record->Enable |= g_handler.enabled;
	record->RoundingMode = g_handler.modes & 3;
	record->Precision = g_handler.modes >> 2;
}

// The message: the control word, which says what raises an exception, a record s_handler, and then the same as for run_mathematics. The answer: as there, then
// what was raised, and the control word after all.
static void run_exceptions(void)
{
	uint32_t size;
	s_handler *handler;

	crt_control_word = (unsigned short)take_number();
	handler = (s_handler *)take_block(&size);
	g_handler = *handler;
	free(handler);
	g_raised_count = 0;
	run_mathematics();
	put_block(g_raised, g_raised_count * sizeof(g_raised[0]));
	put_number(crt_control_word);
	crt_control_word = k_x87_usual;
}

// ---- strings, whole numbers, sorting

extern "C"
{
	int crt_strncmp(const char *, const char *, size_t), crt_stricmp(const char *, const char *), crt_strnicmp(const char *, const char *, size_t);
	char *crt_strncpy(char *, const char *, size_t), *crt_strpbrk(const char *, const char *), *crt_strrchr(const char *, int);
	char *crt_strchr(const char *, int), *crt_strtok(char *, const char *);
	char *crt_strstr(const char *, const char *);
	size_t crt_strspn(const char *, const char *);
	wchar_t *crt_wcscat(wchar_t *, const wchar_t *), *crt_wcschr(const wchar_t *, wchar_t), *crt_wcscpy(wchar_t *, const wchar_t *);
	wchar_t *crt_wcsncat(wchar_t *, const wchar_t *, size_t), *crt_wcsncpy(wchar_t *, const wchar_t *, size_t), *crt_wcsstr(const wchar_t *, const wchar_t *);
	int crt_wcscmp(const wchar_t *, const wchar_t *), crt_wcsicmp(const wchar_t *, const wchar_t *), crt_wcsncmp(const wchar_t *, const wchar_t *, size_t);
	int crt_wcsnicmp(const wchar_t *, const wchar_t *, size_t);
	size_t crt_wcslen(const wchar_t *);
	int crt_iswspace(wint_t), crt_iswalnum(wint_t), crt_toupper(int);
	void crt_qsort(void *, size_t, size_t, int (*)(const void *, const void *));
}

// strtok keeps the next token in the calling thread. This program has just one thread.
extern "C" s_thread_data *_getptd()
{
	static s_thread_data thread;
	return &thread;
}

// The answer for a pointer into the text: how many bytes from its beginning, or -1 for null.
static uint32_t offset_in(const void *text, const void *found) { return found != 0 ? (const char *)found - (const char *)text : ~0u; }

// Calls the string function `which` of the list in native/libcmt/tests/test_libcmt.py. `count` is a number of characters, or one character.
static uint32_t call_string(uint32_t which, void *text, const void *other, uint32_t count)
{
	char *a = (char *)text;
	const char *b = (const char *)other;
	wchar_t *wide_a = (wchar_t *)text;
	const wchar_t *wide_b = (const wchar_t *)other;

	switch (which)
	{
	case 0: return crt_strncmp(a, b, count);
	case 1: return offset_in(a, crt_strncpy(a, b, count));
	case 2: return offset_in(a, crt_strpbrk(a, b));
	case 3: return offset_in(a, crt_strrchr(a, count));
	case 4: return crt_strspn(a, b);
	case 5: return crt_stricmp(a, b);
	case 6: return crt_strnicmp(a, b, count);
	case 7: return offset_in(a, crt_strstr(a, b));
	case 8: return crt_tolower(count);
	case 9: return crt_toupper(count);
	case 10: return offset_in(a, crt_wcscat(wide_a, wide_b));
	case 11: return offset_in(a, crt_wcschr(wide_a, count));
	case 12: return crt_wcscmp(wide_a, wide_b);
	case 13: return offset_in(a, crt_wcscpy(wide_a, wide_b));
	case 14: return crt_wcsicmp(wide_a, wide_b);
	case 15: return crt_wcslen(wide_a);
	case 16: return offset_in(a, crt_wcsncat(wide_a, wide_b, count));
	case 17: return crt_wcsncmp(wide_a, wide_b, count);
	case 18: return offset_in(a, crt_wcsncpy(wide_a, wide_b, count));
	case 19: return crt_wcsnicmp(wide_a, wide_b, count);
	case 20: return offset_in(a, crt_wcsstr(wide_a, wide_b));
	case 21: return crt_towlower(count);
	case 22: return crt_iswspace(count);
	case 23: return crt_iswalnum(count);
	case 24: return offset_in(a, crt_strchr(a, count));
	case 25:
	{
		char *token = crt_strtok(a, b);
		while (count-- && token)
			token = crt_strtok(0, b);
		return offset_in(a, token);
	}
	default: give_up("no such string function");
	}
	return 0;
}

// The message: which function, the text with the room after it, the other text, the count. The answer: the result, and the text with its room.
static void run_strings(void)
{
	uint32_t which = take_number(), size, other_size;
	unsigned char *text = take_block(&size), *other = take_block(&other_size);
	uint32_t count = take_number();

	put_number(call_string(which, text, other, count));
	put_block(text, size);
	free(other);
	free(text);
}

static int compare_first(const void *a, const void *b)
{
	return *(const int32_t *)a < *(const int32_t *)b ? -1 : *(const int32_t *)a > *(const int32_t *)b;
}

// The message: the bytes of a record, and the records. They are sorted by the number at their beginning.
static void run_sort(void)
{
	uint32_t width = take_number(), size;
	unsigned char *records = take_block(&size);

	crt_qsort(records, size / width, width, compare_first);
	put_block(records, size);
	free(records);
}

extern "C"
{
	char *crt_fgets(char *, int, FILE *);
	size_t crt_fread(void *, size_t, size_t, FILE *);
	size_t crt_fwrite(const void *, size_t, size_t, FILE *);
}

// A stream with eight bytes of its own. The file below it always fails (alone/without_files.cpp).
static void run_buffer()
{
	unsigned int operation = take_number(), size = take_number(), count = take_number();
	char buffer[] = "ab\ncdefg", data[] = "123456789abcdef";
	FILE stream = {};
	stream._flag = _stream_lent_buffer | (operation == 2 ? _IOWRT : _IOREAD);
	stream._base = stream._ptr = buffer;
	stream._cnt = stream._bufsiz = 8;
	if (operation == 0)
		put_number(crt_fgets(data, (int)count, &stream) == data);
	else if (operation == 1)
		put_number(crt_fread(data, size, count, &stream));
	else
		put_number(crt_fwrite(data, size, count, &stream));
	put_number(stream._cnt);
	put_number((stream._flag & _IOERR) != 0);
	put_block(operation == 2 ? buffer : data, 8);
}

// ---- the control word and the status word of the coprocessor

extern "C" unsigned int _control87(unsigned int value, unsigned int mask), _clearfp();

// Changes the control word with _control87, and takes the status word with _clearfp, each many times. The message: the changes, each with the control word
// before it and the two arguments, and then status words. The answer: for each change what _control87 returns and the control word after it; for each status
// word what _clearfp returns and the status word after it.
static void run_control(void)
{
	struct s_change { uint32_t control_word, value, mask; };
	uint32_t size, i;
	s_change *changes = (s_change *)take_block(&size);

	for (i = 0; i < size / sizeof(s_change); i++)
	{
		crt_control_word = (unsigned short)changes[i].control_word;
		put_number(_control87(changes[i].value, changes[i].mask));
		put_number(crt_control_word);
	}
	free(changes);
	uint32_t *status_words = (uint32_t *)take_block(&size);
	for (i = 0; i < size / sizeof(uint32_t); i++)
	{
		crt_status_word = (unsigned short)status_words[i];
		put_number(_clearfp());
		put_number(crt_status_word);
	}
	free(status_words);
}

int main()
{
	uint32_t part;

	values_read_or_end();
	install_float_conversions();
	while (read_number(&part))
	{
		switch (part)
		{
		case 0: run_print(); break;
		case 1: run_scan(); break;
		case 2: run_whole_numbers(); break;
		case 3: run_mathematics(); break;
		case 4: run_strings(); break;
		case 5: run_sort(); break;
		case 6: run_control(); break;
		case 7: run_exceptions(); break;
		case 8: call_single(); break;
		case 9: run_buffer(); break;
		case (uint32_t)k_compare_values: compare_values(); break;
		default: give_up("no such part");
		}
	}
	return 0;
}
