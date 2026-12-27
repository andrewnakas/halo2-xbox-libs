// The heap library: a heap that keeps allocations of equal length together in pages. Its messages call it "ROCKALL_FRONT_END". Begin with
// heap_front_end.cpp, the calls that others see, then heap.cpp; heap_cache.cpp, heap_bucket.cpp and heap_page.cpp show how an allocation is made.
//
// Words used here:
//   cache            serves one length of allocations. A cache is a bucket with two stacks in front: allocations that are ready to be handed
//                    out, and deleted ones that still have to go back to their pages. A size goes to the cache with the shortest length that holds it.
//   bucket           the pages of one length that have room, sorted by address
//   page             a piece of memory divided into allocations of one length, a power of two long. Its header (c_page) with the bit vector,
//                    two bits for each allocation, stands elsewhere.
//   parent, child    the memory of a page is an allocation of a cache with longer allocations, its parent. Such an allocation is `split`.
//   top cache        the one at the end of that chain: its pages, one allocation each, come from the area source.
//   external cache   for all that is too long for the other caches: each allocation has a page and an area of its own.
//   chunk            allocations may be packed into chunks of a page if they do not divide it evenly; what is left of a chunk is lost
//   find             the table that gives the page of an address (heap_find.cpp). Each heap has its own, and heaps can share one more, so that
//                    one heap can free what another one allocated.
//   version          a number of a page that changes when the page goes: who remembers a page also remembers its version
//   area             memory from the area source, by default from the kernel (heap_areas.cpp)
//   claim, release   to take a lock and give it back. If the heap was made without locks, nothing is claimed; c_thread_safe decides that.
//   to report        report_failure (heap_failures.cpp): print a message and raise an exception. It is not expected to return.
//
// The game makes one such heap, for its network code (81780): with 31 lengths of 4 to 960 bytes and 16 of 1024 to 65536, stacks of length 0,
// without locks, without a shared table, and with an area source of its own. So much of what stands here never runs there.
#pragma once
#include "xl.h"
#include "layout_checks.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	dword __stdcall GetCurrentThreadId();
}

#define k_forever (-1)                 // no limit in time
#define k_cache_line 0x20              // bytes of memory that the processor loads at once

// @symbol ??3@YAXPAX@Z 0x321379
// @symbol ??3@YAXPAX0@Z 0x175f40
void __cdecl operator delete(void *);
inline void *__cdecl operator new(unsigned int, void *address) { return address; }
void __cdecl operator delete(void *, void *);

// ---- numbers that several threads change. Increment and decrement give back the new value, the others the old one.

#pragma warning(disable: 4405)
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

struct c_sizes
{
	static bool __cdecl get_shift(long size, long *shift);
	static bool __cdecl is_power_of_two(long size);
};
CHECK_SIZE(c_sizes, 0x1);

extern long g_heap_system_limits_users;
extern long g_heap_area_alignment;
extern short g_heap_processor_count;
extern long g_heap_machine_memory;
extern long g_heap_page_size;

// counts its objects; the first one fills in the values above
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

#define k_usual_spins 0x1000
#define k_usual_waiting 0x100

// a lock for one thread at a time
struct c_spinlock : c_system_limits     // 0x14 bytes
{
	long maximum_spins;             // 0x0: not used: a thread that finds the lock claimed sleeps at once
	long maximum_waiting;           // 0x4: the limit of the semaphore
	void *semaphore;                // 0x8: made when a thread has to wait for the first time
	volatile long active;           // 0xc: 1 while the lock is claimed
	volatile long waiting;          // 0x10: threads that sleep

	c_spinlock(long maximum_spins = k_usual_spins, long maximum_waiting = k_usual_waiting);
	~c_spinlock();

	bool create_semaphore();
	bool wait(long timeout);
	void wake();

	// the same for all claims: false if the time is over, which cannot happen with k_forever
	__forceinline bool try_claim() { return atomic_compare_exchange(&active, 1, 0) == 0 ? true : false; }
	__forceinline bool claim(long timeout = k_forever)
	{
		if (!try_claim())
			return wait(timeout);
		return true;
	}
	__forceinline void release()
	{
		atomic_exchange(&active, 0);
		if (waiting > 0)
			wake();
	}
};
CHECK_SIZE(c_spinlock, 0x14);
// @symbol ??0c_spinlock@@QAE@JJ@Z 0x32ae90
// @symbol ??1c_spinlock@@QAE@XZ 0x32b070

