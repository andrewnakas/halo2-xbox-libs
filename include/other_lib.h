// The heap library (329d20..330310): a front end over a heap of size classes ("caches"), each cache a bucket of pages with
// an allocation bit map, pages found again through hash tables, every part guarded by locks that cost nothing when the
// heap belongs to one thread. The class names are the words of the library's own error messages.
#pragma once
#include "xl.h"
#include "layout_checks.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	dword __stdcall GetCurrentThreadId();
}

// @symbol ??3@YAXPAX@Z 0x321379
// @symbol ??3@YAXPAX0@Z 0x175f40
void __cdecl operator delete(void *);
inline void *__cdecl operator new(unsigned int, void *address) { return address; }
void __cdecl operator delete(void *, void *);

// ---- atomic helpers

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

// ---- base classes without data

void __cdecl report_failure_32ae60(const char *message, bool print);

struct c_sizes
{
	static bool __cdecl get_shift_32edd0(long size, long *shift);
	static bool __cdecl is_power_of_two_32ee00(long size);
};
CHECK_SIZE(c_sizes, 0x1);

// counts its objects; the first one fills in the limits of the system
extern long g_480fbc;                // environments alive
extern long g_480fc0;                // allocation granularity
extern short g_480fc4;               // processors
extern long g_480fc8;                // memory of the machine
extern long g_480fcc;                // page size

struct c_environment
{
	c_environment();
	~c_environment();
	static long get_page_size() { return g_480fcc; }
};
CHECK_SIZE(c_environment, 0x1);
// @symbol ??0c_environment@@QAE@XZ 0x32ee20
// @symbol ??1c_environment@@QAE@XZ 0x32ee60

// ---- locks

struct c_spinlock : c_environment       // 0x14 bytes
{
	long maximum_spins;             // 0x0
	long maximum_waiting;           // 0x4
	void *semaphore;                // 0x8
	volatile long active;           // 0xc
	volatile long waiting;          // 0x10

	c_spinlock(long maximum_spins = 0x1000, long maximum_waiting = 0x100);
	~c_spinlock();

	bool create_semaphore_32aec0();
	bool wait_32af40(long timeout);
	void wake_all_32aff0();

	__forceinline bool try_claim() { return atomic_compare_exchange(&active, 1, 0) == 0 ? true : false; }
	__forceinline bool claim(long timeout = -1)
	{
		if (!try_claim())
			return wait_32af40(timeout);
		return true;
	}
	__forceinline void release()
	{
		atomic_exchange(&active, 0);
		if (waiting > 0)
			wake_all_32aff0();
	}
};
CHECK_SIZE(c_spinlock, 0x14);
// @symbol ??0c_spinlock@@QAE@JJ@Z 0x32ae90
// @symbol ??1c_spinlock@@QAE@XZ 0x32b070

// many readers or one writer
struct c_sharelock : c_environment      // 0x20 bytes
{
	long maximum_spins;             // 0x0
	long maximum_shared;            // 0x4
	volatile long exclusive;        // 0x8: writers that hold or want the lock
	volatile long total;            // 0xc: everybody that holds or wants the lock
	void *shared_semaphore;         // 0x10
	volatile long shared_waiting;   // 0x14
	void *exclusive_semaphore;      // 0x18
	volatile long exclusive_waiting; // 0x1c

	c_sharelock(long maximum_spins = 0x1000, long maximum_shared = 0x100);
	~c_sharelock();

	bool create_semaphore_32ff50(void **semaphore);
	void wake_all_32ffd0();
	bool wait_exclusive_330160(long timeout);
	bool wait_shared_330260(long timeout);
	bool sleep(volatile long *waiting, void **semaphore, long timeout);

