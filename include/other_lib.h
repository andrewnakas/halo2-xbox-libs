// The heap library: a heap that keeps allocations of equal length together in pages. Its messages in the executable call the front
// end ROCKALL_FRONT_END; some names here, such as c_new_pages and c_find, come from these messages. Begin with heap_front_end.cpp,
// the calls that a program sees, then heap.cpp. heap_cache.cpp, heap_bucket.cpp and heap_page.cpp, in this order, make an
// allocation; heap_find.cpp finds it again when it is freed.
//
// Words used here:
//   allocation       a piece of memory that the heap gives away; also the place for one in a page as long as it is free
//   page             a piece of memory divided into allocations of one length. The length of an ordinary page in bytes is a power of two.
//                    External pages have the requested length. The header of a page (c_page) is elsewhere. In it is the bit vector, two
//                    bits for each allocation.
//   chunk            a part of a page. Allocations that do not divide the page evenly can be packed into chunks; what is left
//                    at the end of a chunk is lost.
//   bucket           the pages of one length of allocations that have room, sorted by address
//   cache            what serves one length of allocations: a bucket with two optional stacks, one of allocations that are
//                    ready to be handed out and one of deleted ones that still have to go back to their pages. A request goes
//                    to the cache with the shortest allocations that are long enough.
//   parent, child    An ordinary page below the top gets its memory from a cache with longer allocations. That cache is the parent,
//                    the cache with the page is its child. The allocation is `split`.
//   top cache        the one at the end of that chain. Its pages, of one allocation each, are areas.
//   external cache   the one for all that is too long for the others. An external allocation is one of these: it has a page of
//                    its own, which is an area and as long as the caller asked for.
//   area             memory from the source of the heap: by default from the kernel (heap_areas.cpp)
//   page table       the table that gives the page of an address (c_find). Each heap has its own, and heaps can share one more,
//                    so that one heap can free what another one has allocated.
//   version          a number in the header of a page that changes when the page goes. Who remembers a page also remembers its
//                    version and can see later whether it is still the same page.
//   claim, release   to take a lock and give it back. A heap can be made without locks; c_thread_safe then claims
//                    nothing, and only a page table that grows still takes its own lock.
//   to report        to call report_failure (heap_failures.cpp), which raises an exception and can print a message first.
//                    The callers do not expect it to return.
//
// Halo builds its network heap in network_memory_initialize at 0x81780 (halo2-decompiled). It supplies memory and two size tables.
// Of 31 small and 16 large entries, the third from the end sets the ordinary limit of 32,768 bytes. The two 65,536 entries
// are the top and external caches. Halo uses no stacks or shared page table. Only page table growth still takes a lock.
#pragma once
#include "xl.h"
#include "win32_values.h"
#include "win32_functions.h"
#include "placement_new.h"
#include "short_addresses.h"
#include "layout_checks.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
}

#define k_cache_line 0x20              // bytes that the processor loads from memory at once
#define k_kernel_page_size 0x1000      // bytes of a page of the kernel's memory

// @symbol ??3@YAXPAX@Z 0x321379
void __cdecl operator delete(void *) throw();

// ---- Numbers that several threads change: each function is one step for all of them. atomic_increment and atomic_decrement
// return the new value, the others the old one; it is left in eax, so there is no `return`.

inline long atomic_add(volatile long *address, long value)
{
	__asm
	{
		mov ecx, address
		mov eax, value
		lock xadd [ecx], eax
	}
}

inline long atomic_increment(volatile long *address)
{
	__asm
	{
		mov ecx, address
		mov eax, 1
		lock xadd [ecx], eax
		inc eax
	}
}

inline long atomic_decrement(volatile long *address)
{
	__asm
	{
		mov ecx, address
		mov eax, -1
		lock xadd [ecx], eax
		dec eax
	}
}

inline long atomic_exchange(volatile long *address, long value)
{
	__asm
	{
		mov ecx, address
		mov eax, value
		lock xchg [ecx], eax
	}
}

inline long atomic_compare_exchange(volatile long *address, long value, long expected)
{
	__asm
	{
		mov ecx, address
		mov edx, value
		mov eax, expected
		lock cmpxchg [ecx], edx
	}
}

// ---- failures

void __cdecl report_failure(const char *message, bool print);

// ---- base classes without data

// Arithmetic with powers of two. get_shift writes the exponent of a power of two to *shift; if `size` is none it returns false and
// writes nothing. is_power_of_two is also true for 0.
struct c_sizes
{
	static bool __cdecl get_shift(long size, long *shift);
	static bool __cdecl is_power_of_two(long size);
};
CHECK_SIZE(c_sizes, 0x1);

