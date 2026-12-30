// The main function of the PC. It stands alone in this file, so that a program can have one of its own, which calls the same two functions.
#include "parts.h"

int main(int count, char **arguments)
{
	const int number = count > 2 ? atoi(arguments[2]) : 0;

	if (count < 2 || count > 2 && number != 1 && number != 2)
	{
		fprintf(stderr, "%s FOLDER [NUMBER]\n\nFOLDER has the drives of the console, or is empty at the first start. NUMBER is 1 or 2 for one of two consoles\n"
			"that are connected by a cable; each needs a folder of its own.\n", arguments[0]);
		return 2;
	}
	kernel_start_here(arguments[1], number);
	program_starts();
}
