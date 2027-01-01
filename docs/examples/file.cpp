#include <stdio.h>
#include <string.h>
#include "one_call.h"

static int fail(const char *message)
{
	fprintf(stderr, "%s\n", message);
	return 1;
}

int main(int argc, char **argv)
{
	bool unpack = argc == 2 && !strcmp(argv[1], "-d");
	if (argc != 1 && !unpack)
		return fail("Use -d to unpack or no arguments to pack.");

	const size_t limit = 1024 * 1024, room = limit + (limit + 999) / 1000 + 12;
	static Bytef input[room + 1], output[room];
	size_t size = fread(input, 1, sizeof input, stdin);
	if (ferror(stdin))
		return fail("Cannot read input.");
	if (size > (unpack ? room : limit))
		return fail("Input too large. Try a file of 1 MiB or less.");

	uLongf length = unpack ? limit : room;
	int status = unpack ? uncompress(output, &length, input, size, 0, 0, 0)
	                    : compress2(output, &length, input, size, 9, 0, 0, 0);
	if (status != Z_OK)
		return fail(status == Z_BUF_ERROR ? "Check the input length and output capacity." : "Cannot process this zlib stream.");
	return fwrite(output, 1, length, stdout) != length || fclose(stdout);
}