extern long g_heap_system_limits_users;         // these five: src/other/heap_limits.cpp
extern long g_heap_area_alignment;
extern short g_heap_processor_count;
extern long g_heap_machine_memory;
extern long g_heap_page_size;

// Counts its objects; the first one fills in the four limits above. c_spinlock, c_sharelock, the buckets, the tables and the heap
// derive from it.
struct c_system_limits
{
	c_system_limits();
	~c_system_limits();
	static long get_page_size() { return g_heap_page_size; }
};
CHECK_SIZE(c_system_limits, 0x1);
// @symbol ??0c_system_limits@@QAE@XZ 0x32ee20
// @symbol ??1c_system_limits@@QAE@XZ 0x32ee60

// ---- locks

#define k_usual_spins 0x1000           // for maximum_spins of both locks, which nothing reads
#define k_maximum_threads 0x100        // the limit of a semaphore, and the most readers that a c_sharelock can let in at a time

// A lock for one thread at a time. The thread that has it must not claim it again.
struct c_spinlock : c_system_limits     // 0x14 bytes
{
	long maximum_spins;             // 0x0: never read: a thread that finds the lock claimed tries once more and then sleeps
	long maximum_waiting;           // 0x4: the limit of the semaphore
	void *semaphore;                // 0x8: made when a thread has to wait for the first time
	volatile long claimed;          // 0xc: 1 while a thread has the lock, else 0
	volatile long waiting;          // 0x10: threads that sleep, and those whose sleep has failed or taken too long, see `wait`

	c_spinlock(long maximum_spins = k_usual_spins, long maximum_waiting = k_maximum_threads);
	~c_spinlock();

	bool create_semaphore();
	bool wait(long timeout);
	void wake();

	// Claims the lock if it is free. Returns false at once if it is not.
	__forceinline bool try_claim() { return atomic_compare_exchange(&claimed, 1, 0) == 0 ? true : false; }
	// Claims the lock and waits for it if it is not free. Returns false if that fails, as in `wait`. `timeout` is that of one sleep, in ms.
	__forceinline bool claim(long timeout = INFINITE)
	{
		if (!try_claim())
			return wait(timeout);
		return true;
	}
	// Gives the lock back and wakes a thread that waits for it.
	__forceinline void release()
	{
		atomic_exchange(&claimed, 0);
		if (waiting > 0)
			wake();
	}
};
CHECK_SIZE(c_spinlock, 0x14);
// @symbol ??0c_spinlock@@QAE@JJ@Z 0x32ae90
// @symbol ??1c_spinlock@@QAE@XZ 0x32b070

// A lock for many readers or one writer. A thread is counted while it has the lock and while it tries to get it, but not while
// it sleeps.
struct c_sharelock : c_system_limits    // 0x20 bytes
{
	long maximum_spins;             // 0x0: never read, as in c_spinlock
	long maximum_shared;            // 0x4: readers at a time
	volatile long exclusive;        // 0x8: writers holding or claiming the lock, excluding those asleep
	volatile long total;            // 0xc: readers and writers holding or claiming the lock, excluding those asleep
	void *shared_semaphore;         // 0x10: made when a reader has to sleep for the first time
	volatile long shared_waiting;   // 0x14: readers that sleep, and those whose sleep has failed or taken too long, see `sleep`
	void *exclusive_semaphore;      // 0x18: made when a writer has to
	volatile long exclusive_waiting; // 0x1c: the same for writers

	c_sharelock(long maximum_spins = k_usual_spins, long maximum_shared = k_maximum_threads);
	~c_sharelock();

	bool create_semaphore(void **semaphore);
	void wake();
	bool wait_exclusive(long timeout);
	bool wait_shared(long timeout);
	bool sleep(volatile long *waiting, void **semaphore, long timeout);

	// These three wait if they have to and return false if that fails, as in wait_exclusive and wait_shared. `timeout` is that of one sleep,
	// in milliseconds.

	// Changes from reading to writing. If there are other threads, this one gives up reading while it waits, so another writer may
	// come first.
	bool upgrade(long timeout = INFINITE)
	{
		atomic_increment(&exclusive);
		if (total != 1)
			return wait_exclusive(timeout);
		return true;
	}
	// Claims the lock for writing.
	bool claim_exclusive(long timeout = INFINITE)
	{
		atomic_increment(&total);
		atomic_increment(&exclusive);
		if (total != 1)
			return wait_exclusive(timeout);
		return true;
	}
	// Claims the lock for reading.
	bool claim_shared(long timeout = INFINITE)
	{
		atomic_increment(&total);
		if (exclusive > 0 || total > maximum_shared)
			return wait_shared(timeout);
		return true;
	}

