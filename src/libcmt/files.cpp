// Files by their file handles: opening, closing, reading, writing, the position and the length. Begin with _sopen, _read and _write.
// crt_files.h says what a text file is.
// @flags /O1
#include "crt_files.h"
#include <sys/stat.h>

#pragma intrinsic(memset)

extern "C"
{
	extern int g_default_file_mode;     // _O_BINARY makes files binary by default. Otherwise they default to text.
	extern int g_withheld_permissions;  // _S_.., what a new file may not get

	// the base library has these handles as pointers, the C library as numbers of the same length
	intptr_t __stdcall CreateFileA(const char *path, unsigned long access, unsigned long share, void *security,
		unsigned long disposition, unsigned long flags, void *model);
	int __stdcall CloseHandle(intptr_t);
	int __stdcall ReadFile(intptr_t file, void *buffer, unsigned long size, unsigned long *read, void *overlapped);
	int __stdcall WriteFile(intptr_t file, const void *buffer, unsigned long size, unsigned long *written, void *overlapped);
	unsigned long __stdcall SetFilePointer(intptr_t file, long distance, long *distance_high, unsigned long method);
	int __stdcall SetEndOfFile(intptr_t file);
	int __stdcall FlushFileBuffers(intptr_t file);
}

enum                              // for CreateFileA; the rest is in win32_values.h
{
	k_delete_access = 0x10000,      // DELETE
	FILE_ATTRIBUTE_READONLY = 1,
	FILE_ATTRIBUTE_TEMPORARY = 0x100
};

enum
{
	k_text_chunk = 1024,            // this many bytes of a text are written at once, or one more: a CR LF is not divided
	k_text_slack = 4                // room for that one
};

// The whole body of a function that does its work under the lock of the file: locks the file, makes the call and unlocks it. Returns the
// result of the call, or -1 (errno EBADF) if the file is not open, or was closed while this thread waited for the lock. As in the original
// it goes on without a lock if none can be made. A macro, because a function with __try cannot be inline.
#define DO_LOCKED(file, call) \
	int result; \
	if (IS_OPEN(file)) \
	{ \
		_lock_fhandle(file); \
		__try \
		{ \
			if (FILE_HANDLE(file)->flags & _file_open) \
				result = call; \
			else \
			{ \
				*_errno() = EBADF; \
				*__doserrno() = 0; \
				result = -1; \
			} \
		} \
		__finally \
		{ \
			_unlock_fhandle(file); \
		} \
		return result; \
	} \
	*_errno() = EBADF; \
	*__doserrno() = 0; \
	return -1

// ---- opening and closing

// Cuts k_text_end off if it is the last character of a text file, so that something can be appended, and goes to the start of the file.
// Returns false on failure; but if the last character cannot be read it stays, and that is no failure. _read_lk returns 0 for k_text_end, as
// at the end of a file, but the character is in `last` then. An empty file has no last character: that gives ERROR_NEGATIVE_SEEK, which is no
// failure here.
__forceinline bool cut_text_end(int file)
{
	long position;
	char last;
	if ((position = _lseek_lk(file, -1, SEEK_END)) == -1)
	{
		if (*__doserrno() != ERROR_NEGATIVE_SEEK)
			return false;
	}
	else
	{
		last = 0;
		if (_read_lk(file, &last, 1) == 0 && last == k_text_end)
		{
			if (_chsize_lk(file, position) == -1)
				return false;
		}
		if (_lseek_lk(file, 0, SEEK_SET) == -1)
			return false;
	}
	return true;
}

