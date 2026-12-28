// Files by their handles: opening, closing, reading, writing, the position and the length. Begin with _sopen, _read and _write.
// A text file has CR LF at the end of each line, the program sees only LF.
// @flags /O1
#include "crt_files.h"
#include <sys/stat.h>

#pragma intrinsic(memset)

extern "C"
{
	extern int g_default_file_mode;
	extern int g_withheld_permissions;

	long __stdcall CreateFileA(const char *name, unsigned long access, unsigned long share, void *security,
		unsigned long creation, unsigned long attributes, void *pattern);
	int __stdcall CloseHandle(long);
	int __stdcall ReadFile(long handle, void *buffer, unsigned long size, unsigned long *done, void *overlapped);
	int __stdcall WriteFile(long handle, const void *buffer, unsigned long size, unsigned long *done, void *overlapped);
	unsigned long __stdcall SetFilePointer(long handle, long offset, long *high, unsigned long origin);
	int __stdcall SetEndOfFile(long handle);
	int __stdcall FlushFileBuffers(long handle);
}

enum                              // for CreateFileA, with their public names
{
	GENERIC_READ = 0x80000000,
	GENERIC_WRITE = 0x40000000,
	k_delete_access = 0x10000,      // DELETE
	FILE_SHARE_READ = 1,
	FILE_SHARE_WRITE = 2,
	FILE_SHARE_DELETE = 4,
	CREATE_NEW = 1,
	CREATE_ALWAYS = 2,
	OPEN_EXISTING = 3,
	OPEN_ALWAYS = 4,
	TRUNCATE_EXISTING = 5,
	FILE_ATTRIBUTE_READONLY = 1,
	FILE_ATTRIBUTE_NORMAL = 0x80,
	FILE_ATTRIBUTE_TEMPORARY = 0x100,
	FILE_FLAG_DELETE_ON_CLOSE = 0x4000000,
	FILE_FLAG_SEQUENTIAL_SCAN = 0x8000000,
	FILE_FLAG_RANDOM_ACCESS = 0x10000000
};

enum { k_text_chunk = 1024 };       // bytes of a text that are written at once

#pragma auto_inline(off)

// ---- opening and closing

// Opens a file and leaves its handle locked; *opened tells whether *result is one, which can be so on failure too. Returns the
// handle, or -1 on failure.
// @retail 0x328354
static int __cdecl open_file(int *opened, int *result, const char *name, int flags, int sharing, int mode)
{
	unsigned long access, share, creation, attributes;
	long position, handle;
	int file;
	char last;
	unsigned char kind = 0;
	if (!(flags & _O_BINARY))
	{
		bool text = (flags & _O_TEXT) || g_default_file_mode != _O_BINARY;
		if (text)
			kind = _file_text;
	}
	switch (flags & (_O_WRONLY | _O_RDWR))
	{
	case 0:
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
	default:
		*_errno() = EINVAL;
		*__doserrno() = 0;
		return -1;
	}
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
	if ((file = _alloc_osfhnd()) == -1)
	{
		*_errno() = EMFILE;
		*__doserrno() = 0;
		return -1;
	}
	*opened = 1;
	*result = file;
	if ((handle = CreateFileA(name, access, share, 0, creation, attributes, 0)) == -1)
	{
		unsigned long error = GetLastError();
		_dosmaperr(error);
		return -1;
	}
	_set_osfhnd(file, handle);
	kind |= FILE_OPEN;
	FILE_HANDLE(file)->flags = kind;
	if (!(kind & (_file_console | _file_kind_8)) && (kind & _file_text) && (flags & _O_RDWR))
	{
		// a text may end with the character k_text_end: it is cut off, so that something can be appended. Read as text it counts for
		// 0 bytes, but stands in `last`.
		if ((position = _lseek_lk(file, -1, SEEK_END)) == -1)
		{
			if (*__doserrno() != ERROR_NEGATIVE_SEEK)
			{
				_close_lk(file);
				return -1;
			}
		}
		else
		{
			last = 0;
			if (_read_lk(file, &last, 1) == 0 && last == k_text_end)
			{
				if (_chsize_lk(file, position) == -1)
				{
					_close_lk(file);
					return -1;
				}
			}
			if (_lseek_lk(file, 0, SEEK_SET) == -1)
			{
				_close_lk(file);
				return -1;
			}
		}
	}
	if (!(kind & (_file_console | _file_kind_8)) && (flags & _O_APPEND))
		FILE_HANDLE(file)->flags |= _file_append;
	return file;
}

// Opens a file: `flags` _O_, `sharing` _SH_, `mode` _S_ for a new one. Returns its handle, or -1 on failure.
// @retail 0x3285ea
extern "C" int __cdecl _sopen(const char *name, int flags, int sharing, int mode)
{
	int opened = 0;
	int file;
	int result;
	__try
	{
		result = open_file(&opened, &file, name, flags, sharing, mode);
	}
	__finally
	{
		if (opened)
			_unlock_fhandle(file);
	}
	return result;
}