	// Release the lock after writing and after reading. Both also wake a thread that sleeps, if there is one.
	void release_exclusive()
	{
		atomic_decrement(&exclusive);
		atomic_decrement(&total);
		if (exclusive_waiting > 0 || shared_waiting > 0)
			wake();
	}
	void release_shared()
	{
		atomic_decrement(&total);
		if (exclusive_waiting > 0 || shared_waiting > 0)
			wake();
	}
};
CHECK_SIZE(c_sharelock, 0x20);
// @symbol ??0c_sharelock@@QAE@JJ@Z 0x32fea0
// @symbol ??1c_sharelock@@QAE@XZ 0x3300d0

#define k_nobody (-1)                  // no thread

// The lock of a whole heap. A thread claims it, then all other locks of the heap, and engages it: from then on the thread passes
// the other locks without claiming them. claim_global returns whether the caller has to go on with that: true for the first of several
// claims. release_global takes one claim back and returns whether the caller has to give the other locks back: true for the last one. In a
// heap without locks both return false.
struct c_thread_safe                    // 0x24 bytes
{
	long claimed_by;                // 0x0: number of a thread, or k_nobody
	long engaged_by;                // 0x4: thread that may skip the heap's other locks, or k_nobody
	long recursion;                 // 0x8: how many more times that thread has claimed it
	c_spinlock lock;                // 0xc
	bool locks_needed;              // 0x20: false for a heap without locks

	c_thread_safe(bool needed);
	~c_thread_safe();

	bool claim_global();
	void engage_global();
	bool release_global(bool force);

	// Returns whether this thread has to claim the other locks of the heap: not if the heap has none, and not while it has engaged this one.
	bool must_lock() { return locks_needed && GetCurrentThreadId() != engaged_by; }
};
CHECK_SIZE(c_thread_safe, 0x24);
// @symbol ??0c_thread_safe@@QAE@_N@Z 0x32ec10
// @symbol ??1c_thread_safe@@QAE@XZ 0x32ed60

// ---- where memory comes from

// Where a heap gets its areas. This plain kind asks the kernel; the game has a source of its own, with other functions. new_area
// gives an area whose address is a multiple of alignment_mask + 1, or 0; `size` is in bytes. `for_page` is true for the memory of
// a page and false for the tables of the heap itself; neither of the two sources looks at it.
struct c_area_source
{
	c_area_source();
	virtual void delete_area(void *address, long size, bool for_page);
	virtual long get_page_size();
	virtual void *new_area(long alignment_mask, long size, bool for_page);
	virtual ~c_area_source();
};
CHECK_SIZE(c_area_source, 0x4);

// ---- the cache of the processor

extern bool g_heap_use_prefetch;       // always true

// Loads each cache line of `size` bytes of memory with the instruction `load`.
#define LOAD_CACHE_LINES(address, size, load) \
	if (g_heap_use_prefetch) \
	{ \
		for (; size > 0; size -= k_cache_line) \
		{ \
			__asm \
			{ \
				__asm mov eax, address \
				__asm load [eax] \
			} \
			address = (byte *)address + k_cache_line; \
		} \
	}

// Tells the processor to load `size` bytes of memory into its caches, because they are needed soon.
inline void prefetch(void *address, long size) { LOAD_CACHE_LINES(address, size, prefetcht0) }

// The same for memory that is needed only once, so that it does not push other things out of the caches.
inline void prefetch_once(void *address, long size) { LOAD_CACHE_LINES(address, size, prefetchnta) }

// ---- lists

// The head of a list, or a link in one. The two use the same places under names of their own; at the ends of the list a link
// has 0.
struct c_list
{
	union
	{
		c_list *last;           // 0x0: of a head
		c_list *previous;       // of a link
	};
	union
	{
		c_list *first;          // 0x4: of a head; 0 if the list is empty
		c_list *next;           // of a link
	};

	c_list();
	~c_list();
	void remove(c_list *list);
	void insert_first(c_list *list);
	void insert_before(c_list *list, c_list *link);
	void insert_after(c_list *list, c_list *link);
	void insert_only(c_list *list);
};
CHECK_SIZE(c_list, 0x8);
// @symbol ??0c_list@@QAE@XZ 0x32ee70
// @symbol ??1c_list@@QAE@XZ 0x32efa0

// ---- pages

struct c_bucket;
struct c_cache;
struct c_find;
struct c_heap;
struct c_new_pages;
struct c_page;