// Opens a file. Returns its file handle, or -1 on failure. The caller sets *locked to 0 first. As soon as a file handle is taken,
// *locked becomes 1 and *result the file handle: the caller must unlock it then, on failure too.
// @retail 0x328354
static int __cdecl open_file(int *locked, int *result, const char *name, int flags, int sharing, int mode)
{
	unsigned long access, share, creation, attributes;
	intptr_t handle;
	int file;
	unsigned char handle_flags = 0;
	if (!(flags & _O_BINARY))
	{
		bool text = (flags & _O_TEXT) || g_default_file_mode != _O_BINARY;
		if (text)
			handle_flags = _file_text;
	}
	// for CreateFileA: what the program wants to do with the file
	switch (flags & (_O_WRONLY | _O_RDWR))
	{
	case _O_RDONLY:
		access = GENERIC_READ;
		break;
	case _O_WRONLY:
		access = GENERIC_WRITE;
		break;
	case _O_RDWR:
		access = GENERIC_READ | GENERIC_WRITE;
		break;
	default:
		*_errno() = EINVAL;
		*__doserrno() = 0;
		return -1;
	}
	// ... what others may do with it meanwhile
	switch (sharing)
	{
	case _SH_DENYRW:
		share = 0;
		break;
	case _SH_DENYWR:
		share = FILE_SHARE_READ;
		break;
	case _SH_DENYRD:
		share = FILE_SHARE_WRITE;
		break;
	case _SH_DENYNO:
		share = FILE_SHARE_READ | FILE_SHARE_WRITE;
		break;
	default:
		*_errno() = EINVAL;
		*__doserrno() = 0;
		return -1;
	}
	// ... whether a file that is there is taken, emptied or refused, and whether a new one is made
	switch (flags & (_O_CREAT | _O_TRUNC | _O_EXCL))
	{
	case 0:
	case _O_EXCL:
		creation = OPEN_EXISTING;
		break;
	case _O_CREAT:
		creation = OPEN_ALWAYS;
		break;
	case _O_CREAT | _O_EXCL:
	case _O_CREAT | _O_TRUNC | _O_EXCL:
		creation = CREATE_NEW;
		break;
	case _O_TRUNC:
	case _O_TRUNC | _O_EXCL:
		creation = TRUNCATE_EXISTING;
		break;
	case _O_CREAT | _O_TRUNC:
		creation = CREATE_ALWAYS;
		break;
	default:                      // cannot happen: the eight cases above are all that these three flags can give
		*_errno() = EINVAL;
		*__doserrno() = 0;
		return -1;
	}
	// ... and how the system is to treat the file
	attributes = FILE_ATTRIBUTE_NORMAL;
	if (flags & _O_CREAT)
	{
		if (!(mode & ~g_withheld_permissions & _S_IWRITE))
			attributes = FILE_ATTRIBUTE_READONLY;
	}
	if (flags & _O_TEMPORARY)
	{
		access |= k_delete_access;
		attributes |= FILE_FLAG_DELETE_ON_CLOSE;
		share |= FILE_SHARE_DELETE;
	}
	if (flags & _O_SHORT_LIVED)
		attributes |= FILE_ATTRIBUTE_TEMPORARY;
	if (flags & _O_SEQUENTIAL)
		attributes |= FILE_FLAG_SEQUENTIAL_SCAN;
	else if (flags & _O_RANDOM)
		attributes |= FILE_FLAG_RANDOM_ACCESS;
	// take a file handle, and open the file
	if ((file = _alloc_osfhnd()) == -1)
	{
		*_errno() = EMFILE;
		*__doserrno() = 0;
		return -1;
	}
	*locked = 1;
	*result = file;
	if ((handle = CreateFileA(name, access, share, 0, creation, attributes, 0)) == -1)
	{
		unsigned long error = GetLastError();
		_dosmaperr(error);
		return -1;
	}
	_set_osfhnd(file, handle);
	handle_flags |= _file_open;             // the flags for the console and for files without a position are never set here, though tested below
	FILE_HANDLE(file)->flags = handle_flags;
	if (!(handle_flags & (_file_console | _file_no_position)) && (handle_flags & _file_text) && (flags & _O_RDWR)
		&& !cut_text_end(file))
	{
		_close_lk(file);
		return -1;
	}
	if (!(handle_flags & (_file_console | _file_no_position)) && (flags & _O_APPEND))
		FILE_HANDLE(file)->flags |= _file_append;
	return file;
}

// Opens a file. `flags` (_O_..) say how, `sharing` (_SH_..) what others may do with it meanwhile, and `mode` (_S_..) whether a new file
// may be written later. Returns its file handle, or -1 on failure.
// @retail 0x3285ea
extern "C" int __cdecl _sopen(const char *name, int flags, int sharing, int mode)
{
	int locked = 0;
	int file;
	int result;
	__try
	{
		result = open_file(&locked, &file, name, flags, sharing, mode);
	}
	__finally
	{
		if (locked)
			_unlock_fhandle(file);
	}
	return result;
}