	bool upgrade(long timeout = -1)
	{
		atomic_increment(&exclusive);
		if (total != 1)
			return wait_exclusive_330160(timeout);
		return true;
	}
	bool claim_exclusive(long timeout = -1)
	{
		atomic_increment(&total);
		atomic_increment(&exclusive);
		if (total != 1)
			return wait_exclusive_330160(timeout);
		return true;
	}
	bool claim_shared(long timeout = -1)
	{
		atomic_increment(&total);
		if (exclusive > 0 || total > maximum_shared)
			return wait_shared_330260(timeout);
		return true;
	}
	void release_exclusive()
	{
		atomic_decrement(&exclusive);
		atomic_decrement(&total);
		if (exclusive_waiting > 0 || shared_waiting > 0)
			wake_all_32ffd0();
	}
	void release_shared()
	{
		atomic_decrement(&total);
		if (exclusive_waiting > 0 || shared_waiting > 0)
			wake_all_32ffd0();
	}
};
CHECK_SIZE(c_sharelock, 0x20);
// @symbol ??0c_sharelock@@QAE@JJ@Z 0x32fea0
// @symbol ??1c_sharelock@@QAE@XZ 0x3300d0

// the lock of a whole heap: the thread that owns it passes all other locks without claiming them
struct c_thread_safe                    // 0x24 bytes
{
	long claimed_by;                // 0x0
	long engaged_by;                // 0x4
	long recursion;                 // 0x8
	c_spinlock lock;                // 0xc
	bool active;                    // 0x20

	c_thread_safe(bool active);
	~c_thread_safe();

	bool claim_global_32ec50();
	void engage_global_32ecb0();
	bool release_global_32ece0(bool force);

	bool must_lock() { return active && GetCurrentThreadId() != engaged_by; }
};
CHECK_SIZE(c_thread_safe, 0x24);
// @symbol ??0c_thread_safe@@QAE@_N@Z 0x32ec10
// @symbol ??1c_thread_safe@@QAE@XZ 0x32ed60

// ---- where memory comes from

struct c_area_source
{
	c_area_source();
	virtual void delete_area_329d30(void *address, long size, bool commit);
	virtual long get_page_size_329d60();
	virtual void *new_area_329d80(long alignment_mask, long size, bool commit);
	virtual ~c_area_source();
};
CHECK_SIZE(c_area_source, 0x4);
// @symbol ??0c_area_source@@QAE@XZ 0x329d20
// @symbol ??1c_area_source@@UAE@XZ 0x329e10
// @symbol ??_Gc_area_source@@UAEPAXI@Z 0x329e20
// @symbol ??_7c_area_source@@6B@ 0x41661c

// ---- processor cache lines

extern bool g_462cc0;                // the processor has prefetch instructions

inline void prefetch(void *address, long size)
{
	if (g_462cc0)
	{
		for (; size > 0; size -= 0x20)
		{
			__asm
			{
				mov eax, address
				prefetcht0 [eax]
			}
			address = (byte *)address + 0x20;
		}
	}
}

