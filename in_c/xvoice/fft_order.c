// Puts the elements of a vector into bit-reversed order, the first or the last step of a fast Fourier transform: element i changes places with
// the one whose index has the bits of i in reverse order.
//
// The C version of src/xvoice/fft_order.asm. Elements are copied as bytes, so that one function serves for every type.
//   swap_order, by size    4: swap_order_4 (0x35eb50)     8: swap_order_8 (0x35ec40), .._complex (0x35ef60), .._double (0x35f0d0)
//                          16: swap_order_16 (0x35edd0), .._complex_double (0x35f170)
//   copy_order, by size    4: copy_order_4 (0x35f240), .._float (0x35f6d0)
//                          8: copy_order_8 (0x35f320), .._complex (0x35f790), .._double (0x35f990)
//                          16: copy_order_16 (0x35f480), .._complex_double (0x35fa50)
// Some of the originals move the elements as numbers, through the coprocessor, which changes the bits of a signaling NaN; these do not.
//
// Use a power-of-two length and the table from fft_make_swap_table. The table stores twice each element index.
// Read pairs to swap until the first zero. That zero doubles as the first fixed index. A second zero ends the fixed indices.
// Each entry represents four positions. Reversing the bits exchanges the low bit (next element) with the high bit (other half).
// For 16 elements, 2 goes to 4 (0010 to 0100). Add the high bit to 4 to see where 3 goes (0011 to 1100).
#include <string.h>
#include "signal.h"

#define k_largest_element 16

static void swap_elements(unsigned char *vector, int i, int j, unsigned int size)
{
	unsigned char kept[k_largest_element];

	memcpy(kept, vector + i * size, size);
	memcpy(vector + i * size, vector + j * size, size);
	memcpy(vector + j * size, kept, size);
}

// Reorders elements in place by reversing their index bits. Each element is at most 16 bytes. Lengths 1 and 2 stay in order.
void swap_order(void *vector, int count, unsigned int size, const int *table)
{
	unsigned char *elements = (unsigned char *)vector;
	int half = count / 2;

	if (count < 4)
	{
		return;
	}
	for (; table[0] != 0; table += 2)
	{
		int i = table[0] / 2, j = table[1] / 2;

		swap_elements(elements, i, j, size);
		swap_elements(elements, i + 1, j + half, size);
		swap_elements(elements, i + half, j + 1, size);
		swap_elements(elements, i + half + 1, j + half + 1, size);
	}

	// For a fixed index only i + 1 and i + half trade places.
	do
	{
		int i = table[0] / 2;

		swap_elements(elements, i + 1, i + half, size);
		table++;
	} while (table[0] != 0);
}

static void copy_element(const unsigned char *source, int i, unsigned char *dest, int j, unsigned int size)
{
	memcpy(dest + j * size, source + i * size, size);
}

// Copies the four positions represented by a single table entry. The middle two exchange halves.
static void copy_four(const unsigned char *source, int i, unsigned char *dest, int j, int half, unsigned int size)
{
	copy_element(source, i, dest, j, size);
	copy_element(source, i + 1, dest, j + half, size);
	copy_element(source, i + half, dest, j + 1, size);
	copy_element(source, i + half + 1, dest, j + half + 1, size);
}

// Copies `count` elements of `size` bytes to another vector, in the new order. Fewer than 8 are copied without the table. The vectors must not
// overlap.
void copy_order(const void *source, void *dest, int count, unsigned int size, const int *table)
{
	const unsigned char *from = (const unsigned char *)source;
	unsigned char *to = (unsigned char *)dest;
	int half = count / 2;

	if (count < 8)
	{
		copy_element(from, 0, to, 0, size);
		copy_element(from, count - 1, to, count - 1, size);
		if (count >= 4)
		{
			copy_element(from, 1, to, 2, size);
			copy_element(from, 2, to, 1, size);
		}
		return;
	}
	for (; table[0] != 0; table += 2)
	{
		int i = table[0] / 2, j = table[1] / 2;

		copy_four(from, i, to, j, half, size);
		copy_four(from, j, to, i, half, size);
	}
	do
	{
		copy_four(from, table[0] / 2, to, table[0] / 2, half, size);
		table++;
	} while (table[0] != 0);
}