// Closes a file that the caller has locked. Returns 0, or -1 on failure; the file handle is free either way. The file handles of stdout
// and stderr may stand for the same handle of the system: that is closed only with the second of them.
// @retail 0x325f32
extern "C" int __cdecl _close_lk(int file)
{
	unsigned long os_error;
	if (_get_osfhandle(file) == -1
		|| ((file == k_file_of_stdout || file == k_file_of_stderr) && _get_osfhandle(k_file_of_stdout) == _get_osfhandle(k_file_of_stderr))
		|| CloseHandle(_get_osfhandle(file)))
		os_error = 0;
	else
		os_error = GetLastError();
	_free_osfhnd(file);
	FILE_HANDLE(file)->flags = 0;
	if (os_error)
	{
		_dosmaperr(os_error);
		return -1;
	}
	return 0;
}

// Closes a file. Returns 0, or -1 on failure.
// @retail 0x325fb3
extern "C" int __cdecl _close(int file)
{
	int result;
	if (IS_OPEN(file))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & _file_open)
				result = _close_lk(file);
			else
			{
				*_errno() = EBADF;
				result = -1;
			}
		}
		__finally
		{
			_unlock_fhandle(file);
		}
		return result;
	}
	*_errno() = EBADF;
	*__doserrno() = 0;
	return -1;
}

// ---- reading and writing

// Notes why ReadFile has failed. Returns what the read has to return then: -1, or 0 if the other end of a pipe is closed, which is the end of
// the file.
__forceinline int read_failed()
{
	unsigned long error = GetLastError();
	if (error == ERROR_ACCESS_DENIED)
	{
		*_errno() = EBADF;
		*__doserrno() = error;
		return -1;
	}
	if (error == ERROR_BROKEN_PIPE)
		return 0;
	_dosmaperr(error);
	return -1;
}

// Decides about a CR that is the last character of what was read: it stays only if no LF follows. So this reads one character more, `next`.
// What is too much is kept in `peeked`, or the position of the file goes back by one. `to` is where the CR, or an LF in place of both, goes.
__forceinline void decide_last_cr(int file, void *buffer, char *&to, unsigned long &done, char &next)
{
	if ((!ReadFile(FILE_HANDLE(file)->os_handle, &next, 1, &done, 0) && GetLastError() != 0) || done == 0)
		*to++ = '\r';
	else if (FILE_HANDLE(file)->flags & (_file_console | _file_no_position))
	{
		if (next == '\n')
			*to++ = '\n';
		else
		{
			*to++ = '\r';
			FILE_HANDLE(file)->peeked = next;
		}
	}
	else if (to == (char *)buffer && next == '\n')
		*to++ = '\n';      // the buffer has nothing else, and 0 bytes would mean the end of the file
	else
	{
		// one back: the next read begins with that character. If it is LF, this CR is left out
		_lseek_lk(file, -1, SEEK_CUR);
		if (next != '\n')
			*to++ = '\r';
	}
}

// Turns CR LF into LF in the `size` bytes of a text that _read_lk has read into the buffer, and ends the text at k_text_end. Returns how many
// bytes are left. `done` is how many of them came from the file with this read; `next` is for decide_last_cr.
__forceinline int turn_line_ends(int file, void *buffer, int size, unsigned long &done, char &next)
{
	char *to, *from, *end;
	if (done != 0 && *(char *)buffer == '\n')
		FILE_HANDLE(file)->flags |= _file_begins_with_newline;
	else
		FILE_HANDLE(file)->flags &= ~_file_begins_with_newline;
	from = to = (char *)buffer;
	end = from + size;
	while (from < end)
	{
		if (*from == k_text_end)
		{
			if (!(FILE_HANDLE(file)->flags & _file_console))
				FILE_HANDLE(file)->flags |= _file_at_end;
			break;
		}
		else if (*from != '\r')
			*to++ = *from++;
		else if (from < end - 1)
		{
			if (from[1] == '\n')
			{
				from += 2;
				*to++ = '\n';
			}
			else
			{
				from++;
				*to++ = '\r';
			}
		}
		else
		{
			from++;
			decide_last_cr(file, buffer, to, done, next);
		}
	}
	return to - (char *)buffer;
}

