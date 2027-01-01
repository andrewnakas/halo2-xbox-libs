// Stream positions count bytes on disk. Python checks those bytes independently after close.
#include "xl.h"
#include "crt_system_names.h"
#include <assert.h>

extern "C"
{
	size_t fread(void *, size_t, size_t, FILE *);
	size_t fwrite(const void *, size_t, size_t, FILE *);
	char *fgets(char *, int, FILE *);
	int _sopen(const char *, int, int, int);
	int _write(int, const void *, unsigned int);
	int _read(int, void *, unsigned int);
	int _close(int);
	int _chsize_lk(int, long);
	long _lseek(int, long, int);
	int *_errno();
	int _setmode_lk(int, int);
	int _flushall();
	int _fcloseall();
	int _snprintf(char *, size_t, const char *, ...);
	int _snwprintf(wchar_t *, size_t, const wchar_t *, ...);
	void exit_program(int, int);
}

// Binary mode preserves every byte. A partial last item does not count as a whole one.
static void binary()
{
	byte data[8193], read_back[8196];
	for (size_t i = 0; i < sizeof(data); ++i)
		data[i] = (byte)i;
	FILE *stream = fopen("T:\\bytes.bin", "wb+");
	assert(stream && fwrite(data, 3, 2731, stream) == 2731 && ftell(stream) == sizeof(data));
	assert(!fseek(stream, -3, SEEK_END));
	assert(!fseek(stream, -2, SEEK_CUR) && ftell(stream) == 8188);
	assert(!fseek(stream, 2, SEEK_CUR));
	assert(fwrite("end", 1, 3, stream) == 3);
	memcpy(data + sizeof(data) - 3, "end", 3);
	assert(!fseek(stream, 0, SEEK_SET));
	assert(fread(read_back, 4, sizeof(read_back) / 4, stream) == sizeof(data) / 4);
	assert(ftell(stream) == sizeof(data) && !memcmp(read_back, data, sizeof(data)));
	assert(!fclose(stream));
}

// Text mode adds CR on disk, removes it on input and appends even after a seek.
static void lines()
{
	const char *path = "T:\\lines.txt";
	FILE *stream = fopen(path, "w");
	assert(stream);
	for (int i = 0; i < 1000; i++)
		assert(fwrite("line\n", 1, 5, stream) == 5);
	assert(ftell(stream) == 6000 && !fclose(stream));
	stream = fopen(path, "a+");
	assert(stream && !fseek(stream, 0, SEEK_SET));
	assert(fwrite("last\n", 1, 5, stream) == 5 && !fflush(stream));
	assert(!fseek(stream, 0, SEEK_SET));
	char row[16];
	for (int i = 0; i < 1000; ++i)
	{
		assert(fgets(row, sizeof(row), stream) == row && !strcmp(row, "line\n"));
		assert(ftell(stream) == (i + 1) * 6);
	}
	assert(fgets(row, sizeof(row), stream) == row && !strcmp(row, "last\n"));
	assert(!fgets(row, sizeof(row), stream) && !fclose(stream));
}

// Extending a file fills the gap with zeros. Changing length preserves the position.
static void lengths()
{
	int file = _sopen("T:\\length.bin", _O_BINARY | _O_RDWR | _O_CREAT, _SH_DENYNO, _S_IWRITE | _S_IREAD);
	assert(file >= 0 && _write(file, "abcde", 5) == 5);
	// The previous mode comes back with each switch.
	assert(_setmode_lk(file, _O_TEXT) == _O_BINARY);
	assert(_setmode_lk(file, _O_BINARY) == _O_TEXT);
	assert(_lseek(file, 2, SEEK_SET) == 2);
	assert(!_chsize_lk(file, 8200) && _lseek(file, 0, SEEK_CUR) == 2);
	char bytes[8198];
	assert(_read(file, bytes, sizeof(bytes)) == sizeof(bytes) && !memcmp(bytes, "cde", 3));
	for (int i = 3; i < sizeof(bytes); i++)
		assert(!bytes[i]);
	assert(!_chsize_lk(file, 4) && _lseek(file, 0, SEEK_CUR) == 8200);
	assert(!_close(file));
	assert(_close(file) == -1 && *_errno() == EBADF);
}