#define k_highest_address ((byte *)-1) // for first_page_last_byte: no page has room, so that every address is below
#define k_no_parent ((c_cache *)-1)    // in place of a parent: for the top cache, and for each page that is an area
#define k_no_size_key (-1)             // for a size_key: no group of page headers
#define k_usual_page (-1)              // for a size: a page as long as its cache has them, not one for an external allocation

// The bit vector of a page has a pair of bits for each allocation: 16 pairs in a word, that of the first allocation in the highest
// bits. The higher bit of a pair says that the allocation is allocated, the lower one that it is split: a page of a smaller cache.
#define k_allocations_in_word 16
#define k_first_allocated_bit 0x80000000
#define k_allocated_bits 0xaaaaaaaa    // the higher bits of all pairs
#define k_split_bits 0x55555555        // the lower ones

struct s_allocation                     // what is known about an address in a page: 0x28 bytes
{
	void *address;                  // 0x0: address looked up, which can be inside an allocation
	c_cache *cache;                 // 0x4
	bool exact;                     // 0x8: true at the start of an allocation. The first byte of a gap after a chunk also counts
	c_page *page;                   // 0xc
	dword allocated_mask;           // 0x10: the higher bit of its pair
	dword split_mask;               // 0x14: the lower one
	dword *bits;                    // 0x18: the word of the bit vector with this pair
	long index;                     // 0x1c: number of the allocation in the page
	long word_index;                // 0x20: number of the word
	long shift;                     // 0x24: bit number of the split bit, from 30 down to 0 in steps of two

	bool is_allocated() { return (*bits & allocated_mask) != 0; }
	bool is_split() { return (*bits & split_mask) != 0; }
};
CHECK_SIZE(s_allocation, 0x28);

// The links of a page are in base classes, one for each list. bucket_link is the beginning of the page, so a cast is enough to get
// from one to the other; for the others there are c_page::from_new_page_link and its like.
struct c_bucket_link { c_list bucket_link; };           // in c_bucket::pages
CHECK_SIZE(c_bucket_link, 0x8);
struct c_new_page_link : c_bucket_link { c_list new_page_link; };       // in one of the lists of c_new_pages::s_group
CHECK_SIZE(c_new_page_link, 0x10);
struct c_find_link : c_new_page_link
{
	c_list own_link;                // 0x10: in the page table of the heap
	c_find_link();
	~c_find_link();
};
CHECK_SIZE(c_find_link, 0x18);
// @symbol ??1c_bucket_link@@QAE@XZ 0x32efb0
// @symbol ??1c_new_page_link@@QAE@XZ 0x32efc0
// @symbol ??0c_find_link@@QAE@XZ 0x32f010
// @symbol ??1c_find_link@@QAE@XZ 0x32f070
// The compiler makes the destructors of the two smaller classes.

struct c_shared_find_link : c_find_link { c_list shared_link; };        // in the page table that heaps share
CHECK_SIZE(c_shared_find_link, 0x20);

// The header of a page.
struct c_page : c_shared_find_link      // 0x3c bytes and the bit vector
{
	byte *address;                  // 0x20
	long size;                      // 0x24: k_usual_page if the page is an allocation of the parent, otherwise the bytes of its area
	long version;                   // 0x28: see above; even as long as the page is there, odd in a header without a page
	short allocated;                // 0x2c: allocations that are allocated, split ones too
	short available;                // 0x2e: allocations that are free
	short first_free_word;          // 0x30: number of a word of the bit vector; all words before it are full
	c_cache *cache;                 // 0x34
	c_cache *parent;                // 0x38: that of its cache, or k_no_parent if the page is an area
	dword vector[1];                // 0x3c: the bit vector: vector_words words, as the cache says

	c_page(void *address, c_cache *cache, long size, c_cache *parent, long version);
	~c_page();

	long get_allocation_size();
	bool delete_allocation(s_allocation *allocation);
	void delete_all();
	// Return the neighbors in the list of the bucket, or 0.
	c_page *next() { return (c_page *)bucket_link.next; }
	c_page *previous() { return (c_page *)bucket_link.previous; }
	c_page *find_allocation(void *address, s_allocation *allocation, c_find *find, bool recursive);
	bool multiple_new(long *actual, void **addresses, long requested);
	void *new_allocation(bool split);
	long locate(void *place, bool *exact, long *word_index, long *shift);
	void describe(void *found, s_allocation *allocation);
	bool next_allocation(s_allocation *allocation, c_find *find);

