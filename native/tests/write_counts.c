// For native/tests/reached.py: a program that counts how often each piece of it runs writes the counts when it ends, also where it ends at once, as those of
// native/system do.
// The build that supplies record layouts has no profiling runtime.
#ifdef k_write_counts
int __llvm_profile_write_file(void);
void __real__exit(int status);

// The runtime of clang would read the head of the program here, which is not in memory where the variables have the addresses of the original.
int __wrap___llvm_write_binary_ids(void *writer)
{
	(void)writer;
	return 0;
}

void __wrap__exit(int status)
{
	__llvm_profile_write_file();
	__real__exit(status);
}
#endif
