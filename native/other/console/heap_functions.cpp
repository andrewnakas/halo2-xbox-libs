// The methods of the heap that the test can call. A method of today's compilers for x86 with 32 bits is a function whose first argument is the object, so
// its symbol is all that is wanted here.
#include "console.h"

#define EACH_METHOD(X) \
	X(source_make, "_ZN13c_area_sourceC1Ev") \
	X(heap_make, "_ZN11c_front_endC1EPK19s_cache_descriptionS2_llllPKlP13c_area_sourcebbllb") \
	X(heap_end, "_ZN11c_front_endD1Ev") \
	X(new_allocation, "_ZN11c_front_end14new_allocationElPlb") \
	X(delete_allocation, "_ZN11c_front_end17delete_allocationEPvl") \
	X(resize, "_ZN11c_front_end6resizeEPvllPlbb") \
	X(multiple_new, "_ZN11c_front_end12multiple_newEPlPPvllS0_b") \
	X(multiple_delete, "_ZN11c_front_end15multiple_deleteElPPvl") \
	X(new_permanent, "_ZN11c_front_end13new_permanentEl") \
	X(get_allocation_size, "_ZN11c_front_end19get_allocation_sizeEPvPl") \
	X(is_allocated, "_ZN11c_front_end12is_allocatedEPvPl") \
	X(contains, "_ZN11c_front_end8containsEPv") \
	X(next_allocation, "_ZN11c_front_end15next_allocationEPbPPvPl") \
	X(delete_all, "_ZN11c_front_end10delete_allEb") \
	X(trim, "_ZN11c_front_end4trimEl") \
	X(lock_all, "_ZN11c_front_end8lock_allEv") \
	X(unlock_all, "_ZN11c_front_end10unlock_allEv") \
	X(source_end, "_ZN13c_area_sourceD1Ev") \
	X(sharelock_make, "_ZN11c_sharelockC1Ell") \
	X(sharelock_end, "_ZN11c_sharelockD1Ev") \
	X(sharelock_wake, "_ZN11c_sharelock4wakeEv") \
	X(sharelock_wait_shared, "_ZN11c_sharelock11wait_sharedEl") \
	X(sharelock_wait_exclusive, "_ZN11c_sharelock14wait_exclusiveEl") \
	X(spinlock_make, "_ZN10c_spinlockC1Ell") \
	X(spinlock_end, "_ZN10c_spinlockD1Ev") \
	X(spinlock_wait, "_ZN10c_spinlock4waitEl") \
	X(spinlock_wake, "_ZN10c_spinlock4wakeEv")

#define DECLARE(name, symbol) void method_##name() __asm__(symbol);
extern "C" { EACH_METHOD(DECLARE) }

#define ENTRY(name, symbol) FUNCTION_CALLED(#name, method_##name),
static const s_function k_functions[] = { EACH_METHOD(ENTRY) };
KNOWN_FUNCTIONS(k_functions)
