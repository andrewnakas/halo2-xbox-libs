// Checks the layout of the executable. Give executable_check a path or set RETAIL_XBE. It prints one sentence and exits with 1 on failure.
#include "values.h"

int main(int count, char **arguments)
{
	const char *wrong = values_check_executable(count > 1 ? arguments[1] : NULL);

	printf("%s\n", wrong != NULL ? wrong : "The file passed the layout check. Compare its SHA-256 with README.md to verify the edition.");
	return wrong != NULL;
}
