// Streams: the position (fseek, ftell) and flushing (fflush), which means to write what a buffer still holds. Begin with _flush, then
// _fseek_lk and _ftell_lk.
// @flags /O1
#include "crt_files.h"

// ---- the position

// Sets the position of a stream that the caller has locked. Returns 0, or -1 on failure. If the stream is only for reading and has
// a buffer of _getbuf with no size chosen, the next fill asks for 512 bytes. A failure of _flush goes unnoticed. With SEEK_CUR
// even the -1 of a failed _ftell_lk is added to `offset`, and the stream moves to a wrong place, or the seek fails.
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
	else if ((stream->_flag & _IOREAD) && (stream->_flag & _IOMYBUF) && !(stream->_flag & _stream_chosen_size))
		stream->_bufsiz = k_small_buffer_size;
	return _lseek(stream->_file, offset, origin) == -1 ? -1 : 0;
}

// Sets the position of a stream. `offset` counts in bytes from the start, the current position or the end, as `origin` (SEEK_..) says.
// Returns 0, or -1 on failure.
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

// Returns the position of a stream that the caller has locked, in bytes from the start, or -1 on failure. It is not that of the file:
// what waits in the buffer to be written comes on top, and what was read into the buffer, but not taken out yet, comes off. In a text
// file each line feed of the buffer stands for two bytes of the file; if the file has one without CR the position comes out too high or too
// low.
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
	offset = stream->_ptr - stream->_base;               // how far the program is in the buffer; the CRs of a text come on top below
	if (stream->_flag & (_IOWRT | _IOREAD))
	{
		if (FILE_HANDLE(file)->flags & _file_text)
			for (p = stream->_base; p < stream->_ptr; p++)
				if (*p == '\n')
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
		if (stream->_cnt == 0)            // everything is taken out: the position of the file is right
			offset = 0;
		else
		{
			// go back to where the buffer begins in the file: `buffered` is how many bytes of the file it was made of
			buffered = stream->_cnt + (stream->_ptr - stream->_base);
			if (FILE_HANDLE(file)->flags & _file_text)
			{
				if (_lseek(file, 0, SEEK_END) == position)          // at the end of the file: count them
				{
					end = stream->_base + buffered;
					for (p = stream->_base; p < end; p++)
						if (*p == '\n')
							buffered++;
					if (stream->_flag & _stream_ends_with_mark)
						buffered++;
				}
				// as many as _filbuf asked for; and one more if they begin with an LF, whose CR was probably read before them
				else
				{
					_lseek(file, position, SEEK_SET);
					if (buffered <= k_small_buffer_size && (stream->_flag & _IOMYBUF) && !(stream->_flag & _stream_chosen_size))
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

// Returns the position of a stream, in bytes from the start, or -1 on failure.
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

// Writes what the buffer of a stream still holds, and empties the buffer. If the stream was reading, the rest of what was read is
// dropped. Returns 0, or EOF on failure (sets _IOERR).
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

// Flushes a stream that the caller has locked: writes what its buffer still holds, or drops the rest of what was read (_flush). If the
// stream was opened with the letter 'c' (_stream_commit), the system writes its own buffers too. Returns 0, or EOF on failure.
// @retail 0x322964
extern "C" int __cdecl _fflush_lk(FILE *stream)
{
	if (_flush(stream) != 0)
		return EOF;
	if (stream->_flag & _stream_commit)
		return _commit(stream->_file) ? EOF : 0;
	return 0;
}

// Flushes the open streams. With _flush_all that is every one, and the result is for how many it went well. With _flush_written it is only
// those with the flag _IOWRT. A stream open for both loses that flag when _flush successfully writes a nonempty buffer.
// With _flush_written the result is 0, or EOF if one failed.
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
					// asked again, since another thread may have closed the stream before the lock was free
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

// Flushes a stream, or with null all streams that are being written, see flush_streams. Returns 0, or EOF on failure.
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

// Flushes every open stream. Returns for how many that went well.
// @retail 0x322ab7
extern "C" int __cdecl _flushall()
{
	return flush_streams(_flush_all);
}