	// Returns the page that a link belongs to, or 0 if there is no link. `offset` is that of the link in the page, in bytes.
	static c_page *from_link(c_list *link, long offset)
	{
		c_page *page;
		if (link != 0)
			page = (c_page *)((byte *)link - offset);
		else
			page = 0;
		return page;
	}
#define LINK_OFFSET(link) ((long)&((c_page *)0)->link)
	static c_page *from_new_page_link(c_list *link) { return from_link(link, LINK_OFFSET(new_page_link)); }
	static c_page *from_own_link(c_list *link) { return from_link(link, LINK_OFFSET(own_link)); }
	static c_page *from_shared_link(c_list *link) { return from_link(link, LINK_OFFSET(shared_link)); }
};
CHECK_SIZE(c_page, 0x40);
// @symbol ??1c_page@@QAE@XZ 0x32f6e0
// @symbol ??0c_page@@QAE@PAXPAUc_cache@@J1J@Z 0x32f0d0

// ---- buckets and caches

// What a bucket belongs to.
struct c_connections : c_system_limits, c_sizes // 0x18 bytes
{
	bool connected;                 // 0x1: the rest is set
	c_heap *heap;                   // 0x4
	c_new_pages *new_pages;         // 0x8
	c_cache *parent;                // 0xc: cache that supplies pages, or k_no_parent for the top cache
	c_find *own_find;               // 0x10: the page table of the heap
	c_find *shared_find;            // 0x14: the one that heaps share; 0 if this heap does not

	c_connections();
	~c_connections();
	c_cache *get_parent() { return parent; }
	void delete_from_find(c_page *page);
	void insert_in_find(c_page *page);
	void set_connections(c_heap *heap, c_new_pages *new_pages, c_cache *parent, c_find *own_find, c_find *shared_find);
};
CHECK_SIZE(c_connections, 0x18);
// @symbol ??0c_connections@@QAE@XZ 0x32f740
// @symbol ??1c_connections@@QAE@XZ 0x32f820

// The pages of one length of allocations that have room.
struct c_bucket : c_connections         // 0x58 bytes
{
	typedef void *(c_bucket::*address_function)(byte *address, long index);
	typedef long (c_bucket::*index_function)(long offset, bool *exact);

	long unknown_18;                // nothing here touches it
	long allocation_size;           // 0x1c: bytes, as the next two
	long chunk_size;                // 0x20
	long page_size;                 // 0x24
	long active_pages;              // 0x28: how many pages are in the list
	c_list pages;                   // 0x2c: those with room, sorted by address
	byte *first_page_last_byte;     // 0x34: address of the last byte of the first of them, k_highest_address if there is none
	long allocation_shift;          // 0x38: the exponent of allocation_size if that is a power of two, else 0
	long chunk_shift;               // 0x3c: the same for chunk_size, but only set if there are gaps between the chunks
	address_function get_address;   // 0x40: one of the functions below, for this kind of size
	index_function get_index;       // 0x48: maps a byte offset in a page to an allocation number and sets exact
	short allocations;              // 0x50: in a page
	short chunk_allocations;        // 0x52: in a chunk
	short vector_words;             // 0x54: length of a bit vector, in words of 32 bits
	short size_key;                 // 0x56: number of the group of page headers in c_new_pages::groups, or k_no_size_key

	c_bucket(long allocation_size, long chunk_size, long page_size);
	c_page *first_page() { return (c_page *)pages.first; }
	c_page *last_page() { return (c_page *)pages.last; }
	~c_bucket();

	void use_chunks();
	// From the number of an allocation in its page to its address, and back. `base` is the address of the page, `offset` counts from
	// there in bytes, and *exact says whether an allocation begins at it.
	void *address_of(byte *base, long index) { return (this->*get_address)(base, index); }
	long index_of(long offset, bool *exact) { return (this->*get_index)(offset, exact); }
	void *address_by_shift(byte *address, long index);
	void *address_by_multiplication(byte *address, long index);
	void *chunk_address_by_shift(byte *address, long index);
	void *chunk_address_by_multiplication(byte *address, long index);
	long index_by_shift(long offset, bool *exact);
	long index_by_division(long offset, bool *exact);
	long chunk_index_by_shift(long offset, bool *exact);
	long chunk_index_by_division(long offset, bool *exact);

	bool delete_from_page(void *address, c_page *page, long version);
	void remove_page(c_page *page);
	void insert_page(c_page *page);
	bool multiple_delete(struct s_deleted *deleted, long *actual, long count);
	bool multiple_new_from_pages(long *actual, void **addresses, long requested);
	void *new_from_page(bool split, long size);
	void delete_empty_pages(long maximum_pages);
	void connect_bucket(c_heap *heap, c_new_pages *new_pages, c_cache *parent, c_find *own_find, c_find *shared_find);
};
CHECK_SIZE(c_bucket, 0x58);
// @symbol ??0c_bucket@@QAE@JJJ@Z 0x32fd20
// @symbol ??1c_bucket@@QAE@XZ 0x32fcd0

