// Calls the C library: works with strings, divides products and sorts. A case begins with a number that says which part runs.
#include "message.h"
#include "crt_names.h"

extern "C"
{
	int crt_strncmp(const char *, const char *, size_t), crt_stricmp(const char *, const char *), crt_strnicmp(const char *, const char *, size_t);
	char *crt_strncpy(char *, const char *, size_t), *crt_strpbrk(const char *, const char *), *crt_strrchr(const char *, int);
	char *crt_strstr(const char *, const char *);
	size_t crt_strspn(const char *, const char *);
	wchar_t *crt_wcscat(wchar_t *, const wchar_t *), *crt_wcschr(const wchar_t *, wchar_t), *crt_wcscpy(wchar_t *, const wchar_t *);
	wchar_t *crt_wcsncat(wchar_t *, const wchar_t *, size_t), *crt_wcsncpy(wchar_t *, const wchar_t *, size_t), *crt_wcsstr(const wchar_t *, const wchar_t *);
	int crt_wcscmp(const wchar_t *, const wchar_t *), crt_wcsicmp(const wchar_t *, const wchar_t *), crt_wcsncmp(const wchar_t *, const wchar_t *, size_t);
	int crt_wcsnicmp(const wchar_t *, const wchar_t *, size_t);
	size_t crt_wcslen(const wchar_t *);
	int32_t crt_MulDiv(int32_t, int32_t, int32_t);
	void crt_qsort(void *, size_t, size_t, int (*)(const void *, const void *));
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
	case 8: return offset_in(a, crt_wcscat(wide_a, wide_b));
	case 9: return offset_in(a, crt_wcschr(wide_a, count));
	case 10: return crt_wcscmp(wide_a, wide_b);
	case 11: return offset_in(a, crt_wcscpy(wide_a, wide_b));
	case 12: return crt_wcsicmp(wide_a, wide_b);
	case 13: return crt_wcslen(wide_a);
	case 14: return offset_in(a, crt_wcsncat(wide_a, wide_b, count));
	case 15: return crt_wcsncmp(wide_a, wide_b, count);
	case 16: return offset_in(a, crt_wcsncpy(wide_a, wide_b, count));
	case 17: return crt_wcsnicmp(wide_a, wide_b, count);
	case 18: return offset_in(a, crt_wcsstr(wide_a, wide_b));
	case 19: return crt_towlower(count);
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

// The message: three numbers for each of the products that are divided.
static void run_mul_div(void)
{
	uint32_t size, i;
	int32_t *numbers = (int32_t *)take_block(&size);

	for (i = 0; i < size / 12; i++)
		numbers[i] = crt_MulDiv(numbers[3 * i], numbers[3 * i + 1], numbers[3 * i + 2]);
	put_block(numbers, size / 3);
	free(numbers);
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

int main()
{
	uint32_t part;

	while (read_number(&part))
	{
		switch (part)
		{
		case 0: run_strings(); break;
		case 1: run_mul_div(); break;
		case 2: run_sort(); break;
		default: give_up("no such part");
		}
	}
	return 0;
}
