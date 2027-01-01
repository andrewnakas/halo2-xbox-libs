// The table of file handles: small numbers that stand for handles of the system. Begin with _alloc_osfhnd, which finds a free one, and
// _set_osfhnd, which connects it with a file. Opening, reading and writing are in files.cpp.
// @flags /O1
#include "crt_files.h"

// Marks all file handles of the new block `block` as free, without a handle of the system. `handle` is the first one, and moves along.
#define CLEAR_BLOCK(handle, block) \
	for (; handle < g_file_handles[block] + k_block_files; handle++) \
	{ \
		handle->flags = 0; \
		handle->os_handle = -1; \
		handle->peeked = k_nothing_peeked; \
		handle->lock_ready = 0; \
	}

// Makes the lock of a file handle at its first use. Returns `failure` from the function that it stands in if the lock cannot be made.
// Another thread may have made it meanwhile, so lock_ready is tested again under k_lock_new_locks. A macro, because a function with
// __try cannot be inline.
#define MAKE_LOCK(handle, failure) \
	if (handle->lock_ready == 0) \
	{ \
		_lock(k_lock_new_locks); \
		__try \
		{ \
			if (handle->lock_ready == 0) \
			{ \
				if (!__crtInitCritSecAndSpinCount(handle->lock, k_spins)) \
					return failure; \
				handle->lock_ready++; \
			} \
		} \
		__finally \
		{ \
			_unlock(k_lock_new_locks); \
		} \
	}

// Makes the first block of file handles at the start of the program. 0, 1 and 2 are open and belong to the console, but have no
// handle of the system. Returns 0, or -1 if there is no memory.
// @retail 0x32632c
extern "C" int __cdecl _ioinit()
{
	s_file_handle *handle;
	int i;
	if ((handle = (s_file_handle *)malloc(k_block_files * sizeof(s_file_handle))) == 0)
		return -1;
	g_file_handles[0] = handle;
	g_file_handle_count = k_block_files;
	CLEAR_BLOCK(handle, 0);
	for (i = 0; i < k_standard_streams; i++)
	{
		handle = g_file_handles[0] + i;
		handle->flags = _file_open | _file_text;
		handle->flags |= _file_console;
	}
	return 0;
}

// Finds a file handle that is not used, and locks it. If all are used it makes a block of 32 more and takes the first one. Returns its
// number, or -1 if there is no memory, if a lock cannot be made, or if all 2048 are used. The caller marks it as open if the file opens,
// and unlocks it in any case.
// @retail 0x3266ba
extern "C" int __cdecl _alloc_osfhnd()
{
	int result = -1;
	int i;
	s_file_handle *handle;
	if (!_mtinitlocknum(k_lock_file_handles))
		return -1;
	_lock(k_lock_file_handles);
	__try
	{
		for (i = 0; i < k_file_blocks; i++)
		{
			// looks for a free one in each block; the first block that is not there yet is made
			if (g_file_handles[i] != 0)
			{
				for (handle = g_file_handles[i]; handle < g_file_handles[i] + k_block_files; handle++)
				{
					if (!(handle->flags & _file_open))
					{
						MAKE_LOCK(handle, -1);
						RtlEnterCriticalSection(handle->lock);
						if (handle->flags & _file_open)   // taken while this thread waited for the lock
						{
							RtlLeaveCriticalSection(handle->lock);
							continue;
						}
						handle->os_handle = -1;
						result = i * k_block_files + (handle - g_file_handles[i]);
						break;
					}
				}
				if (result != -1)
					break;
			}
			else
			{
				if ((handle = (s_file_handle *)malloc(k_block_files * sizeof(s_file_handle))) != 0)
				{
					g_file_handles[i] = handle;
					g_file_handle_count += k_block_files;
					CLEAR_BLOCK(handle, i);
					result = i * k_block_files;
					if (!_lock_fhandle(result))
						result = -1;
				}
				break;
			}
		}
	}
	__finally
	{
		_unlock(k_lock_file_handles);
	}
	return result;
}

// Connects a file handle with one of the system. Returns 0, or -1 if there is no file handle of this number or if it has one of the
// system already (errno EBADF).
// @retail 0x326528
extern "C" int __cdecl _set_osfhnd(int file, intptr_t os_handle)
{
	if ((unsigned int)file < g_file_handle_count && FILE_HANDLE(file)->os_handle == -1)
	{
		FILE_HANDLE(file)->os_handle = os_handle;
		return 0;
	}
	*_errno() = EBADF;
	*__doserrno() = 0;
	return -1;
}

// Separates a file handle from that of the system, which it does not close. Returns 0, or -1 if the file handle is not open or has
// none (errno EBADF).
// @retail 0x32656e
extern "C" int __cdecl _free_osfhnd(int file)
{
	if (IS_OPEN(file) && FILE_HANDLE(file)->os_handle != -1)
	{
		FILE_HANDLE(file)->os_handle = -1;
		return 0;
	}
	*_errno() = EBADF;
	*__doserrno() = 0;
	return -1;
}

// Returns the handle of the system for a file handle, or -1 if the file handle is not open (errno EBADF) or has none.
// @retail 0x3265b7
extern "C" intptr_t __cdecl _get_osfhandle(int file)
{
	if (IS_OPEN(file))
		return FILE_HANDLE(file)->os_handle;
	*_errno() = EBADF;
	*__doserrno() = 0;
	return -1;
}

// Locks a file handle, and makes its lock at the first use. Returns 1, or 0 if the lock cannot be made.
// @retail 0x3265f8
extern "C" int __cdecl _lock_fhandle(int file)
{
	s_file_handle *handle = FILE_HANDLE(file);
	MAKE_LOCK(handle, 0);
	RtlEnterCriticalSection(FILE_HANDLE(file)->lock);
	return 1;
}

// Leaves the critical section for the numbered file handle.
// @retail 0x326698
extern "C" void __cdecl _unlock_fhandle(int file)
{
	RtlLeaveCriticalSection(FILE_HANDLE(file)->lock);
}

// Returns a number other than 0 if the file is the console, else 0.
// @retail 0x328174
extern "C" int __cdecl _isatty(int file)
{
	if ((unsigned int)file >= g_file_handle_count)
		return 0;
	return (char)FILE_HANDLE(file)->flags & _file_console;
}

// Makes a file text or binary from now on (`mode` is _O_TEXT or _O_BINARY); the caller has locked it. Returns the mode that it had, or
// -1 for any other `mode` (errno EINVAL).
// @retail 0x329ca7
extern "C" int __cdecl _setmode_lk(int file, int mode)
{
	int was_text = FILE_HANDLE(file)->flags & _file_text;
	if (mode == _O_BINARY)
		FILE_HANDLE(file)->flags &= ~_file_text;
	else if (mode == _O_TEXT)
		FILE_HANDLE(file)->flags |= _file_text;
	else
	{
		*_errno() = EINVAL;
		return -1;
	}
	return was_text ? _O_TEXT : _O_BINARY;
}
