// Tells whether a file is the executable that the libraries need: `python native/build.py values`, and then build/native/x86-32-clang/executable_check with the
// path of the file, or without one if RETAIL_XBE names it. It prints one sentence, and ends with 1 if the file does not fit.
#include "values.h"

int main(int count, char **arguments)
{
	const char *wrong = values_check_executable(count > 1 ? arguments[1] : NULL);

	printf("%s\n", wrong != NULL ? wrong : "This is the executable that the libraries need.");
	return wrong != NULL;
}