// many readers or one writer
struct c_sharelock : c_system_limits    // 0x20 bytes
{
	long maximum_spins;             // 0x0: not used, as above
	long maximum_shared;            // 0x4: readers at a time
	volatile long exclusive;        // 0x8: writers that hold or want the lock
	volatile long total;            // 0xc: everybody that holds or wants the lock
	void *shared_semaphore;         // 0x10
	volatile long shared_waiting;   // 0x14: readers that sleep
	void *exclusive_semaphore;      // 0x18
	volatile long exclusive_waiting; // 0x1c: writers that sleep

	c_sharelock(long maximum_spins = k_usual_spins, long maximum_shared = k_usual_waiting);
	~c_sharelock();

	bool create_semaphore(void **semaphore);
	void wake();
	bool wait_exclusive(long timeout);
	bool wait_shared(long timeout);
	bool sleep(volatile long *waiting, void **semaphore, long timeout);

	// from reading to writing. Other writers may come first
	bool upgrade(long timeout = k_forever)
	{
		atomic_increment(&exclusive);
		if (total != 1)
			return wait_exclusive(timeout);
		return true;
	}
	bool claim_exclusive(long timeout = k_forever)
	{
		atomic_increment(&total);
		atomic_increment(&exclusive);
		if (total != 1)
			return wait_exclusive(timeout);
		return true;
	}
	bool claim_shared(long timeout = k_forever)
	{
		atomic_increment(&total);
		if (exclusive > 0 || total > maximum_shared)
			return wait_shared(timeout);
		return true;
	}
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

// The lock of a whole heap. A thread claims it, then all the others, and engages it: from then on it passes the others without
// claiming them.
struct c_thread_safe                    // 0x24 bytes
{
	long claimed_by;                // 0x0: a thread, or k_nobody
	long engaged_by;                // 0x4: the same
	long recursion;                 // 0x8: further claims of that thread
	c_spinlock lock;                // 0xc
	bool active;                    // 0x20: false for a heap without locks

	c_thread_safe(bool active);
	~c_thread_safe();

	bool claim_global();
	void engage_global();
	bool release_global(bool force);

	bool must_lock() { return active && GetCurrentThreadId() != engaged_by; }
};
CHECK_SIZE(c_thread_safe, 0x24);
// @symbol ??0c_thread_safe@@QAE@_N@Z 0x32ec10
// @symbol ??1c_thread_safe@@QAE@XZ 0x32ed60

// ---- where memory comes from

// the plain kind takes the memory of the machine; the game has one of its own, with other functions
struct c_area_source
{
	c_area_source();
	virtual void delete_area(void *address, long size, bool commit);
	virtual long get_page_size();
	virtual void *new_area(long alignment_mask, long size, bool commit);
	virtual ~c_area_source();
};
CHECK_SIZE(c_area_source, 0x4);

// ---- processor cache lines

extern bool g_heap_use_prefetch;       // always true

// loads memory into all levels of the cache
inline void prefetch(void *address, long size)
{
	if (g_heap_use_prefetch)
	{
		for (; size > 0; size -= k_cache_line)
		{
			__asm
			{
				mov eax, address
				prefetcht0 [eax]
			}
			address = (byte *)address + k_cache_line;
		}
	}
}

// the same for memory that is needed only once
inline void prefetch_once(void *address, long size)
{
	if (g_heap_use_prefetch)
	{
		for (; size > 0; size -= k_cache_line)
		{
			__asm
			{
				mov eax, address
				prefetchnta [eax]
			}
			address = (byte *)address + k_cache_line;
		}
	}
}

// ---- lists

struct c_list                           // both the head of a list (last, first) and a link in it (previous, next)
{
	c_list *last;                   // 0x0
	c_list *first;                  // 0x4

