//== in struct s_heap_block
	// A block is one unit, and that has to be a power of two. With addresses of 64 bits 8 bytes are missing to 32; with 32 this is empty.
	char filler[2 * sizeof(void *) - 8];
//== in struct s_heap_direct
	// The same for the memory behind this record: it begins at a multiple of 16.
	char filler[2 * sizeof(void *) - 8];
