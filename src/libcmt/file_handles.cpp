// The table of file handles: small numbers that stand for handles of the system. Begin with _alloc_osfhnd. Reading and writing
// is in files.cpp.
// @flags /O1
#include "crt_files.h"

#pragma auto_inline(off)

// Makes the first 32 file handles; 0, 1 and 2 are open and belong to the console, without a handle of the system. Returns 0, or
// -1 without memory.
// @retail 0x32632c
extern "C" int __cdecl _ioinit()
{
	s_file_handle *handle;
	int i;
	if ((handle = (s_file_handle *)malloc(k_block_files * sizeof(s_file_handle))) == 0)
		return -1;
	g_file_handles[0] = handle;
	g_file_handle_count = k_block_files;
	for (; handle < g_file_handles[0] + k_block_files; handle++)
	{
		handle->flags = 0;
		handle->os_handle = -1;
		handle->peeked = '\n';
		handle->lock_ready = 0;
	}
	for (i = 0; i < k_standard_streams; i++)
	{
		handle = g_file_handles[0] + i;
		handle->flags = FILE_OPEN | _file_text;
		handle->flags |= _file_console;
	}
	return 0;
}

// Finds a file handle that is not used and locks it; makes a block of 32 more if all are. Returns its number, or -1 if there is
// no memory, a lock cannot be made, or all 2048 are used. The caller marks it as open.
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
			if (g_file_handles[i] != 0)
			{
				for (handle = g_file_handles[i]; handle < g_file_handles[i] + k_block_files; handle++)
				{
					if (!(handle->flags & FILE_OPEN))
					{
						if (handle->lock_ready == 0)
						{
							_lock(k_lock_new_locks);
							__try
							{
								if (handle->lock_ready == 0)
								{
									if (!__crtInitCritSecAndSpinCount(handle->lock, k_spins))
										return -1;
									handle->lock_ready++;
								}
							}
							__finally
							{
								_unlock(k_lock_new_locks);
							}
						}
						RtlEnterCriticalSection(handle->lock);
						if (handle->flags & FILE_OPEN)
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
					for (; handle < g_file_handles[i] + k_block_files; handle++)
					{
						handle->flags = 0;
						handle->os_handle = -1;
						handle->peeked = '\n';
						handle->lock_ready = 0;
					}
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

// Connects a file handle with one of the system. Returns 0, or -1 if it is not free (errno EBADF).
// @retail 0x326528
extern "C" int __cdecl _set_osfhnd(int file, long os_handle)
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

// Separates a file handle from that of the system, which stays open. Returns 0, or -1 if it is not open or has none (errno
// EBADF).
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

// The system's handle of a file, -1 if it is not open (errno EBADF) or has none.
// @retail 0x3265b7
extern "C" intptr_t __cdecl _get_osfhandle(int file)
{
	if (IS_OPEN(file))
		return FILE_HANDLE(file)->os_handle;
	*_errno() = EBADF;
	*__doserrno() = 0;
	return -1;
}

// Locks a file handle. Its critical section is made at the first use. Returns 0 only if that fails.
// @retail 0x3265f8
extern "C" int __cdecl _lock_fhandle(int file)
{
	s_file_handle *handle = FILE_HANDLE(file);
	if (handle->lock_ready == 0)
	{
		_lock(k_lock_new_locks);
		__try
		{
			if (handle->lock_ready == 0)
			{
				if (!__crtInitCritSecAndSpinCount(handle->lock, k_spins))
					return 0;
				handle->lock_ready++;
			}
		}
		__finally
		{
			_unlock(k_lock_new_locks);
		}
	}
	RtlEnterCriticalSection(FILE_HANDLE(file)->lock);
	return 1;
}

// Unlocks a file handle.
// @retail 0x326698
extern "C" void __cdecl _unlock_fhandle(int file)
{
	RtlLeaveCriticalSection(FILE_HANDLE(file)->lock);
}

// Is the file the console? Not 0: yes.
// @retail 0x328174
extern "C" int __cdecl _isatty(int file)
{
	if ((unsigned int)file >= g_file_handle_count)
		return 0;
	return (char)FILE_HANDLE(file)->flags & _file_console;
}

// Makes a file that the caller has locked text or binary (_O_TEXT, _O_BINARY). Returns what it was, or -1 for another mode.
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