// calloc clears every element and realloc preserves the shorter length in both directions.
static void allocations()
{
	byte *data = (byte *)calloc(257, 3);
	assert(data && _msize(data) >= 771);
	for (int i = 0; i < 771; i++)
	{
		assert(!data[i]);
		data[i] = (byte)(i + 1);
	}
	data = (byte *)realloc(data, 50000);
	assert(data && _msize(data) >= 50000);
	for (int i = 0; i < 771; i++)
		assert(data[i] == (byte)(i + 1));
	data = (byte *)realloc(data, 17);
	assert(data && _msize(data) >= 17);
	for (int i = 0; i < 17; i++)
		assert(data[i] == i + 1);
	free(data);
}

// Field width pads on the left. Precision limits a string or pads an integer with zeros.
static void printing()
{
	char bytes[100];
	const char expected[] = "      42| 27|000000000013|abcd";
	assert(_snprintf(bytes, sizeof(bytes), "%8d|% d|%.12u|%.4s", 42, 27, 13, "abcdef") == sizeof(expected) - 1);
	assert(!memcmp(bytes, expected, sizeof(expected)));
	wchar_t wide[100];
	const wchar_t wanted[] = L"alpha|brav|+47|075|AB|2.50";
	int length = _snwprintf(wide, 100, L"%ls|%.4hs|%+d|%#o|%X|%.2f", L"alpha", "bravo", 47, 61, 171, 2.5);
	assert(length == sizeof(wanted) / sizeof(wchar_t) - 1 && !memcmp(wide, wanted, sizeof(wanted)));
}

// More than one table of file handles can be open. Flushing and closing all streams must reach the last file.
static void many()
{
	char path[40];
	for (int i = 0; i < 40; i++)
	{
		snprintf(path, sizeof(path), "T:\\part%d", i);
		FILE *stream = fopen(path, "wb");
		assert(stream && fwrite(path, 1, strlen(path), stream) == strlen(path));
	}
	assert(_flushall() >= 40);
	assert(_fcloseall() == 40);
}

static int called;
static void first() { assert(called == 1); called++; }
static void last() { assert(!called); called++; }

// The CRT calls registered functions in reverse order.
static void at_exit()
{
	assert(!atexit(first) && !atexit(last));
	exit_program(0, 1);
	assert(called == 2);
}

extern "C"
{
	int printf(const char *, ...);
	int fscanf(FILE *, const char *, ...);
	int _commit(int);
	int _isatty(int);
	void srand(unsigned);
	int rand();
	time_t time(time_t *);
	int _setmbcp(int);
	extern int g_code_page, g_code_page_locale, g_code_page_is_multibyte;
	void *__stdcall CreateThread(void *, dword, dword (__stdcall *)(void *), void *, dword, dword *);
	dword __stdcall WaitForSingleObject(void *, dword);
	int __stdcall CloseHandle(void *);
}

// The first five values of the Microsoft C sequence for seed one. Another thread has its own sequence and errno.
static dword __stdcall second_thread(void *)
{
	srand(1);
	assert(rand() == 41 && rand() == 18467);
	*_errno() = 11;
	return 0;
}

