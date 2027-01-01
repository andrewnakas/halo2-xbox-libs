//== line: 	k_critical_section_size = 0x1c, // in bytes; the kernel knows what is in it
	// The event has two links and the owner is a thread pointer.
	k_critical_section_size = 16 + 3 * sizeof(void *),