// Reads up to `count` bytes from a file that the caller has locked. Returns the number of bytes in the buffer, 0 at the end of the file,
// or -1 on failure. In a text file CR LF becomes LF, and k_text_end counts as the end of the file: every later read returns 0 too, until
// the position is set. On the console it ends only this read.
// @retail 0x32750c
extern "C" int __cdecl _read_lk(int file, void *buffer, unsigned int count)
{
	int size = 0;
	unsigned long done;
	char next;                    // for decide_last_cr, and out here only for the compiler (docs/STEERED.md)
	char *to = (char *)buffer;
	if (count == 0 || (FILE_HANDLE(file)->flags & _file_at_end))
		return 0;
	// a character that the last read has taken too early comes first
	if ((FILE_HANDLE(file)->flags & (_file_console | _file_no_position)) && FILE_HANDLE(file)->peeked != k_nothing_peeked)
	{
		*to++ = FILE_HANDLE(file)->peeked;
		size++;
		count--;
		FILE_HANDLE(file)->peeked = k_nothing_peeked;
	}
	if (!ReadFile(FILE_HANDLE(file)->os_handle, to, count, &done, 0))
		return read_failed();
	size += done;
	if (FILE_HANDLE(file)->flags & _file_text)
		size = turn_line_ends(file, buffer, size, done, next);
	return size;
}

// Reads up to `count` bytes from a file. Returns the number of bytes in the buffer, 0 at the end of the file, or -1 on failure.
// @retail 0x3276e3
extern "C" int __cdecl _read(int file, void *buffer, unsigned int count)
{
	DO_LOCKED(file, _read_lk(file, buffer, count));
}

// Writes to a file that the caller has locked. In a text file each LF gets a CR in front. Returns how many of the `count` bytes were
// written, or -1 if it failed before any got through. If the system takes nothing and reports no error, the disk counts as full: -1,
// errno ENOSPC. The console may do so if the first byte is k_text_end: that gives 0. As in the original the number of bytes that comes
// back can be too small, or even -1 or less, when the writing of a text file breaks off in the middle, because CRs that have not
// reached the file are taken off too.
// @retail 0x326836
extern "C" int __cdecl _write_lk(int file, const void *buffer, unsigned int count)
{
	int total = 0;                 // bytes that reached the file
	int newlines = 0;              // CRs added
	unsigned long os_error;
	unsigned long written;
	const char *from;
	char *to;
	int size;
	char c;
	char text[k_text_chunk + k_text_slack];
	if (count == 0)
		return 0;
	if (FILE_HANDLE(file)->flags & _file_append)
		_lseeki64_lk(file, 0, SEEK_END);
	// a text file in pieces, with the CRs added; any other in one go
	if (FILE_HANDLE(file)->flags & _file_text)
	{
		from = (const char *)buffer;
		os_error = 0;
		// Stop at the first short or failed write, even if more text is waiting.
		while ((unsigned int)(from - (const char *)buffer) < count)
		{
			to = text;
			size = 0;
			while (size < k_text_chunk && (unsigned int)(from - (const char *)buffer) < count)
			{
				c = *from++;
				if (c == '\n')
				{
					newlines++;
					*to++ = '\r';
					size++;
				}
				*to++ = c;
				size++;
			}
			if (WriteFile(FILE_HANDLE(file)->os_handle, text, to - text, &written, 0))
			{
				total += written;
				if ((int)written < to - text)
					break;
			}
			else
			{
				os_error = GetLastError();
				break;
			}
		}
	}
	else
	{
		if (WriteFile(FILE_HANDLE(file)->os_handle, buffer, count, &written, 0))
		{
			os_error = 0;
			total = written;
		}
		else
			os_error = GetLastError();
	}
	// nothing was written: why?
	if (total == 0)
	{
		if (os_error != 0)
		{
			if (os_error == ERROR_ACCESS_DENIED)
			{
				*_errno() = EBADF;
				*__doserrno() = os_error;
			}
			else
				_dosmaperr(os_error);
			return -1;
		}
		if ((FILE_HANDLE(file)->flags & _file_console) && *(const char *)buffer == k_text_end)
			return 0;
		*_errno() = ENOSPC;
		*__doserrno() = 0;
		return -1;
	}
	return total - newlines;
}

// Writes `count` bytes to a file. Returns how many were written, less than `count` if it failed on the way, or -1 if it failed at once.
// For a text file that fails on the way the number can be too small, even -1 or less, and for the console it can be 0: see _write_lk.
// @retail 0x3269c1
extern "C" int __cdecl _write(int file, const void *buffer, unsigned int count)
{
	DO_LOCKED(file, _write_lk(file, buffer, count));
}

