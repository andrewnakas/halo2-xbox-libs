// C runtime: qsort, quicksort with its own stack of ranges; ranges of up to eight elements are sorted by selection.
// @flags /O2
#include "crt_lib.h"

typedef int (__cdecl *compare_function)(const void *, const void *);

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

static void function_3213f0(char *low, char *high, size_t width, compare_function compare)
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

extern "C" void __cdecl qsort(void *base, size_t count, size_t width, compare_function compare)
{
	char *low, *high;             // the range being sorted
	char *middle;
	char *up, *down;              // meet each other from both ends
	size_t size;
	char *lows[30], *highs[30];   // ranges still to sort
	int ranges;

	if (count < 2 || width == 0)
		return;
	ranges = 0;
	low = (char *)base;
	high = (char *)base + width * (count - 1);
sort:
	size = (high - low) / width + 1;
	if (size <= 8)
		function_3213f0(low, high, width, compare);
	else
	{
		middle = low + (size / 2) * width;
		if (compare(low, middle) > 0)
			swap_elements(low, middle, width);
		if (compare(low, high) > 0)
			swap_elements(low, high, width);
		if (compare(middle, high) > 0)
			swap_elements(middle, high, width);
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
		// the larger part waits, the smaller one is sorted at once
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
	ranges--;
	if (ranges >= 0)
	{
		low = lows[ranges];
		high = highs[ranges];
		goto sort;
	}
}
