# other: a heap for the network code

Most of this folder is one library, a *heap*: it hands out memory and takes it back. The game makes one such heap for its network code
(`network_memory_initialize` at 81780, in [halo2-decompiled](https://github.com/kirklandsig/halo2-decompiled)). It is separate from the heap
of the [base library](../xapilib/README.md) and built in another way. Two small files belong to other libraries and have found no place
there.

## Start here

1. The head of [other_lib.h](../../include/other_lib.h) explains the words, and says how the game sets its heap up.
2. `c_heap::new_allocation` ([heap.cpp](heap.cpp)) chooses who serves a size.
3. `c_page::new_allocation` ([heap_page.cpp](heap_page.cpp)) finds the place.

## How it works

The idea: pieces of the same length lie together in a *page*. No piece needs a header of its own. What the heap knows of a page is kept
elsewhere. A page can consist of *chunks*, and what is left at the end of a chunk is lost.

**A piece of memory is wanted.**

1. The program calls `c_front_end::new_allocation` ([heap_front_end.cpp](heap_front_end.cpp)).
2. `c_heap::new_allocation` looks up the *cache* for the size: the one whose pieces are just long enough. What is too long for all goes to a
   cache of its own, with one page for each piece.
3. `c_cache::new_allocation` ([heap_cache.cpp](heap_cache.cpp)) can keep a stack of pieces that are ready, so that most calls end here. The
   heap of the game has no stacks.
4. `c_bucket::new_from_page` ([heap_bucket.cpp](heap_bucket.cpp)) takes a page that has room, the one with the lowest address. If there is
   none, it has one made (step 6) and looks again.
5. `c_page::new_allocation` looks for the first free piece in the page's *bit vector*. That has two bits for each piece: is it given away,
   and does it serve as a page for shorter pieces? The position of the bits gives the address.
6. `c_new_pages::create_page` ([heap_new_pages.cpp](heap_new_pages.cpp)) makes a page. Its memory is itself a piece of a cache with longer
   pieces, and so on up to the top one, which asks the *source*. That is the kernel (`c_area_source::new_area` in
   [heap_areas.cpp](heap_areas.cpp)) or, as in the game, functions of the program.

**A piece comes back.** Nothing in front of it says where it belongs. `c_find::delete_allocation` ([heap_find.cpp](heap_find.cpp)) finds the
page from the address alone, first in a table of recent ones. If it is not there, the search begins with a large page and goes down to the
smaller page inside. `c_page::delete_allocation` ([heap_page.cpp](heap_page.cpp)) clears the two bits, and refuses a piece that is free
already. When all pieces of a page are free, the page goes back to where its memory came from. The top cache keeps some empty pages, in the
game up to 1 MB of them; the rest goes back to the source.

**A piece should grow.** `c_heap::resize` ([heap.cpp](heap.cpp)) never makes a piece longer where it lies. It takes a new one, copies, and
frees the old one. The caller says from which difference on that is worth it; as long as the old piece is long enough, it can stay.

**There is no memory left.** Then `c_front_end::new_allocation` returns 0, and the heap goes on working. A fault inside is something else:
it raises an exception (`report_failure` in [heap_failures.cpp](heap_failures.cpp)). The front end catches it and marks the heap as dead,
and from then on every call fails. Only while a heap is being built nobody catches it.

## The files

| File | What it does |
| --- | --- |
| **The calls** | |
| [heap_front_end.cpp](heap_front_end.cpp) | What a program sees. Builds the heap and catches its exceptions. |
| [heap.cpp](heap.cpp) | Chooses the cache for a size. Does what concerns all caches. |
| [heap_failures.cpp](heap_failures.cpp) | Prints a message and raises an exception. |
| **From the size to the address** | |
| [heap_cache.cpp](heap_cache.cpp) | The stacks of pieces that are ready or given back. |
| [heap_bucket.cpp](heap_bucket.cpp) | The pages of one length. Which page is used first. |
| [heap_page.cpp](heap_page.cpp) | One page and its bit vector. |
| [heap_new_pages.cpp](heap_new_pages.cpp) | Makes and frees pages, and their headers. |
| [heap_areas.cpp](heap_areas.cpp) | A source that takes large areas from the kernel, for programs that bring none of their own. |
| [heap_connections.cpp](heap_connections.cpp) | Tells each bucket to whom it belongs. |
| **From the address to the page** | |
| [heap_find.cpp](heap_find.cpp) | The table of pages, and the smaller one of recent finds. |
| **Locks and helpers** | |
| [heap_lock.cpp](heap_lock.cpp) | The lock of the whole heap. Decides whether the other locks are needed at all. |
| [heap_spinlock.cpp](heap_spinlock.cpp) | A lock for one thread. |
| [heap_sharelock.cpp](heap_sharelock.cpp) | A lock for many readers or one writer. |
| [heap_lists.cpp](heap_lists.cpp) | Linked lists. |
| [heap_limits.cpp](heap_limits.cpp) | Powers of two, and the limits of the system. |
| **For other libraries** | |
| [havok_default_filter.cpp](havok_default_filter.cpp) | For the physics library: a filter that lets everything collide. |
| [forwarding.cpp](forwarding.cpp) | Two functions that only call another one. |

## Good to know

- The game makes its heap without stacks, without locks and without a table shared with other heaps. So much of the code never runs there.
- As it has no locks there, nothing in this library keeps two threads apart: the game must not call it from two at the same time.
- Who frees a piece may say how long it is. That only makes the search shorter.
- The only assembly here is a line in some helpers of [other_lib.h](../../include/other_lib.h), such as those that add to a number in one
  step for all threads. So `in_c/` has nothing for this folder.