// An allocation that waits to go back to its page. `version` is that of the page when it was found.
struct s_deleted { void *address; c_page *page; long version; };
CHECK_SIZE(s_deleted, 0xc);

// What serves one length of allocations.
struct c_cache : c_bucket               // 0x88 bytes
{
	bool stacks_active;             // 0x58: the stacks are in use
	bool reuse_deleted;             // 0x59: deleted allocations can be handed out again without going back to their page
	short stack_size;               // 0x5a: allocations for which each stack has room; with 0 or 1 the stacks are never made
	short batch;                    // 0x5c: how many allocations it asks the pages for at once, to fill `ready`; see grow_batch
	short children;                 // 0x5e: how many caches have this one as their parent
	s_deleted *deleted;             // 0x60: a stack: allocations that have to go back. Their pages count them as allocated
	void **ready;                   // 0x64: a stack: allocations that can be handed out. The same goes for their pages
	c_thread_safe *thread_safe;     // 0x68: the lock of the heap, which says whether the one below is needed
	long deleted_count;             // 0x6c
	long ready_count;               // 0x70
	c_spinlock spinlock;            // 0x74: guards the bucket and the stacks

	c_cache(long allocation_size, long stack_size, long chunk_size, long page_size, bool reuse_deleted, c_thread_safe *thread_safe);
	~c_cache();

	__forceinline void claim() { if (thread_safe->must_lock()) spinlock.claim(); }
	__forceinline void release() { if (thread_safe->must_lock()) spinlock.release(); }
	// Makes the batch twice as large, up to stack_size. Called before each time that `ready` is filled from the pages.
	void grow_batch()
	{
		if (batch < stack_size)
		{
			batch *= 2;
			if (batch > stack_size)
				batch = stack_size;
		}
	}
	void create_stacks();
	void *new_data_page();
	bool delete_allocation(void *address, c_page *page, long version);
	void forget_all();
	c_page *find_child_page(void *address, c_find *find);
	c_page *find_page(void *address, c_find *find);
	bool multiple_new(long *actual, void **addresses, long requested);
	void *new_allocation();
	void *new_from_bucket(bool split, long size);
	void release_empty_pages(long maximum_pages);
	bool is_in_stacks(void *address);
	bool return_stacks();
	bool next_page(s_allocation *allocation, c_find *find);
	void connect_cache(c_heap *heap, c_new_pages *new_pages, c_cache *parent, c_find *own_find, c_find *shared_find);
	bool delete_data_page(void *address);
};
CHECK_SIZE(c_cache, 0x88);
// @symbol ??0c_cache@@QAE@JJJJ_NPAUc_thread_safe@@@Z 0x32e020
// @symbol ??1c_cache@@QAE@XZ 0x32ea30

// ---- the pages of a heap

// All pages of a heap and its permanent memory.
struct c_new_pages : c_system_limits, c_sizes // 0x50 bytes
{
	struct s_group                  // page headers with room for bit vectors of the same length
	{
		long maximum_allocations; // 0x0: the most that a page may have
		c_list top_pages;       // 0x4: pages of the top cache
		c_list unused;          // 0xc: headers without a page
		c_list lower_pages;     // 0x14: pages of all other caches, the external one too
		long vector_bytes;      // 0x1c: the longest bit vector of the group, in bytes. create_page takes the number for one of
		                        // words, so there is four times as much room as that, as in the original
	};

	long permanent_used;            // 0x4: how many bytes of permanent_block are given away
	long group_count;               // 0x8
	long maximum_blocks;            // 0xc: for how many blocks the table has room
	long page_size;                 // 0x10: that of the source, in bytes; also the length of a block
	long root_size;                 // 0x14: bytes of the area with the groups
	long table_size;                // 0x18: bytes of the table of blocks; 0 as long as it is after the groups
	long block_count;               // 0x1c
	long version;                   // 0x20: that of the page made last
	byte *permanent_block;          // 0x24: the block from which new_permanent takes memory now
	s_group *groups;                // 0x28: by the length of their bit vectors
	void **blocks;                  // 0x2c: areas with page headers or permanent memory; they go only with the heap
	c_area_source *source;          // 0x30
	c_cache *top_cache;             // 0x34
	c_thread_safe *thread_safe;     // 0x38
	c_spinlock spinlock;            // 0x3c: guards the groups, their lists and the blocks