// Closes a file that the caller has locked. Handles 1 and 2 may be the same file; then it stays open until both are closed.
// Returns 0, or -1 on failure; the handle is free either way.
// @retail 0x325f32
extern "C" int __cdecl _close_lk(int file)
{
	unsigned long os_error;
	if (_get_osfhandle(file) == -1
		|| ((file == 1 || file == 2) && _get_osfhandle(1) == _get_osfhandle(2))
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
			if (FILE_HANDLE(file)->flags & FILE_OPEN)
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

// Reads from a file that the caller has locked. In a text file CR LF becomes LF, and the character k_text_end ends the file. Returns
// the number of bytes, 0 at the end, -1 on failure.
// @retail 0x32750c
extern "C" int __cdecl _read_lk(int file, void *buffer, unsigned int count)
{
	int size = 0;
	unsigned long done;
	char next;
	char *to = (char *)buffer;
	char *from, *end;
	if (count == 0 || (FILE_HANDLE(file)->flags & _file_at_end))
		return 0;
	if ((FILE_HANDLE(file)->flags & (_file_console | _file_kind_8)) && FILE_HANDLE(file)->peeked != '\n')
	{
		*to++ = FILE_HANDLE(file)->peeked;
		size++;
		count--;
		FILE_HANDLE(file)->peeked = '\n';
	}
	if (!ReadFile(FILE_HANDLE(file)->os_handle, to, count, &done, 0))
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
	size += done;
	if (FILE_HANDLE(file)->flags & _file_text)
	{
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
				from++;            // the last character is CR: look whether LF follows in the file
				if ((!ReadFile(FILE_HANDLE(file)->os_handle, &next, 1, &done, 0) && GetLastError() != 0) || done == 0)
					*to++ = '\r';
				else if (FILE_HANDLE(file)->flags & (_file_console | _file_kind_8))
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
					*to++ = '\n';
				else
				{
					_lseek_lk(file, -1, SEEK_CUR);
					if (next != '\n')
						*to++ = '\r';
				}
			}
		}
		size = to - (char *)buffer;
	}
	return size;
}

// Reads from a file. Returns the number of bytes, 0 at the end, -1 on failure.
// @retail 0x3276e3
extern "C" int __cdecl _read(int file, void *buffer, unsigned int count)
{
	int result;
	if (IS_OPEN(file))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & FILE_OPEN)
				result = _read_lk(file, buffer, count);
			else
			{
				*_errno() = EBADF;
				*__doserrno() = 0;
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

// Writes to a file that the caller has locked. In a text file each line feed gets a carriage return in front. Returns the
// number of bytes, without those added, or -1 if none was written. As in the original: when a text file fails in the middle, the
// number is too small, because the added characters of the piece that failed are taken off too.
// @retail 0x326836
extern "C" int __cdecl _write_lk(int file, const void *buffer, unsigned int count)
{
	int total = 0;                 // bytes that reached the file
	int newlines = 0;              // characters added
	unsigned long os_error;
	unsigned long written;
	const char *from;
	char *to;
	int size;
	char c;
	char text[k_text_chunk + 4];
	if (count == 0)
		return 0;
	if (FILE_HANDLE(file)->flags & _file_append)
		_lseeki64_lk(file, 0, SEEK_END);
	if (FILE_HANDLE(file)->flags & _file_text)
	{
		from = (const char *)buffer;
		os_error = 0;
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

// Writes to a file. Returns the number of bytes, which is smaller than `count` if it failed on the way, or -1 if none was
// written.
// @retail 0x3269c1
extern "C" int __cdecl _write(int file, const void *buffer, unsigned int count)
{
	int result;
	if (IS_OPEN(file))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & FILE_OPEN)
				result = _write_lk(file, buffer, count);
			else
			{
				*_errno() = EBADF;
				*__doserrno() = 0;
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

// Lets the system write its buffers of a file to the disk. Returns 0, or -1 on failure; errno is EBADF for every failure.
// @retail 0x3278ab
extern "C" int __cdecl _commit(int file)
{
	int result;
	if (IS_OPEN(file))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & FILE_OPEN)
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

// Sets the position in a file that the caller has locked. Returns it, or -1 on failure.
// @retail 0x32778e
extern "C" long __cdecl _lseek_lk(int file, long offset, int origin)
{
	long position;
	unsigned long error;
	long handle = _get_osfhandle(file);
	if (handle == -1)
	{
		*_errno() = EBADF;
		return -1;
	}
	if ((position = SetFilePointer(handle, offset, 0, origin)) == -1)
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

// Sets the position in a file, from the start, the current position or the end (SEEK_). Returns it in bytes from the start, or
// -1 on failure.
// @retail 0x327800
extern "C" long __cdecl _lseek(int file, long offset, int origin)
{
	long result;
	if (IS_OPEN(file))
	{
		_lock_fhandle(file);
		__try
		{
			if (FILE_HANDLE(file)->flags & FILE_OPEN)
				result = _lseek_lk(file, offset, origin);
			else
			{
				*_errno() = EBADF;
				*__doserrno() = 0;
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

// Sets the position in a file that the caller has locked, with 64 bits. Returns it, or -1 on failure.
// @retail 0x328986
extern "C" __int64 __cdecl _lseeki64_lk(int file, __int64 offset, int origin)
{
	union { __int64 all; struct { unsigned long low; long high; } part; } position;
	unsigned long error;
	long handle;
	position.all = offset;
	if ((handle = _get_osfhandle(file)) == -1)
	{
		*_errno() = EBADF;
		return -1;
	}
	if ((position.part.low = SetFilePointer(handle, position.part.low, &position.part.high, origin)) == 0xffffffff
		&& (error = GetLastError()) != 0)
	{
		_dosmaperr(error);
		return -1;
	}
	FILE_HANDLE(file)->flags &= ~_file_at_end;
	return position.all;
}

// Sets the length of a file that the caller has locked: cuts it, or appends zeros. The position stays. Returns 0, or -1 on
// failure.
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