// Makes the system write its buffers of a file to the disk. Returns 0, or -1 on failure; errno is EBADF for every failure.
// @retail 0x3278ab
extern "C" int __cdecl _commit(int file)
{
	int result;
	if (IS_OPEN(file))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & _file_open)
			{
				if (!FlushFileBuffers(_get_osfhandle(file)))
					result = GetLastError();
				else
					result = 0;
				if (result == 0)
					goto done;
				*__doserrno() = result;
			}
			*_errno() = EBADF;
			result = -1;
done:		;
		}
		__finally
		{
			_unlock_fhandle(file);
		}
		return result;
	}
	*_errno() = EBADF;
	return -1;
}

// ---- the position and the length

// Sets the position in a file that the caller has locked. Returns the new one, in bytes from the start, or -1 on failure.
// @retail 0x32778e
extern "C" long __cdecl _lseek_lk(int file, long offset, int origin)
{
	long position;
	unsigned long error;
	intptr_t handle = _get_osfhandle(file);
	if (handle == -1)
	{
		*_errno() = EBADF;
		return -1;
	}
	if ((position = SetFilePointer(handle, offset, 0, origin)) == INVALID_SET_FILE_POINTER)
		error = GetLastError();
	else
		error = 0;
	if (error != 0)
	{
		_dosmaperr(error);
		return -1;
	}
	FILE_HANDLE(file)->flags &= ~_file_at_end;
	return position;
}

// Sets the position in a file. `offset` counts in bytes from the start, the current position or the end, as `origin` (SEEK_..) says.
// Returns the new position, in bytes from the start, or -1 on failure.
// @retail 0x327800
extern "C" long __cdecl _lseek(int file, long offset, int origin)
{
	DO_LOCKED(file, _lseek_lk(file, offset, origin));
}

// Sets the position in a file that the caller has locked, as _lseek_lk does, but with 64 bits. `offset` counts in bytes from the start,
// the current position or the end, as `origin` (SEEK_..) says. Returns the new position, in bytes from the start, or -1 on failure.
// @retail 0x328986
extern "C" __int64 __cdecl _lseeki64_lk(int file, __int64 offset, int origin)
{
	union { __int64 all; struct { unsigned long low; long high; } part; } position;
	unsigned long error;
	intptr_t handle;
	position.all = offset;
	if ((handle = _get_osfhandle(file)) == -1)
	{
		*_errno() = EBADF;
		return -1;
	}
	if ((position.part.low = SetFilePointer(handle, position.part.low, &position.part.high, origin)) == INVALID_SET_FILE_POINTER
		&& (error = GetLastError()) != 0)
	{
		_dosmaperr(error);
		return -1;
	}
	FILE_HANDLE(file)->flags &= ~_file_at_end;
	return position.all;
}

// Sets the length of a file that the caller has locked to `size` bytes: cuts it, or appends zeros. Goes back to the old position at the
// end. Returns 0, or -1 on failure. It does not notice if going to the place of the cut or back to the old position fails.
// @retail 0x3294cd
extern "C" int __cdecl _chsize_lk(int file, long size)
{
	char zeros[k_buffer_size];
	int result = 0;
	long position, end, missing;
	int mode, part;
	if ((position = _lseek_lk(file, 0, SEEK_CUR)) == -1 || (end = _lseek_lk(file, 0, SEEK_END)) == -1)
		return -1;
	missing = size - end;
	if (missing > 0)
	{
		// longer: appends zeros, as binary data
		memset(zeros, 0, sizeof(zeros));
		mode = _setmode_lk(file, _O_BINARY);
		do
		{
			part = missing >= (long)sizeof(zeros) ? (long)sizeof(zeros) : missing;
			if ((part = _write_lk(file, zeros, part)) == -1)
			{
				if (*__doserrno() == ERROR_ACCESS_DENIED)
					*_errno() = EACCES;
				result = -1;
				break;
			}
			missing -= part;
		} while (missing > 0);
		_setmode_lk(file, mode);
	}
	else if (missing < 0)
	{
		// shorter: cuts it
		_lseek_lk(file, size, SEEK_SET);
		result = SetEndOfFile(_get_osfhandle(file)) ? 0 : -1;
		if (result == -1)
		{
			*_errno() = EACCES;
			*__doserrno() = GetLastError();
		}
	}
	_lseek_lk(file, position, SEEK_SET);
	return result;
}