	c_new_pages(const long *vector_words, c_area_source *source, long count, c_thread_safe *thread_safe);
	~c_new_pages();

	__forceinline void claim() { if (thread_safe->must_lock()) spinlock.claim(); }
	__forceinline void release() { if (thread_safe->must_lock()) spinlock.release(); }
	void *new_area(long alignment_mask, long size, bool for_page);
	void delete_page(c_page *page);
	short find_group(short allocations);
	void grow_block_table();
	c_page *create_page(c_cache *cache, long size);
	void delete_all(bool keep_memory);
	void *new_permanent(long size);
	bool next_page(s_allocation *allocation, c_find *find);
};
CHECK_SIZE(c_new_pages, 0x50);
inline bool c_cache::next_page(s_allocation *allocation, c_find *find) { return new_pages->next_page(allocation, find); }
// @symbol ??0c_new_pages@@QAE@PBJPAUc_area_source@@JPAUc_thread_safe@@@Z 0x32b0e0
// @symbol ??1c_new_pages@@QAE@XZ 0x32bd20

// ---- finding the page of an address

#define k_no_address 0xffffffff        // an empty entry of the table of recent addresses has these two
#define k_no_page ((c_page *)-1)
#define k_hash_multiplier 0xb0b38edb   // spreads the addresses; the highest bits of the product are used

// A page table, with a second table that remembers the pages of recent addresses.
struct c_find : c_system_limits, c_sizes  // 0x7c bytes
{
	struct s_recent_page
	{
		size_t address;         // a multiple of the smallest page size, or k_no_address
		c_page *page;
		void clear() { address = k_no_address; page = k_no_page; }
	};

	long hash_size;                 // 0x4: lists in the page table; a power of two, as recent_size
	long hash_mask;                 // 0x8: hash_size less 1
	long hash_shift;                // 0xc: 32 less the exponent of hash_size
	bool shared;                    // 0x10: several heaps use this table: pages hang in it by their shared_link, not by own_link
	bool can_grow;                  // 0x11: allows the page table to grow. Cleared when growth fails
	long recent_size;               // 0x14: entries of the table of recent addresses
	dword top_page_mask;            // 0x18: page size of the top cache less 1; all bits are set as long as it is not known
	dword smallest_page_mask;       // 0x1c: the smallest page size less 1
	long recent_calls;              // 0x20: calls of find_recent, counted up to recent_threshold; from then on that table is used
	long recent_mask;               // 0x24: recent_size less 1
	long recent_shift;              // 0x28: 32 less the exponent of recent_size
	long recent_threshold;          // 0x2c
	c_list *hash;                   // 0x30: the page table
	s_recent_page *recent;          // 0x34: the table of recent addresses; is after the page table in the same area
	c_area_source *source;          // 0x38
	c_thread_safe *thread_safe;     // 0x3c: the lock of the heap, or g_heap_table_guard for the table that heaps share
	long unknown_40;                // nothing here touches it
	c_sharelock sharelock;          // 0x44: guards both tables
	c_spinlock spinlock;            // 0x64: claimed while the tables grow
	long page_count;                // 0x78: pages in the page table

	c_find(long hash_size, long recent_size, long threshold, bool shared, bool can_grow, c_area_source *source, c_thread_safe *thread_safe);
	~c_find();

	__forceinline void claim_exclusive() { if (thread_safe->must_lock()) sharelock.claim_exclusive(); }
	__forceinline void claim_shared() { if (thread_safe->must_lock()) sharelock.claim_shared(); }
	__forceinline void upgrade() { if (thread_safe->must_lock()) sharelock.upgrade(); }
	__forceinline void release_exclusive() { if (thread_safe->must_lock()) sharelock.release_exclusive(); }
	__forceinline void release_shared() { if (thread_safe->must_lock()) sharelock.release_shared(); }
	// Counts the calls from 0 again: if recent_threshold is above 0, the table of recent addresses is not used until there are as
	// many of them. Its entries stay, also those of pages that are deleted meanwhile; these are found later, as in the original.
	void reset_recent() { recent_calls = 0; }

