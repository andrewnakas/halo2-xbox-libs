//== in struct c_sizes
	// Four records have two base classes without data. For the old compiler these take a byte each, for those of today nothing, so that the members would
	// begin in another place. With this one here they do not.
	char takes_a_byte;
//== atomic_add
	return __sync_fetch_and_add(address, value);
//== atomic_increment
	return __sync_add_and_fetch(address, 1);
//== atomic_decrement
	return __sync_sub_and_fetch(address, 1);
//== atomic_exchange
	__sync_synchronize();                    // the next line alone would let earlier writes pass it on some processors
	return __sync_lock_test_and_set(address, value);
//== atomic_compare_exchange
	return __sync_val_compare_and_swap(address, expected, value);
//== #define LOAD_CACHE_LINES
// Loads each cache line of `size` bytes of memory; what `load` says of the way is left to the compiler.
#define LOAD_CACHE_LINES(address, size, load) \
	if (g_heap_use_prefetch) \
		for (; size > 0; size -= k_cache_line, address = (byte *)address + k_cache_line) \
			__builtin_prefetch(address);
//== #define LINK_OFFSET
// The offset comes from the compiler, and no address is put into 32 bits for it.
#define LINK_OFFSET(link) ((long)__builtin_offsetof(c_page, link))
