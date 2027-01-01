//== line: 				free(lock);
				free(lock);
				_unlock(k_lock_new_locks);         // in the original the `return` below leads through the block behind __finally; here it does not, see port.h
