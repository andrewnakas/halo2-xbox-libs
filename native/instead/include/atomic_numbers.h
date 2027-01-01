//== increment
	return __sync_add_and_fetch(number, 1);
//== decrement
	return __sync_sub_and_fetch(number, 1);
//== set_if_empty
	return __sync_val_compare_and_swap(place, (void *)0, value);
