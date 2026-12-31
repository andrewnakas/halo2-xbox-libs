// What the C library asks of its other half, for a program that is built without that: `crt`, with its files and threads (native/build.py). So a stream is always
// a text in memory here, and everything that belongs to a file or to a lock does nothing.
//
// These functions lie in an archive of their own, which comes last for the linker: it takes from there only what no other library of the program has.
#include "crt_files.h"

extern "C"
{
	// The errno of this library is not that of the host: the host's mathematics, which the C versions call, sets its own at other occasions.
	int *_errno()
	{
		static int number;
		return &number;
	}

	// Streams with files
	FILE _iob[k_standard_streams];
	s_file_handle *g_file_handles[1];
	int g_stream_changes;
	int _flush(FILE *) { return EOF; }
	int _isatty(int) { return 0; }
	int _read(int, void *, unsigned int) { return -1; }
	int _write(int, const void *, unsigned int) { return -1; }
	long _lseek(int, long, int) { return -1; }

	// Their locks
	void lock_stream(FILE *) { }
	void unlock_stream(FILE *) { }
	void lock_stream_number(int, void *) { }
	void unlock_stream_number(int, void *) { }
}

// Is called for a floating point number that is printed or read before install_float_conversions was.
void float_not_loaded() { abort(); }