	c_list();
	~c_list();
	void remove(c_list *list);
	void insert_first(c_list *list);
	void insert_before(c_list *list, c_list *link);
	void insert_after(c_list *list, c_list *link);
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

#define k_no_parent ((c_cache *)-1)    // a cache whose pages are areas, and a page that is an area
#define k_usual_page (-1)              // for a size: a page as its cache has them, not one for a single large allocation

// the bit vector of a page: 16 allocations in a word, the first one in the highest bits. The higher bit of a pair says that the
// allocation is used, the lower one that it is split.
#define k_allocations_in_word 16
#define k_first_allocated_bit 0x80000000
#define k_allocated_bits 0xaaaaaaaa    // the higher bits of all pairs
#define k_split_bits 0x55555555

struct s_allocation                     // where an address belongs: 0x28 bytes
{
	void *address;                  // 0x0
	c_cache *cache;                 // 0x4
	bool exact;                     // 0x8: the address is the start of an allocation
	c_page *page;                   // 0xc
	dword allocated_mask;           // 0x10: its bit in *vector
	dword split_mask;               // 0x14: the bit says that the allocation is a page of a smaller cache
	dword *vector;                  // 0x18: the word of the bit vector
	long index;                     // 0x1c: number of the allocation in the page
	long word;                      // 0x20: number of the word
	long shift;                     // 0x24: position of the two bits
};
CHECK_SIZE(s_allocation, 0x28);

// The links of a page stand in base classes, one for each list; the page finds itself again by the offset of a link.
struct c_bucket_link { c_list bucket_link; };
CHECK_SIZE(c_bucket_link, 0x8);
struct c_new_page_link : c_bucket_link { c_list new_page_link; };
CHECK_SIZE(c_new_page_link, 0x10);
struct c_find_link : c_new_page_link
{
	c_list own_link;                // 0x10: in the table of the heap
	c_find_link();
	~c_find_link();
};
CHECK_SIZE(c_find_link, 0x18);
// @symbol ??1c_bucket_link@@QAE@XZ 0x32efb0
// @symbol ??1c_new_page_link@@QAE@XZ 0x32efc0
// @symbol ??0c_find_link@@QAE@XZ 0x32f010
// @symbol ??1c_find_link@@QAE@XZ 0x32f070
// The compiler makes the destructors of the two smaller classes.

struct c_shared_find_link : c_find_link { c_list shared_link; };
CHECK_SIZE(c_shared_find_link, 0x20);

struct c_page : c_shared_find_link      // 0x3c bytes and the bit vector
{
	byte *address;                  // 0x20
	long size;                      // 0x24: k_usual_page if it is an allocation of the parent, otherwise the bytes of its area
	long version;                   // 0x28: see above; a new page gets an even one, a deleted one has an odd one
	short allocated;                // 0x2c: how many are
	short available;                // 0x2e: how many are not
	short first_free;               // 0x30: the words of the bit vector before this one are full
	c_cache *cache;                 // 0x34
	c_cache *parent;                // 0x38: that of its cache, or k_no_parent if the page is an area
	dword vector[1];                // 0x3c: as many words as the cache says

	c_page(void *address, c_cache *cache, long size, c_cache *parent, long version);
	~c_page();

	long get_allocation_size();
	bool delete_allocation(s_allocation *allocation);
	void delete_all();
	// the neighbours in the list of the bucket, 0 at its ends
	c_page *next() { return (c_page *)bucket_link.first; }
	c_page *previous() { return (c_page *)bucket_link.last; }
	c_page *find_allocation(void *address, s_allocation *allocation, c_find *find, bool recursive);
	bool multiple_new(long *actual, void **addresses, long requested);
	void *new_allocation(bool split);
	bool next_allocation(s_allocation *allocation, c_find *find);

	// the page that a link belongs to, 0 for none
	static c_page *from_link(c_list *link, long offset)
	{
		c_page *page;
		if (link != 0)
			page = (c_page *)((byte *)link - offset);
		else
			page = 0;
		return page;
	}
	static c_page *from_new_page_link(c_list *link) { return from_link(link, 0x8); }
	static c_page *from_own_link(c_list *link) { return from_link(link, 0x10); }
	static c_page *from_shared_link(c_list *link) { return from_link(link, 0x18); }
};
CHECK_SIZE(c_page, 0x40);
// @symbol ??1c_page@@QAE@XZ 0x32f6e0
// @symbol ??0c_page@@QAE@PAXPAUc_cache@@J1J@Z 0x32f0d0

// ---- buckets and caches

// what a cache belongs to
struct c_connections : c_system_limits, c_sizes // 0x18 bytes
{
	bool active;                    // 0x1: the rest is set
	c_heap *heap;                   // 0x4
	c_new_pages *new_pages;         // 0x8
	c_cache *parent;                // 0xc
	c_find *own_find;               // 0x10
	c_find *shared_find;            // 0x14: 0 if the heap shares no table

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

struct c_bucket : c_connections         // 0x58 bytes
{
	typedef void *(c_bucket::*address_function)(byte *address, long index);
	typedef long (c_bucket::*index_function)(long offset, bool *exact);

