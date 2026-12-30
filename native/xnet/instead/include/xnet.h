//== compare_exchange, all of it
	return __sync_val_compare_and_swap(destination, comparand, value);
//== acquire_signature, all of it
	return __sync_val_compare_and_swap(signature, k_signature_free, k_signature_in_use);
//== #define OFFSET_OF
#define OFFSET_OF(type, member) ((dword)__builtin_offsetof(type, member))
