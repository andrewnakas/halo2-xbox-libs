//== in front
// The C version, in_c/xnet/settings_disk.c. It has a name of its own here, because this source has a function with that name, too.
extern "C" unsigned int sum_dwords_in_c(const void *data, unsigned int byte_count) LINKED_AS(sum_dwords);
//== sum_dwords, all of it
	return sum_dwords_in_c(data, byte_count);