inline void prefetch_once(void *address, long size)
{
	if (g_462cc0)
	{
		for (; size > 0; size -= 0x20)
		{
			__asm
			{
				mov eax, address
				prefetchnta [eax]
			}
			address = (byte *)address + 0x20;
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
	void remove_32ee80(c_list *list);
	void insert_32eed0(c_list *list);
	void insert_before_32ef00(c_list *list, c_list *link);
	void insert_after_32ef50(c_list *list, c_list *link);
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

#define k_no_parent ((c_cache *)-1)

struct s_allocation                     // where an address stands: 0x28 bytes
{
	void *address;                  // 0x0
	c_cache *cache;                 // 0x4
	bool exact;                     // 0x8: the address is the start of an allocation
	c_page *page;                   // 0xc
	dword allocated_mask;           // 0x10
	dword divided_mask;             // 0x14: set when the allocation is a page of a smaller cache
	dword *vector;                  // 0x18
	long index;                     // 0x1c
	long word;                      // 0x20
	long shift;                     // 0x24
};
CHECK_SIZE(s_allocation, 0x28);

struct c_bucket_link { c_list bucket_link; };
CHECK_SIZE(c_bucket_link, 0x8);
struct c_new_page_link : c_bucket_link { c_list new_page_link; };
CHECK_SIZE(c_new_page_link, 0x10);
struct c_find_link : c_new_page_link
{
	c_list private_link;            // 0x10
	c_find_link();
	~c_find_link();
};
CHECK_SIZE(c_find_link, 0x18);
// @symbol ??1c_bucket_link@@QAE@XZ 0x32efb0
// @symbol ??1c_new_page_link@@QAE@XZ 0x32efc0
// @symbol ??0c_find_link@@QAE@XZ 0x32f010
// @symbol ??1c_find_link@@QAE@XZ 0x32f070

struct c_public_find_link : c_find_link { c_list public_link; };
CHECK_SIZE(c_public_find_link, 0x20);

struct c_page : c_public_find_link      // 0x3c bytes and the bit map
{
	byte *address;                  // 0x20
	long size;                      // 0x24
	long version;                   // 0x28
	short allocated;                // 0x2c
	short available;                // 0x2e
	short first_free;               // 0x30
	c_cache *cache;                 // 0x34
	c_cache *parent;                // 0x38: of its cache, k_no_parent for a page with an area of its own
	dword vector[1];                // 0x3c: two bits for each allocation

	c_page(void *address, c_cache *cache, long size, c_cache *parent, long version);
	~c_page();

	long get_size_32f160();
	bool delete_allocation_32f180(s_allocation *allocation);
	void delete_all_32f210();
	c_page *next() { return (c_page *)bucket_link.first; }
	c_page *previous() { return (c_page *)bucket_link.last; }
	c_page *find_page_32f2c0(void *address, s_allocation *allocation, c_find *find, bool recursive);
	bool multiple_new_32f3b0(long *actual, void **addresses, long requested);
	void *new_allocation_32f500(bool divided);
	bool walk_32f5d0(s_allocation *allocation, c_find *find);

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
	static c_page *from_private_link(c_list *link) { return from_link(link, 0x10); }
	static c_page *from_public_link(c_list *link) { return from_link(link, 0x18); }
};
CHECK_SIZE(c_page, 0x40);
// @symbol ??1c_page@@QAE@XZ 0x32f6e0
// @symbol ??0c_page@@QAE@PAXPAUc_cache@@J1J@Z 0x32f0d0

// ---- buckets and caches

struct c_connections : c_environment, c_sizes // 0x18 bytes
{
	bool active;                    // 0x1
	c_heap *heap;                   // 0x4
	c_new_pages *new_pages;         // 0x8
	c_cache *parent;                // 0xc
	c_find *private_find;           // 0x10
	c_find *public_find;            // 0x14

	c_connections();
	~c_connections();
	c_cache *get_parent() { return parent; }
	void delete_from_find_32f760(c_page *page);
	void insert_in_find_32f790(c_page *page);
	void connect_32f7c0(c_heap *heap, c_new_pages *new_pages, c_cache *parent, c_find *private_find, c_find *public_find);
};
CHECK_SIZE(c_connections, 0x18);
// @symbol ??0c_connections@@QAE@XZ 0x32f740
// @symbol ??1c_connections@@QAE@XZ 0x32f820

struct c_bucket : c_connections         // 0x58 bytes
{
	typedef void *(c_bucket::*address_function)(byte *address, long index);
	typedef long (c_bucket::*index_function)(long offset, bool *exact);

	long unknown_18;
	long allocation_size;           // 0x1c
	long chunk_size;                // 0x20
	long page_size;                 // 0x24
	long active_pages;              // 0x28
	c_list pages;                   // 0x2c: sorted by address
	byte *first_page_end;           // 0x34
	long allocation_shift;          // 0x38
	long chunk_shift;               // 0x3c
	address_function get_address;   // 0x40
	index_function get_index;       // 0x48
	short allocations;              // 0x50: in a page
	short chunk_allocations;        // 0x52
	short vector_size;              // 0x54
	short size_key;                 // 0x56

	c_bucket(long allocation_size, long chunk_size, long page_size);
	c_page *first_page() { return (c_page *)pages.first; }
	c_page *last_page() { return (c_page *)pages.last; }
	~c_bucket();

	void use_chunks();
	void *address_of(byte *base, long index) { return (this->*get_address)(base, index); }
	long index_of(long offset, bool *exact) { return (this->*get_index)(offset, exact); }
	void *get_address_shift_32f840(byte *address, long index);
	void *get_address_multiply_32f850(byte *address, long index);
	void *get_chunk_address_shift_32f860(byte *address, long index);
	void *get_chunk_address_multiply_32f890(byte *address, long index);
	long get_index_shift_32f8c0(long offset, bool *exact);
	long get_index_divide_32f8e0(long offset, bool *exact);
	long get_chunk_index_shift_32f900(long offset, bool *exact);
	long get_chunk_index_divide_32f950(long offset, bool *exact);

	bool delete_allocation_32f9a0(void *address, c_page *page, long version);
	void remove_page_32f9f0(c_page *page);
	void insert_page_32fa40(c_page *page);
	bool multiple_delete_32fab0(struct s_deleted *deleted, long *actual, long count);
	bool multiple_new_32fb30(long *actual, void **addresses, long requested);
	void *new_allocation_32fbd0(bool divided, long size);
	void release_space_32fc30(long maximum_pages);
	void update_32fc70(c_heap *heap, c_new_pages *new_pages, c_cache *parent, c_find *private_find, c_find *public_find);
};
CHECK_SIZE(c_bucket, 0x58);
// @symbol ??0c_bucket@@QAE@JJJ@Z 0x32fd20
// @symbol ??1c_bucket@@QAE@XZ 0x32fcd0

struct s_deleted { void *address; c_page *page; long version; };
CHECK_SIZE(s_deleted, 0xc);

struct c_cache : c_bucket               // 0x88 bytes
{
	bool cache_active;              // 0x58
	bool recycle;                   // 0x59: freed allocations are handed out again without going to their page
	short cache_size;               // 0x5a
	short fill;                     // 0x5c: how many are taken from the bucket at once
	short children;                 // 0x5e
	s_deleted *deleted;             // 0x60
	void **ready;                   // 0x64
	c_thread_safe *thread_safe;     // 0x68
	long deleted_count;             // 0x6c
	long ready_count;               // 0x70
	c_spinlock spinlock;            // 0x74

	c_cache(long allocation_size, long cache_size, long chunk_size, long page_size, bool recycle, c_thread_safe *thread_safe);
	~c_cache();

	__forceinline void claim() { if (thread_safe->must_lock()) spinlock.claim(); }
	__forceinline void release() { if (thread_safe->must_lock()) spinlock.release(); }
	void grow_fill()
	{
		if (fill < cache_size)
		{
			fill *= 2;
			if (fill > cache_size)
				fill = cache_size;
		}
	}
	void create_tables_32e0f0();
	void *create_data_page_32e160();
	bool delete_allocation_32e1f0(void *address, c_page *page, long version);
	void delete_all_32e300();
	c_page *find_child_page_32e320(void *address, c_find *find);
	c_page *find_parent_page_32e340(void *address, c_find *find);
	bool multiple_new_32e360(long *actual, void **addresses, long requested);
	void *new_allocation_32e500();
	void *new_allocation_32e630(bool divided, long size);
	void release_space_32e6d0(long maximum_pages);
	bool search_32e760(void *address);
	bool truncate_32e840();
	bool walk(s_allocation *allocation, c_find *find);
	void update_32ea10(c_heap *heap, c_new_pages *new_pages, c_cache *parent, c_find *private_find, c_find *public_find);
	bool delete_data_page_32eaa0(void *address);
};
CHECK_SIZE(c_cache, 0x88);
// @symbol ??0c_cache@@QAE@JJJJ_NPAUc_thread_safe@@@Z 0x32e020
// @symbol ??1c_cache@@QAE@XZ 0x32ea30
// @symbol ??_Gc_cache@@QAEPAXI@Z 0x32a810

// ---- all pages of a heap

struct c_new_pages : c_environment, c_sizes // 0x50 bytes
{
	struct s_group                  // the page headers with bit maps of one size
	{
		long allocations;       // 0x0
		c_list external;        // 0x4: pages with memory of their own
		c_list free;            // 0xc
		c_list internal;        // 0x14: pages inside pages of a larger cache
		long vector_size;       // 0x1c
	};

	long special_used;              // 0x4
	long group_count;               // 0x8
	long maximum_blocks;            // 0xc
	long page_size;                 // 0x10
	long root_size;                 // 0x14
	long table_size;                // 0x18: 0 as long as the block table stands in the root page
	long block_count;               // 0x1c
	long version;                   // 0x20
	byte *special_block;            // 0x24
	s_group *groups;                // 0x28
	void **blocks;                  // 0x2c
	c_area_source *source;          // 0x30
	c_cache *top_cache;             // 0x34
	c_thread_safe *thread_safe;     // 0x38
	c_spinlock spinlock;            // 0x3c

	c_new_pages(const long *sizes, c_area_source *source, long count, c_thread_safe *thread_safe);
	~c_new_pages();

	__forceinline void claim() { if (thread_safe->must_lock()) spinlock.claim(); }
	__forceinline void release() { if (thread_safe->must_lock()) spinlock.release(); }
	void *new_area(long mask, long size, bool commit);
	void delete_page_32b2c0(c_page *page);
	short find_group_32b400(short allocations);
	void resize_blocks_32b430();
	c_page *create_page_32b4c0(c_cache *cache, long size);
	void delete_all_32b850(bool recycle);
	void *new_special_32ba90(long size);
	bool walk_32bbb0(s_allocation *allocation, c_find *find);
};
CHECK_SIZE(c_new_pages, 0x50);
inline bool c_cache::walk(s_allocation *allocation, c_find *find) { return new_pages->walk_32bbb0(allocation, find); }
// @symbol ??0c_new_pages@@QAE@PBJPAUc_area_source@@JPAUc_thread_safe@@@Z 0x32b0e0
// @symbol ??1c_new_pages@@QAE@XZ 0x32bd20
// @symbol ??_Gc_new_pages@@QAEPAXI@Z 0x32a7d0

// ---- finding the page of an address

struct c_find : c_environment, c_sizes  // 0x7c bytes
{
	struct s_lookaside { dword address; c_page *page; };

	long hash_size;                 // 0x4
	long hash_mask;                 // 0x8
	long hash_shift;                // 0xc
	bool shared;                    // 0x10: the table of all heaps, pages hang in it by their public link
	bool can_grow;                  // 0x11
	long lookaside_size;            // 0x14
	dword single_mask;              // 0x18
	dword page_mask;                // 0x1c
	long lookaside_use;             // 0x20
	long lookaside_mask;            // 0x24
	long lookaside_shift;           // 0x28
	long lookaside_threshold;       // 0x2c
	c_list *hash;                   // 0x30
	s_lookaside *lookaside;         // 0x34
	c_area_source *source;          // 0x38
	c_thread_safe *thread_safe;     // 0x3c
	long unknown_40;
	c_sharelock sharelock;          // 0x44
	c_spinlock spinlock;            // 0x64
	long page_count;                // 0x78

	c_find(long hash_size, long lookaside_size, long threshold, bool shared, bool can_grow, c_area_source *source, c_thread_safe *thread_safe);
	~c_find();

	__forceinline void claim_exclusive() { if (thread_safe->must_lock()) sharelock.claim_exclusive(); }
	__forceinline void claim_shared() { if (thread_safe->must_lock()) sharelock.claim_shared(); }
	__forceinline void upgrade() { if (thread_safe->must_lock()) sharelock.upgrade(); }
	__forceinline void release_exclusive() { if (thread_safe->must_lock()) sharelock.release_exclusive(); }
	__forceinline void release_shared() { if (thread_safe->must_lock()) sharelock.release_shared(); }
	void clear_lookaside() { lookaside_use = 0; }

	c_list *get_list(void *address) { return &hash[((dword)address * 0xb0b38edb >> hash_shift) & hash_mask]; }
	s_lookaside *get_lookaside(dword address) { return &lookaside[(address * 0xb0b38edb >> lookaside_shift) & lookaside_mask]; }
	bool find_lookaside(void *address, c_page **page);
	void delete_page_32cff0(c_page *page);
	bool known_32d140(void *address, c_cache *top_cache);
	void insert_lookaside_32d1f0(void *address, c_page *page, long version);
	void update_masks_32d300(dword single_mask, dword page_mask);
	bool walk_32d3f0(bool *active, void **address, c_cache *top_cache, long *size);
	bool delete_allocation_32d6a0(void *address, c_cache *cache);
	bool find_details_32d870(void *address, s_allocation *allocation, c_cache *top_cache, long *size);
	c_page *find_page_32d9c0(void *address, c_cache *parent);
	void grow_32da70();
	void insert_page_32deb0(c_page *page);
};
CHECK_SIZE(c_find, 0x7c);
// @symbol ??0c_find@@QAE@JJJ_N0PAUc_area_source@@PAUc_thread_safe@@@Z 0x32cdf0
// @symbol ??1c_find@@QAE@XZ 0x32d600
// @symbol ??_Gc_find@@QAEPAXI@Z 0x32a7f0

// ---- the heap

struct c_heap : c_environment, c_sizes  // 0x58 bytes
{
	bool active;                    // 0x1
	long maximum_free_pages;        // 0x4
	dword smallest_mask;            // 0x8
	long cache_count;               // 0xc
	long minimum_size;              // 0x10
	long large_size;                // 0x14: the first size of the second table
	long maximum_size;              // 0x18: the largest size that has a cache
	long small_table_size;          // 0x1c
	long large_table_size;          // 0x20
	long small_shift;               // 0x24
	long large_shift;               // 0x28
	c_cache **small_table;          // 0x2c: caches by size
	c_cache **large_table;          // 0x30
	c_cache **caches;               // 0x34
	c_cache *external_cache;        // 0x38
	c_new_pages *new_pages;         // 0x3c
	long unknown_40;
	c_find *private_find;           // 0x44
	c_find *public_find;            // 0x48
	c_area_source *source;          // 0x4c
	c_cache *top_cache;             // 0x50
	c_thread_safe *thread_safe;     // 0x54

	c_heap(c_cache **small_caches, c_cache **large_caches, long maximum_free_space, c_new_pages *new_pages, c_find *private_find,
		c_find *public_find, c_area_source *source, long small_count, long large_count, long small_stride, long large_stride, c_thread_safe *thread_safe);
	~c_heap();

	bool find_details_32be10(void *address, s_allocation *allocation, long *size);
	c_cache *find_cache_32be80(long size);
	bool known_32beb0(void *address);
	void lock_all_32bf00();
	bool multiple_delete_32c020(long count, void **addresses, long size);
	void *new_allocation_32c110(long size, long *actual, bool zero);
	bool truncate_32c180(long maximum_free_space);
	void unlock_all_32c1e0(bool partial);
	bool verify_32c300(void *address, long *size);
	bool walk_32c380(bool *active, void **address, long *size);
	bool delete_allocation_32ca20(void *address, long size);
	void delete_all_32cab0(bool recycle);
	bool multiple_new_32cb20(long *actual, void **addresses, long requested, long size, long *space, bool zero);
	void *resize_32cc40(void *address, long new_size, long move, long *space, bool keep, bool zero);
	void *new_special(long size) { return new_pages->new_special_32ba90(size); }
};
CHECK_SIZE(c_heap, 0x58);
// @symbol ??0c_heap@@QAE@PAPAUc_cache@@0JPAUc_new_pages@@PAUc_find@@2PAUc_area_source@@JJJJPAUc_thread_safe@@@Z 0x32c490
// @symbol ??1c_heap@@QAE@XZ 0x32c3e0
// @symbol ??_Gc_heap@@QAEPAXI@Z 0x32a7b0
// @symbol ??_Gc_thread_safe@@QAEPAXI@Z 0x32a830
