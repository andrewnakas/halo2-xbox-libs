// Streams: opening and closing them (fopen, fclose), and the table in which they stand. Begin with _fsopen, _openfile and
// _getstream.
// @flags /O1
#include "crt_files.h"
#include <io.h>

#pragma auto_inline(off)

extern "C"
{
	extern int g_new_stream_flags;
}

enum { k_new_file_permissions = 0x1a4 };                // octal 644; only the right of the owner to write has a meaning here

#define LOCK_OF(stream) (((s_locked_stream *)(stream))->lock)

// ---- opening and closing

// Opens a file as a stream; `sharing` (_SH_) says what others may do with it meanwhile. Returns 0 on failure, with errno EMFILE
// if no stream is free.
// @retail 0x321ae6
extern "C" FILE *__cdecl _fsopen(const char *name, const char *mode, int sharing)
{
	FILE *stream, *result;
	if ((stream = _getstream()) == 0)
	{
		*_errno() = EMFILE;
		return 0;
	}
	__try
	{
		result = _openfile(name, mode, sharing, stream);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// Opens a file as a stream that others may read and write too. Returns 0 on failure.
// @retail 0x321b42
extern "C" FILE *__cdecl fopen(const char *name, const char *mode)
{
	return _fsopen(name, mode, _SH_DENYNO);
}

// Opens the file for a stream; `mode` is the text that fopen gets. Returns the stream, or 0 on failure; errno stays as it was if
// the mode does not begin with r, w or a. A later letter that is unknown or contradicts one before it ends the mode, but is no
// error.
// @retail 0x324f7d
extern "C" FILE *__cdecl _openfile(const char *name, const char *mode, int sharing, FILE *stream)
{
	int flags = g_new_stream_flags;
	int open_flags;
	int commit_given = 0;
	int access_given = 0;
	int go_on, file;
	switch (*mode)
	{
	case 'r':                      // read
		open_flags = _O_RDONLY;
		flags |= _IOREAD;
		break;
	case 'w':                      // write a new file
		open_flags = _O_WRONLY | _O_CREAT | _O_TRUNC;
		flags |= _IOWRT;
		break;
	case 'a':                      // append
		open_flags = _O_WRONLY | _O_CREAT | _O_APPEND;
		flags |= _IOWRT;
		break;
	default:
		return 0;
	}
	go_on = 1;
	while (*++mode && go_on)
	{
		switch (*mode)
		{
		case '+':                  // read and write
			if (open_flags & _O_RDWR)
				go_on = 0;
			else
			{
				open_flags |= _O_RDWR;
				open_flags &= ~_O_WRONLY;
				flags |= _IORW;
				flags &= ~(_IOREAD | _IOWRT);
			}
			break;
		case 'b':
			if (open_flags & (_O_TEXT | _O_BINARY))
				go_on = 0;
			else
				open_flags |= _O_BINARY;
			break;
		case 't':
			if (open_flags & (_O_TEXT | _O_BINARY))
				go_on = 0;
			else
				open_flags |= _O_TEXT;
			break;
		case 'c':                  // a flush goes on to the disk
			if (commit_given)
				go_on = 0;
			else
			{
				commit_given = 1;
				flags |= _stream_commit;
			}
			break;
		case 'n':
			if (commit_given)
				go_on = 0;
			else
			{
				commit_given = 1;
				flags &= ~_stream_commit;
			}
			break;
		case 'S':                  // will be read from start to end
			if (access_given)
				go_on = 0;
			else
			{
				access_given = 1;
				open_flags |= _O_SEQUENTIAL;
			}
			break;
		case 'R':                  // ... in any order
			if (access_given)
				go_on = 0;
			else
			{
				access_given = 1;
				open_flags |= _O_RANDOM;
			}
			break;
		case 'T':                  // keep it in memory if possible
			if (open_flags & _O_SHORT_LIVED)
				go_on = 0;
			else
				open_flags |= _O_SHORT_LIVED;
			break;
		case 'D':                  // delete it when it is closed
			if (open_flags & _O_TEMPORARY)
				go_on = 0;
			else
				open_flags |= _O_TEMPORARY;
			break;
		default:
			go_on = 0;
			break;
		}
	}
	if ((file = _sopen(name, open_flags, sharing, k_new_file_permissions)) < 0)
		return 0;
	g_stream_changes++;
	stream->_flag = flags;
	stream->_cnt = 0;
	stream->_ptr = 0;
	stream->_base = 0;
	stream->_tmpfname = 0;
	stream->_file = file;
	return stream;
}

// Closes a stream that the caller has locked: writes what is left, gives the buffer back, closes the file. Returns 0, or EOF on
// failure; the stream is free either way.
// @retail 0x321c25
extern "C" int __cdecl _fclose_lk(FILE *stream)
{
	int result = EOF;
	if (IN_USE(stream))
	{
		result = _flush(stream);
		_freebuf(stream);
		if (_close(stream->_file) < 0)
			result = EOF;
		else if (stream->_tmpfname != 0)
		{
			free(stream->_tmpfname);
			stream->_tmpfname = 0;
		}
	}
	stream->_flag = 0;
	return result;
}

// Closes a stream. Returns 0, or EOF on failure and for a stream that only prints into memory.
// @retail 0x321c71
extern "C" int __cdecl fclose(FILE *stream)
{
	int result = EOF;
	if (stream->_flag & _IOSTRG)
		stream->_flag = 0;
	else
	{
		lock_stream(stream);
		__try
		{
			result = _fclose_lk(stream);
		}
		__finally
		{
			unlock_stream(stream);
		}
	}
	return result;
}

// Closes all streams but stdin, stdout and stderr, and frees those behind the first 20. Returns how many were closed.
// @retail 0x3282d0
extern "C" int __cdecl _fcloseall()
{
	int count = 0;
	int i;
	_lock(k_lock_streams);
	__try
	{
		for (i = k_standard_streams; i < g_stream_count; i++)
		{
			if (g_streams[i] != 0)
			{
				if (g_streams[i]->_flag & (_IOREAD | _IOWRT | _IORW))
				{
					if (fclose(g_streams[i]) != EOF)
						count++;
				}
				if (i >= k_streams)
				{
					free(g_streams[i]);
					g_streams[i] = 0;
				}
			}
		}
	}
	__finally
	{
		_unlock(k_lock_streams);
	}
	return count;
}

// ---- the table of streams

// Makes the table of streams at the start of the program: 512 entries, or 20 if there is no memory for that. A standard stream
// whose handle belongs to no file gets file -1. Returns 0, or the number of a fatal message.
// @retail 0x324ce9
extern "C" int __cdecl __initstdio()
{
	int i;
	if (g_stream_count == 0)
		g_stream_count = k_max_streams;
	else if (g_stream_count < k_streams)
		g_stream_count = k_streams;
	if ((g_streams = (FILE **)calloc(g_stream_count, sizeof(FILE *))) == 0)
	{
		g_stream_count = k_streams;
		if ((g_streams = (FILE **)calloc(g_stream_count, sizeof(FILE *))) == 0)
			return k_message_no_streams;
	}
	for (i = 0; i < k_streams; i++)
		g_streams[i] = &_iob[i];
	for (i = 0; i < k_standard_streams; i++)
		if (FILE_HANDLE(i)->os_handle == -1 || FILE_HANDLE(i)->os_handle == 0)
			_iob[i]._file = -1;
	return 0;
}

// At the end of the program: flushes all streams, and closes them if the program goes on.
// @retail 0x324d92
extern "C" void __cdecl __endstdio()
{
	_flushall();
	if (g_exit_returns)
		_fcloseall();
}

// Finds a stream that is not used, or makes one, and locks it. Returns 0 if there is none, no memory or no lock for it.
// @retail 0x32516a
extern "C" FILE *__cdecl _getstream()
{
	FILE *result = 0;
	int i;
	_lock(k_lock_streams);
	__try
	{
		for (i = 0; i < g_stream_count; i++)
		{
			if (g_streams[i] != 0)
			{
				if (!IN_USE(g_streams[i]))
				{
					if (i > k_standard_streams - 1 && i < k_streams)
						if (!_mtinitlocknum(i + k_lock_first_stream))
							break;
					lock_stream_number(i, g_streams[i]);
					if (IN_USE(g_streams[i]))
					{
						unlock_stream_number(i, g_streams[i]);
						continue;
					}
					result = g_streams[i];
					break;
				}
			}
			else
			{
				if ((g_streams[i] = (FILE *)malloc(sizeof(s_locked_stream))) != 0)
				{
					if (!__crtInitCritSecAndSpinCount(LOCK_OF(g_streams[i]), k_spins))
					{
						free(g_streams[i]);
						g_streams[i] = 0;
						break;
					}
					RtlEnterCriticalSection(LOCK_OF(g_streams[i]));
					result = g_streams[i];
				}
				break;
			}
		}
		if (result != 0)
		{
			result->_cnt = 0;
			result->_flag = 0;
			result->_base = 0;
			result->_ptr = 0;
			result->_tmpfname = 0;
			result->_file = -1;
		}
	}
	__finally
	{
		_unlock(k_lock_streams);
	}
	return result;
}

// ---- locks

// Locks a stream. The first 20 have numbered locks, the others carry one behind them.
// @retail 0x324da6
extern "C" void __cdecl lock_stream(FILE *stream)
{
	if (stream >= _iob && stream <= &_iob[k_streams - 1])
		_lock((stream - _iob) + k_lock_first_stream);
	else
		RtlEnterCriticalSection(LOCK_OF(stream));
}

// Unlocks a stream.
// @retail 0x324df8
extern "C" void __cdecl unlock_stream(FILE *stream)
{
	if (stream >= _iob && stream <= &_iob[k_streams - 1])
		_unlock((stream - _iob) + k_lock_first_stream);
	else
		RtlLeaveCriticalSection(LOCK_OF(stream));
}

// Locks a stream whose place in the table is known.
// @retail 0x324dd5
extern "C" void __cdecl lock_stream_number(int index, void *stream)
{
	if (index < k_streams)
		_lock(index + k_lock_first_stream);
	else
		RtlEnterCriticalSection(LOCK_OF(stream));
}

// Unlocks a stream whose place in the table is known.
// @retail 0x324e27
extern "C" void __cdecl unlock_stream_number(int index, void *stream)
{
	if (index < k_streams)
		_unlock(index + k_lock_first_stream);
	else
		RtlLeaveCriticalSection(LOCK_OF(stream));
}
