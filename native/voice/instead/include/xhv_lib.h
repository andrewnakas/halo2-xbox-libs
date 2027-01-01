//== in front
// A port sets this while it calls a function in place of the kernel that a timer or a device has asked for.
extern "C" unsigned long g_in_deferred_call;
//== in_deferred_call
	return g_in_deferred_call;
//== exchange
	__sync_synchronize();                    // the next line alone would let earlier writes pass it on some processors
	return __sync_lock_test_and_set(target, value);
//== #define XHV_HEAP
// In front of the elements of an array the compiler keeps their number. Where an element has numbers of 64 bits, today's compilers take 8 bytes for that,
// the old one always 4. With these operators the memory is as long as in the original, and the elements lie in the same places.
// throw() is there for the reason that include/xhv_lib.h gives.
#define k_more_in_front(tag) (sizeof(void *) == 4 && (tag) == k_tag_queued_packet ? 4 : 0)
#define XHV_HEAP(tag) \
	static void *operator new(size_t size) throw() { return voice_engine_allocate(size, tag); } \
	static void *operator new[](size_t size) throw() \
	{ \
		byte *memory = (byte *)voice_engine_allocate(size - k_more_in_front(tag), tag); \
		return memory != 0 ? memory - k_more_in_front(tag) : 0; \
	} \
	static void operator delete(void *p) { voice_engine_free(p, tag); } \
	static void operator delete[](void *p) { voice_engine_free((byte *)p + k_more_in_front(tag), tag); }