	long unknown_18;                // nothing here touches it
	long allocation_size;           // 0x1c: bytes, as the next two
	long chunk_size;                // 0x20
	long page_size;                 // 0x24
	long active_pages;              // 0x28: how many are in the list
	c_list pages;                   // 0x2c: those with room, sorted by address
	byte *first_page_end;           // 0x34: the last byte of the first of them
	long allocation_shift;          // 0x38: exponents, if the sizes are powers of two
	long chunk_shift;               // 0x3c
	address_function get_address;   // 0x40: one of the functions below, for this kind of size
	index_function get_index;       // 0x48
	short allocations;              // 0x50: in a page
	short chunk_allocations;        // 0x52: in a chunk
	short vector_size;              // 0x54: words of a bit vector
	short size_key;                 // 0x56: the group of page headers (c_new_pages::s_group), -1 until it is known

	c_bucket(long allocation_size, long chunk_size, long page_size);
	c_page *first_page() { return (c_page *)pages.first; }
	c_page *last_page() { return (c_page *)pages.last; }
	~c_bucket();

	void use_chunks();
	// address and number of an allocation in a page. `exact`: the offset is the start of the allocation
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

// an allocation that waits to go back to its page; `version` is that of the page when it was found
struct s_deleted { void *address; c_page *page; long version; };
CHECK_SIZE(s_deleted, 0xc);

struct c_cache : c_bucket               // 0x88 bytes
{
	bool stacks_active;             // 0x58
	bool reuse_deleted;             // 0x59: deleted allocations are handed out again without going to their page
	short stack_size;               // 0x5a: room in each of the two stacks; with 0 or 1 they are never made
	short batch;                    // 0x5c: how many allocations are taken from the pages at once
	short children;                 // 0x5e: caches whose pages come from this one
	s_deleted *deleted;             // 0x60: the stack of deleted allocations
	void **ready;                   // 0x64: the stack of those to hand out; their pages count them as allocated
	c_thread_safe *thread_safe;     // 0x68
	long deleted_count;             // 0x6c
	long ready_count;               // 0x70
	c_spinlock spinlock;            // 0x74

	c_cache(long allocation_size, long stack_size, long chunk_size, long page_size, bool reuse_deleted, c_thread_safe *thread_safe);
	~c_cache();

	__forceinline void claim() { if (thread_safe->must_lock()) spinlock.claim(); }
	__forceinline void release() { if (thread_safe->must_lock()) spinlock.release(); }
	// twice as many the next time, at most stack_size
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
	c_page *find_smaller_page(void *address, c_find *find);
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

// ---- all pages of a heap: their headers, and where their memory comes from

struct c_new_pages : c_system_limits, c_sizes // 0x50 bytes
{
	struct s_group                  // page headers whose bit vectors have the same length
	{
		long allocations;       // 0x0: the most that a page may have
		c_list top_pages;       // 0x4: pages of the top cache
		c_list unused;          // 0xc: headers without a page
		c_list lower_pages;     // 0x14: pages of all other caches, large allocations too
		long vector_size;       // 0x1c: bytes of a bit vector. create_page takes them for words, so there is
	                                // four times as much room as is used, as in the original
	};

	long permanent_used;            // 0x4: bytes of permanent_block
	long group_count;               // 0x8
	long maximum_blocks;            // 0xc: the length of the table of blocks
	long page_size;                 // 0x10: of the area source; also the length of a block
	long root_size;                 // 0x14: of the area with the groups
	long table_size;                // 0x18: bytes; 0 as long as the table of blocks stands behind the groups
	long block_count;               // 0x1c
	long version;                   // 0x20: that of the page made last
	byte *permanent_block;          // 0x24: the block for new_permanent
	s_group *groups;                // 0x28: by the length of their bit vectors
	void **blocks;                  // 0x2c: areas with page headers or permanent memory; they go only with the heap
	c_area_source *source;          // 0x30
	c_cache *top_cache;             // 0x34
	c_thread_safe *thread_safe;     // 0x38
	c_spinlock spinlock;            // 0x3c

	c_new_pages(const long *vector_sizes, c_area_source *source, long count, c_thread_safe *thread_safe);
	~c_new_pages();

	__forceinline void claim() { if (thread_safe->must_lock()) spinlock.claim(); }
	__forceinline void release() { if (thread_safe->must_lock()) spinlock.release(); }
	void *new_area(long mask, long size, bool commit);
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

#define k_no_address 0xffffffff        // an entry of the recent addresses that is empty
#define k_no_page ((c_page *)-1)
#define k_hash_multiplier 0xb0b38edb   // spreads the addresses; the highest bits of the product are used

struct c_find : c_system_limits, c_sizes  // 0x7c bytes
{
	struct s_recent_page { dword address; c_page *page; };  // the address is a multiple of the smallest page

