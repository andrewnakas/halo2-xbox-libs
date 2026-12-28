// Streams: the position (fseek, ftell) and flushing (fflush).
// @flags /O1
#include "crt_files.h"

enum { _flush_written = 0, _flush_all = 1 };              // for flush_streams

// ---- the position

// Sets the position of a stream that the caller has locked. After it, a stream for reading fetches only 512 bytes at first.
// Returns 0, or -1 on failure. As in the original: a failure of _ftell_lk or _flush is not noticed; the -1 of the first is even
// added to `offset`.
// @retail 0x322529
extern "C" int __cdecl _fseek_lk(FILE *stream, long offset, int origin)
{
	if (!IN_USE(stream) || (origin != SEEK_SET && origin != SEEK_CUR && origin != SEEK_END))
	{
		*_errno() = EINVAL;
		return -1;
	}
	stream->_flag &= ~_IOEOF;
	if (origin == SEEK_CUR)
	{
		offset += _ftell_lk(stream);
		origin = SEEK_SET;
	}
	_flush(stream);
	if (stream->_flag & _IORW)
		stream->_flag &= ~(_IOWRT | _IOREAD);
	else if ((stream->_flag & _IOREAD) && (stream->_flag & _IOMYBUF) && !(stream->_flag & k_stream_chosen_size))
		stream->_bufsiz = k_small_buffer_size;
	return _lseek(stream->_file, offset, origin) == -1 ? -1 : 0;
}

// Sets the position of a stream, in bytes from the start, the current position or the end (SEEK_). Returns 0, or -1 on failure.
// @retail 0x3225b8
extern "C" int __cdecl fseek(FILE *stream, long offset, int origin)
{
	int result;
	lock_stream(stream);
	__try
	{
		result = _fseek_lk(stream, offset, origin);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// The position of a stream that the caller has locked: that of the file, corrected by what is in the buffer. In a text file
// each line feed counts for two characters. -1 on failure.
// @retail 0x322601
extern "C" long __cdecl _ftell_lk(FILE *stream)
{
	unsigned int offset, buffered;
	long position;
	char *p, *end;
	int file = stream->_file;
	if (stream->_cnt < 0)
		stream->_cnt = 0;
	if ((position = _lseek(file, 0, SEEK_CUR)) < 0)
		return -1;
	if (!HAS_BIG_BUFFER(stream))
		return position - stream->_cnt;
	offset = stream->_ptr - stream->_base;
	if (stream->_flag & (_IOWRT | _IOREAD))
	{
		if (FILE_HANDLE(file)->flags & _file_text)
			for (p = stream->_base; p < stream->_ptr; p++)
				if (*p == '\n')           // two characters in the file
					offset++;
	}
	else if (!(stream->_flag & _IORW))
	{
		*_errno() = EINVAL;
		return -1;
	}
	if (position == 0)
		return offset;
	if (stream->_flag & _IOREAD)
	{
		if (stream->_cnt == 0)
			offset = 0;
		else
		{
			buffered = stream->_cnt + (stream->_ptr - stream->_base);
			if (FILE_HANDLE(file)->flags & _file_text)
			{
				if (_lseek(file, 0, SEEK_END) == position)
				{
					end = stream->_base + buffered;
					for (p = stream->_base; p < end; p++)
						if (*p == '\n')
							buffered++;
					if (stream->_flag & _stream_ends_with_mark)
						buffered++;
				}
				else
				{
					_lseek(file, position, SEEK_SET);
					if (buffered <= k_small_buffer_size && (stream->_flag & _IOMYBUF) && !(stream->_flag & k_stream_chosen_size))
						buffered = k_small_buffer_size;
					else
						buffered = stream->_bufsiz;
					if (FILE_HANDLE(file)->flags & _file_begins_with_newline)
						buffered++;
				}
			}
			position -= buffered;
		}
	}
	return position + offset;
}

// The position of a stream in bytes, -1 on failure.
// @retail 0x322763
extern "C" long __cdecl ftell(FILE *stream)
{
	long result;
	lock_stream(stream);
	__try
	{
		result = _ftell_lk(stream);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// ---- flushing

// Writes what a buffer still holds and empties it; what was read is dropped. Returns 0, or EOF on failure.
// @retail 0x322907
extern "C" int __cdecl _flush(FILE *stream)
{
	int result = 0;
	int size;
	if ((stream->_flag & (_IOREAD | _IOWRT)) == _IOWRT && HAS_BIG_BUFFER(stream) && (size = stream->_ptr - stream->_base) > 0)
	{
		if (_write(stream->_file, stream->_base, size) == size)
		{
			if (stream->_flag & _IORW)
				stream->_flag &= ~_IOWRT;
		}
		else
		{
			stream->_flag |= _IOERR;
			result = EOF;
		}
	}
	stream->_ptr = stream->_base;
	stream->_cnt = 0;
	return result;
}

// Flushes a stream that the caller has locked, as _flush does. For one opened with the mode 'c' the system writes its own
// buffers too. Returns 0, or EOF on failure.
// @retail 0x322964
extern "C" int __cdecl _fflush_lk(FILE *stream)
{
	if (_flush(stream) != 0)
		return EOF;
	if (stream->_flag & _stream_commit)
		return _commit(stream->_file) ? EOF : 0;
	return 0;
}

// Flushes all streams. _flush_all: every one, returns how many it did; _flush_written: only those that can be written, returns 0
// or EOF.
// @retail 0x322992
extern "C" int __cdecl flush_streams(int which)
{
	int count = 0;
	int result = 0;
	int i;
	_lock(k_lock_streams);
	__try
	{
		for (i = 0; i < g_stream_count; i++)
		{
			if (g_streams[i] != 0 && IN_USE(g_streams[i]))
			{
				lock_stream_number(i, g_streams[i]);
				__try
				{
					if (IN_USE(g_streams[i]))
					{
						if (which == _flush_all)
						{
							if (_fflush_lk(g_streams[i]) != EOF)
								count++;
						}
						else if (which == _flush_written && (g_streams[i]->_flag & _IOWRT))
						{
							if (_fflush_lk(g_streams[i]) == EOF)
								result = EOF;
						}
					}
				}
				__finally
				{
					unlock_stream_number(i, g_streams[i]);
				}
			}
		}
	}
	__finally
	{
		_unlock(k_lock_streams);
	}
	return which == _flush_all ? count : result;
}

// Writes what the buffer of a stream holds, or with 0 the buffers of all that can be written. Returns 0, or EOF on failure.
// @retail 0x322a67
extern "C" int __cdecl fflush(FILE *stream)
{
	int result;
	if (stream == 0)
		return flush_streams(_flush_written);
	lock_stream(stream);
	__try
	{
		result = _fflush_lk(stream);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// Flushes every stream, returns how many.
// @retail 0x322ab7
extern "C" int __cdecl _flushall()
{
	return flush_streams(_flush_all);
}
