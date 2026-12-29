// A helper of the compiler, which it emits for delete[]: runs a destructor over the elements of an array, the last one first. The function here
// only makes the compiler emit it.
// @flags /O2
// @symbol ??_I@YGXPAXIHP6EX0@Z@Z 0x0318d0
#include "xl.h"
#include "layout_checks.h"

struct s_element { ~s_element(); dword value; };
CHECK_SIZE(s_element, 0x4);

// Frees an array of elements, with the destructor of each.
void delete_elements(s_element *elements)
{
	delete[] elements;
}