	long hash_size;                 // 0x4: lists in the table; a power of two, as recent_size
	long hash_mask;                 // 0x8
	long hash_shift;                // 0xc: 32 less the exponent
	bool shared;                    // 0x10: the table of several heaps: pages hang in it by their shared_link
	bool can_grow;                  // 0x11
	long recent_size;               // 0x14: entries of the table of recent addresses
	dword top_mask;                 // 0x18: page size of the top cache less 1; all bits are set as long as it is not known
	dword smallest_page_mask;       // 0x1c: the smallest page size less 1
	long recent_calls;              // 0x20: counts until recent_threshold; then the second table is used
	long recent_mask;               // 0x24
	long recent_shift;              // 0x28
	long recent_threshold;          // 0x2c
	c_list *hash;                   // 0x30: the table: lists of pages
	s_recent_page *recent;          // 0x34: stands behind it in the same area
	c_area_source *source;          // 0x38
	c_thread_safe *thread_safe;     // 0x3c
	long unknown_40;                // nothing here touches it
	c_sharelock sharelock;          // 0x44
	c_spinlock spinlock;            // 0x64: claimed while the tables grow
	long page_count;                // 0x78

	c_find(long hash_size, long recent_size, long threshold, bool shared, bool can_grow, c_area_source *source, c_thread_safe *thread_safe);
	~c_find();

	__forceinline void claim_exclusive() { if (thread_safe->must_lock()) sharelock.claim_exclusive(); }
	__forceinline void claim_shared() { if (thread_safe->must_lock()) sharelock.claim_shared(); }
	__forceinline void upgrade() { if (thread_safe->must_lock()) sharelock.upgrade(); }
	__forceinline void release_exclusive() { if (thread_safe->must_lock()) sharelock.release_exclusive(); }
	__forceinline void release_shared() { if (thread_safe->must_lock()) sharelock.release_shared(); }
	// The second table counts as unused again. Its entries stay, and with a recent_threshold above 0 also those of pages that are
	// deleted meanwhile, as in the original.
	void reset_recent() { recent_calls = 0; }

	c_list *get_list(void *address) { return &hash[((dword)address * k_hash_multiplier >> hash_shift) & hash_mask]; }
	s_recent_page *get_recent(dword address) { return &recent[(address * k_hash_multiplier >> recent_shift) & recent_mask]; }
	bool find_recent(void *address, c_page **page);
	void delete_page(c_page *page);
	bool contains(void *address, c_cache *top_cache);
	void remember_page(void *address, c_page *page, long version);
	void set_masks(dword top_mask, dword smallest_page_mask);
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

struct c_heap : c_system_limits, c_sizes  // 0x58 bytes
{
	bool active;                    // 0x1: false until all is set up, and again when the heap goes
	long free_pages_kept;           // 0x4: empty pages of the top cache that are not given back
	dword smallest_page_mask;       // 0x8: the smallest page size of all caches, less 1
	long cache_count;               // 0xc: the external cache too
	long minimum_size;              // 0x10: the shortest allocation
	long large_size;                // 0x14: from this size on the second table counts
	long maximum_size;              // 0x18: the longest allocation that has a cache
	long small_table_size;          // 0x1c: bytes
	long large_table_size;          // 0x20
	long small_shift;               // 0x24: the exponent of the stride, the step of sizes from one entry to the next
	long large_shift;               // 0x28
	c_cache **small_table;          // 0x2c: the cache for each size
	c_cache **large_table;          // 0x30: stands behind it in the same area
	c_cache **caches;               // 0x34: by size; the last two are the top cache and the external cache
	c_cache *external_cache;        // 0x38
	c_new_pages *new_pages;         // 0x3c
	long unknown_40;                // nothing here touches it
	c_find *own_find;               // 0x44
	c_find *shared_find;            // 0x48: 0 if the heap shares no table
	c_area_source *source;          // 0x4c
	c_cache *top_cache;             // 0x50
	c_thread_safe *thread_safe;     // 0x54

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
	bool next_allocation(bool *active, void **address, long *size);
	bool delete_allocation(void *address, long size);
	void delete_all(bool keep_memory);
	bool multiple_new(long *actual, void **addresses, long requested, long size, long *actual_size, bool zero);
	void *resize(void *address, long new_size, long minimum_change, long *actual_size, bool keep_old, bool zero);
	void *new_permanent(long size) { return new_pages->new_permanent(size); }
};
CHECK_SIZE(c_heap, 0x58);
// @symbol ??0c_heap@@QAE@PAPAUc_cache@@0JPAUc_new_pages@@PAUc_find@@2PAUc_area_source@@JJJJPAUc_thread_safe@@@Z 0x32c490
// @symbol ??1c_heap@@QAE@XZ 0x32c3e0
