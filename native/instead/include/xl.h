//== try_lock
	// Atomic on a processor with several cores, too.
	return __sync_val_compare_and_swap(lock, 0, 1);