static void per_thread()
{
	time_t saved;
	// The PC clock starts at 12700000000 seconds since 1601.
	assert(time(&saved) == 1055526400 && saved == 1055526400 && time(0) == saved);
	srand(1);
	assert(rand() == 41);
	*_errno() = 9;
	void *thread = CreateThread(0, 0, second_thread, 0, 0, 0);
	assert(thread && WaitForSingleObject(thread, 1000) == 0 && CloseHandle(thread));
	assert(*_errno() == 9 && rand() == 18467 && rand() == 6334 && rand() == 26500 && rand() == 19169);

	// Only the page numbers are in the sample. A rejected page leaves the selected locale in place.
	const int pages[][2] = { {932, 0x411}, {936, 0x804}, {949, 0x412}, {950, 0x404} };
	for (auto &page : pages)
	{
		assert(!_setmbcp(page[0]) && !_setmbcp(page[0]) && _setmbcp(777) == -1);
		assert(g_code_page == page[0] && g_code_page_locale == page[1] && g_code_page_is_multibyte);
	}
	assert(!_setmbcp(0) && !g_code_page && !g_code_page_is_multibyte);
}

// An exact fit leaves no terminator. A short field still fills the available space.
static void fields()
{
	const char expected[] = "-00042|0x2a  |012|    ab|4294967296|%";
	const wchar_t wide[] = L"-00042|0x2a  |012|    ab|4294967296|%";
	const int length = sizeof(expected) - 1;
	for (int room = length - 1; room <= length + 1; room++)
	{
		char text[64];
		wchar_t words[64];
		memset(text, 33, sizeof(text));
		memset(words, 33, sizeof(words));
		int n = _snprintf(text, room, "%+06d|%-#6x|%#o|%*.*s|%I64u|%%", -42, 42, 10, 6, 2, "abc", 1ULL << 32);
		int m = _snwprintf(words, room, L"%+06d|%-#6x|%#o|%*.*ls|%I64u|%%", -42, 42, 10, 6, 2, L"abc", 1ULL << 32);
		assert(n == (room < length ? -1 : length) && m == n);
		assert(!memcmp(text, expected, room) && text[room] == '!');
		assert(!memcmp(words, wide, room * sizeof(*words)) && words[room] == 0x2121);
	}
	assert(printf("") == 0);
}

// Formatted reads leave the separator for the next conversion. A missing file sets errno.
static void input()
{
	const char *path = "T:\\input.txt";
	assert(!fopen(path, "rb") && *_errno() == ENOENT);
	int fd = _sopen(path, _O_BINARY | _O_CREAT | _O_WRONLY, _SH_DENYNO, _S_IWRITE | _S_IREAD);
	assert(fd >= 0 && !_isatty(fd));
	const char text[] = "42;bc\r\nX\x1a" "Y";
	assert(_write(fd, text, sizeof(text) - 1) == sizeof(text) - 1);
	assert(!_commit(fd) && !_close(fd) && _commit(fd) == -1 && *_errno() == EBADF);
	FILE *stream = fopen(path, "rt");
	int value;
	char delimiter, rest[8];
	assert(stream && fscanf(stream, "%d%c", &value, &delimiter) == 2 && value == 42 && delimiter == ';');
	assert(!fflush(0));  // Pending input must stay in the read buffer.
	assert(fgets(rest, sizeof(rest), stream) && !strcmp(rest, "bc\n"));
	assert(fread(rest, 1, sizeof(rest), stream) == 1 && *rest == 'X');
	assert(!fclose(stream));
	void *block = realloc(0, 17);
	assert(block && !realloc(block, 0));
}

extern "C" void *_nh_malloc(size_t, int);
extern "C" int (*g_new_handler)(size_t);
static int attempts;
static int retry(size_t bytes)
{
	assert(bytes == 100 * 1024 * 1024);
	return ++attempts == 1;
}

void stream_rules()
{
	// The PC has 64 MB. Try once without a handler and twice with one.
	auto previous = g_new_handler;
	g_new_handler = retry;
	assert(!_nh_malloc(100 * 1024 * 1024, 0) && !attempts);
	assert(!_nh_malloc(100 * 1024 * 1024, 1) && attempts == 2);
	g_new_handler = previous;
	per_thread();
	fields();
	input();
	binary();
	lines();
	lengths();
	allocations();
	printing();
	many();
	at_exit();
}