	// Returns the beginning of the smallest page in which the address is: this is what the table of recent addresses looks for.
	size_t smallest_page_of(const void *address) { return (size_t)address & ~(size_t)smallest_page_mask; }
	// Returns how many bytes the addresses that a page has in that table are apart: there is one for each allocation, or, if these are
	// shorter, one for each smallest page.
	long recent_step(c_cache *cache)
	{
		long step = cache->allocation_size;
		if (step <= (long)smallest_page_mask)
			step = smallest_page_mask + 1;
		return step;
	}
	// Return the place of an address in the two tables, by the highest bits of a product that spreads the addresses.
	c_list *get_list(void *address) { return &hash[(LOWER_HALF(address) * k_hash_multiplier >> hash_shift) & hash_mask]; }
	s_recent_page *get_recent(size_t address) { return &recent[(LOWER_HALF(address) * k_hash_multiplier >> recent_shift) & recent_mask]; }
	// Returns whether it is time to grow: there are more than three quarters as many pages as lists.
	__forceinline bool is_crowded() { return page_count + hash_size / 4 > hash_size; }
	bool find_recent(void *address, c_page **page);
	void delete_page(c_page *page);
	bool contains(void *address, c_cache *top_cache);
	void remember_page(void *address, c_page *page, long version);
	void set_masks(dword top_page_mask, dword smallest_page_mask);
	bool next_allocation(bool *allocated, void **address, c_cache *top_cache, long *size);
	bool delete_allocation(void *address, c_cache *start_cache);
	bool find_allocation(void *address, s_allocation *allocation, c_cache *top_cache, long *size);
	c_page *find_page(void *address, c_cache *parent);
	void grow();
	void insert_page(c_page *page);
};
CHECK_SIZE(c_find, 0x7c);
// @symbol ??0c_find@@QAE@JJJ_N0PAUc_area_source@@PAUc_thread_safe@@@Z 0x32cdf0
// @symbol ??1c_find@@QAE@XZ 0x32d600

// ---- the heap

// The heap itself: which cache serves which size, and what works on all caches together.
struct c_heap : c_system_limits, c_sizes  // 0x58 bytes
{
	bool active;                    // 0x1: false until all is set up, and again when the heap goes
	long free_pages_kept;           // 0x4: the top cache deletes empty pages only while more pages than this have room
	dword smallest_page_mask;       // 0x8: the smallest page size of all caches, less 1
	long cache_count;               // 0xc: the top cache and the external cache are counted, too
	long minimum_size;              // 0x10: the shortest allocation, in bytes. Never read
	long large_size;                // 0x14: from this size on, in bytes, large_table counts and not small_table
	long maximum_size;              // 0x18: the longest allocation, in bytes, that does not go to the external cache
	long small_table_size;          // 0x1c: bytes
	long large_table_size;          // 0x20: bytes
	long small_shift;               // 0x24: the exponent of the stride: each entry of the table stands for so many sizes in a row
	long large_shift;               // 0x28: index in large_table is (size in bytes - 1) >> large_shift
	c_cache **small_table;          // 0x2c: the cache for each size, see get_cache
	c_cache **large_table;          // 0x30: is after it in the same area
	c_cache **caches;               // 0x34: by size; the last two are the top cache and the external cache
	c_cache *external_cache;        // 0x38
	c_new_pages *new_pages;         // 0x3c
	long unknown_40;                // nothing here touches it
	c_find *own_find;               // 0x44: the page table of this heap
	c_find *shared_find;            // 0x48: the one that heaps share; 0 if this heap does not
	c_area_source *source;          // 0x4c
	c_cache *top_cache;             // 0x50
	c_thread_safe *thread_safe;     // 0x54: the lock of the heap

	c_heap(c_cache **small_caches, c_cache **large_caches, long free_bytes_kept, c_new_pages *new_pages, c_find *own_find,
		c_find *shared_find, c_area_source *source, long small_count, long large_count, long small_stride, long large_stride, c_thread_safe *thread_safe);
	~c_heap();

	bool find_allocation(void *address, s_allocation *allocation, long *size);
	c_cache *get_cache(long size);
	bool contains(void *address);
	void lock_all();
	bool multiple_delete(long count, void **addresses, long size);
	void *new_allocation(long size, long *actual_size, bool zero);
	bool trim(long free_bytes_kept);
	void unlock_all(bool keep_caches);
	bool is_allocated(void *address, long *size);
	bool next_allocation(bool *allocated, void **address, long *size);
	bool delete_allocation(void *address, long size);
	void delete_all(bool keep_memory);
	bool multiple_new(long *actual, void **addresses, long requested, long size, long *actual_size, bool zero);
	void *resize(void *address, long new_size, long minimum_change, long *actual_size, bool keep_old, bool zero);
	void *new_permanent(long size) { return new_pages->new_permanent(size); }
};
CHECK_SIZE(c_heap, 0x58);
// @symbol ??0c_heap@@QAE@PAPAUc_cache@@0JPAUc_new_pages@@PAUc_find@@2PAUc_area_source@@JJJJPAUc_thread_safe@@@Z 0x32c490
// @symbol ??1c_heap@@QAE@XZ 0x32c3e0
