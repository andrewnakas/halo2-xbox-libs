// A run of the heap for the network code of the game (src/other): asks for pieces in a random row, makes them longer and shorter, and gives them back, as
// native/other/tests/test_other.py does it beside the original.
#include "runs.h"

#include "../../../other/tests/heap_setup.h"

static void random_pieces(long ready, bool locks)
{
	struct { void *piece; long size; } pieces[60] = {};
	static byte heap[0x80] __attribute__((aligned(16)));
	c_area_source source;
	long actual = 0, size = 0;

	start_heap(heap, source, ready, locks);
	for (dword i = 0; i < 1200; i++)
	{
		const dword number = random_number(60);
		auto &one = pieces[number];
		const byte mark = (byte)(number + 1);
		size = random_number(random_number(6) == 0 ? 100000 : random_number(3) == 0 ? 3000 : 200) + 1;
		if (one.piece == 0)
		{
			const bool zeros = random_number(3) == 0;
			one.piece = new_piece(heap, size, &actual, zeros);
			say("%d bytes: %d %d, in the heap: %d\n", (int)size, one.piece != 0, (int)actual, contains(heap, one.piece));
			if (zeros && !is_filled(one.piece, size, 0))
				say("  it is not empty\n");
		}
		else if (random_number(4) == 0)
		{
			void *now = resize(heap, one.piece, size, 64, &actual, false, false);
			say("%d bytes now: %d %d\n", (int)size, now != 0, (int)actual);
			if (now == 0)                               // it need not move for so few bytes more, but is too short: it stays as it was
				continue;
			if (!is_filled(now, MIN(size, one.size), mark))
				say("  the content is another one\n");
			one.piece = now;
		}
		else
		{
			if (!is_filled(one.piece, one.size, mark))
				say("  something was written over a piece of %d bytes\n", (int)one.size);
			say("freed: %d\n", delete_piece(heap, one.piece, 0));
			one.piece = 0;
			continue;
		}
		one.size = size;
		fill(one.piece, size, mark);
	}
	// many at the same time, and a walk through all that is there
	void *many[200];
	say("many: %d", new_pieces(heap, &size, many, 200, 56, &actual, false));
	say(", %d of %d bytes\n", (int)size, (int)actual);
	bool allocated = false;
	void *at = 0;
	dword count = 0, bytes = 0;
	while (ready == 0 && next_piece(heap, &allocated, &at, &size))
		if (allocated)
		{
			count++;
			bytes += size;
		}
	say("a walk finds %u pieces with %u bytes\n", (unsigned)count, (unsigned)bytes);
	say("freed: %d\n", delete_pieces(heap, 200, many, 56));
	for (auto &one : pieces)
		if (one.piece != 0)
			delete_piece(heap, one.piece, 0);
	say("nothing is kept: %d\n", trim(heap, 0));
	heap_end(heap);
}

void network_heap()
{
	random_pieces(0, false);
	random_pieces(8, false);
	random_pieces(32, true);
}
