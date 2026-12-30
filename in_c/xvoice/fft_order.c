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
// `count` is a power of two, and `table` is that of fft_make_swap_table for it; nothing checks it. The table has pairs (i, j) of indexes that change
// places, up to a 0, then the indexes that stay where they are, up to another 0. The first that stays is 0 itself, and the 0 that ends the
// pairs stands for it. An entry is twice an index, and these indexes are even and in the lower half: the other elements follow from
// them. With m = count/2, i <-> j brings with it i + 1 <-> j + m, i + m <-> j + 1 and i + m + 1 <-> j + m + 1, since the lowest bit of an
// index is the highest one of its reverse.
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

// Changes the order of `count` elements of `size` bytes, 16 at most, in place. Does nothing for fewer than 4, whose order is right already.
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

	// An index that stays: only i + 1 and i + m change places.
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

// Copies i, i + 1, i + m and i + m + 1 to the places j, j + m, j + 1 and j + m + 1.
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
