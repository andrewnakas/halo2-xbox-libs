// qsort: quicksort with its own stack of ranges; short ranges are sorted by selection. Begin with qsort. It is the only file of the
// library that is compiled for speed (/O2).
// @flags /O2
#include "crt_lib.h"

typedef int (__cdecl *compare_function)(const void *, const void *);

enum
{
	k_short_range = 8,              // up to this many elements go to selection_sort
	k_max_ranges = 30               // enough for any array: the larger part waits, so the next range is at most half as long
};

// Exchanges two elements byte by byte.
inline void swap_elements(char *a, char *b, size_t width)
{
	if (a != b)
		while (width--)
		{
			char kept = *a;
			*a++ = *b;
			*b++ = kept;
		}
}

// Sorts a few elements; `low` is the first one and `high` the last one. Moves the largest one to the end, then does the same with the
// rest.
// @retail 0x3213f0
static void selection_sort(char *low, char *high, size_t width, compare_function compare)
{
	while (high > low)
	{
		char *largest = low;
		for (char *p = low + width; p <= high; p += width)
			if (compare(p, largest) > 0)
				largest = p;
		swap_elements(largest, high, width);
		high -= width;
	}
}

// Sorts an array of `count` elements of `width` bytes. `compare` returns less than 0, 0 or more than 0, as its first element belongs
// in front of the second, equals it or belongs after it. Elements that are equal may change their order.
//
// A range of more than eight elements is divided by one of them, that which lies between the other two among the first, the middle and
// the last: in the front part none is larger than it, in the back part none is smaller. The larger part waits on the stack of ranges,
// the smaller one is sorted next. A shorter range goes to selection_sort.
// @retail 0x321460
extern "C" void __cdecl qsort(void *base, size_t count, size_t width, compare_function compare)
{
	char *low, *high;             // the range being sorted
	char *middle;                 // the element that divides the range; follows it when it changes places
	char *up, *down;              // come from both ends until they have passed each other
	size_t size;
	char *lows[k_max_ranges], *highs[k_max_ranges];                // ranges still to sort
	int ranges;

	if (count < 2 || width == 0)
		return;
	ranges = 0;
	low = (char *)base;
	high = (char *)base + width * (count - 1);
sort:               // A smaller partition or a range taken off the stack starts a new sort here.
	size = (high - low) / width + 1;
	if (size <= k_short_range)
		selection_sort(low, high, width, compare);
	else
	{
		// the first, the middle and the last element are put in order, so that the middle one lies between the others
		middle = low + (size / 2) * width;
		if (compare(low, middle) > 0)
			swap_elements(low, middle, width);
		if (compare(low, high) > 0)
			swap_elements(low, high, width);
		if (compare(middle, high) > 0)
			swap_elements(middle, high, width);
		// `up` stops at an element that is larger than the middle one, `down` at one that is not; the two change places. The middle
		// one is not compared with itself
		up = low;
		down = high;
		for (;;)
		{
			if (middle > up)
			{
				do
					up += width;
				while (up < middle && compare(up, middle) <= 0);
			}
			if (middle <= up)
			{
				do
					up += width;
				while (up <= high && compare(up, middle) <= 0);
			}
			do
				down -= width;
			while (down > middle && compare(down, middle) > 0);
			if (down < up)
				break;
			swap_elements(up, down, width);
			if (middle == down)
				middle = up;
		}
		// elements next to the border that equal the middle one are in their place already: `down` goes past them
		down += width;
		if (middle < down)
		{
			do
				down -= width;
			while (down > middle && compare(down, middle) == 0);
		}
		if (middle >= down)
		{
			do
				down -= width;
			while (down > low && compare(down, middle) == 0);
		}
		// the larger part waits, the smaller one is sorted next
		if (down - low >= high - up)
		{
			if (low < down)
			{
				lows[ranges] = low;
				highs[ranges] = down;
				ranges++;
			}
			if (up < high)
			{
				low = up;
				goto sort;
			}
		}
		else
		{
			if (up < high)
			{
				lows[ranges] = up;
				highs[ranges] = high;
				ranges++;
			}
			if (low < down)
			{
				high = down;
				goto sort;
			}
		}
	}
	// With this range finished, resume the most recent one that had to wait.
	ranges--;
	if (ranges >= 0)
	{
		low = lows[ranges];
		high = highs[ranges];
		goto sort;
	}
}
