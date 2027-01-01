// Streams: reading, writing and their buffers. Begin with fread and fwrite. The macros getc and putc of stdio.h work in the buffer by
// themselves; at its end they call _filbuf, which reads the next one, and _flsbuf, which writes it.
// @flags /O1
#include "crt_files.h"
#include <limits.h>

#pragma intrinsic(memcpy)

enum { k_inner_buffer_size = 2 };    // bytes of FILE::_charbuf that serve as the buffer if there is no memory for a larger one

extern "C" char *g_console_buffers[2];            // of stdout and stderr, for _stbuf

// ---- blocks and lines

// Returns the size of a stream's buffer in bytes, or if it has none yet that of the usual one. _fread_lk and _fwrite_lk decide by it whether
// to go past the buffer.
__forceinline unsigned int size_of_buffer(FILE *stream)
{
	return HAS_BUFFER(stream) ? stream->_bufsiz : k_buffer_size;
}

// Reads `count` items of `size` bytes from a stream that the caller has locked. Large parts go past the buffer. Returns the number of
// whole items that were read; 0 for a size of 0. As in the original it is not noticed if size * count does not fit into 32 bits: then
// only as many bytes are read as the low 32 bits say, but `count` comes back as if all had been read, or 0 if these bits are 0. The
// same is true of _fwrite_lk.
// @retail 0x3223e5
extern "C" size_t __cdecl _fread_lk(void *buffer, size_t size, size_t count, FILE *stream)
{
	char *data = (char *)buffer;
	unsigned int total, left, buffer_size, part, done;
	int c;
	if ((left = total = size * count) == 0)
		return 0;
	buffer_size = size_of_buffer(stream);
	while (left != 0)
	{
		if (HAS_BUFFER(stream) && stream->_cnt != 0)    // what is in the buffer
		{
			part = left < (unsigned int)stream->_cnt ? left : stream->_cnt;
			memcpy(data, stream->_ptr, part);
			left -= part;
			stream->_cnt -= part;
			stream->_ptr += part;
			data += part;
		}
		else if (left >= buffer_size)                   // whole buffers, straight to the caller
		{
			part = buffer_size ? left - left % buffer_size : left;
			done = _read(stream->_file, data, part);
			if (done == 0)
			{
				stream->_flag |= _IOEOF;
				return (total - left) / size;
			}
			else if (done == (unsigned int)-1)
			{
				stream->_flag |= _IOERR;
				return (total - left) / size;
			}
			left -= done;
			data += done;
		}
		else                                            // the next buffer, and its first character
		{
			if ((c = _filbuf(stream)) == EOF)
				return (total - left) / size;
			*data++ = (char)c;
			left--;
			buffer_size = stream->_bufsiz;
		}
	}
	return count;
}

// Reads `count` items of `size` bytes. Returns the number of whole items that were read; 0 for a size of 0. If the input ended or failed
// before that, feof and ferror tell which.
// @retail 0x3224dd
extern "C" size_t __cdecl fread(void *buffer, size_t size, size_t count, FILE *stream)
{
	size_t result;
	lock_stream(stream);
	__try
	{
		result = _fread_lk(buffer, size, count, stream);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// Writes `count` items of `size` bytes to a stream that the caller has locked. Large parts go past the buffer. Returns the number of
// whole items that were written; 0 for a size of 0. Otherwise a number below `count` means an error, unless size * count does not fit into
// 32 bits (see _fread_lk).
// @retail 0x3227a4
extern "C" size_t __cdecl _fwrite_lk(const void *buffer, size_t size, size_t count, FILE *stream)
{
	const char *data = (const char *)buffer;
	unsigned int total, left, buffer_size, part, done;
	int c;
	if ((left = total = size * count) == 0)
		return 0;
	buffer_size = size_of_buffer(stream);
	while (left != 0)
	{
		if (HAS_BIG_BUFFER(stream) && stream->_cnt != 0)       // as much as the buffer has room for
		{
			part = left < (unsigned int)stream->_cnt ? left : stream->_cnt;
			memcpy(stream->_ptr, data, part);
			left -= part;
			stream->_cnt -= part;
			stream->_ptr += part;
			data += part;
		}
		else if (left >= buffer_size)                          // whole buffers, straight from the caller
		{
			if (HAS_BIG_BUFFER(stream) && _flush(stream))
				return (total - left) / size;
			part = buffer_size ? left - left % buffer_size : left;
			done = _write(stream->_file, data, part);
			if (done == (unsigned int)-1)
			{
				stream->_flag |= _IOERR;
				return (total - left) / size;
			}
			left -= done;
			data += done;
			if (done < part)
			{
				stream->_flag |= _IOERR;
				return (total - left) / size;
			}
		}
		else                                                   // one character for _flsbuf, which makes a buffer or writes the full one
		{
			c = *data;
			if (_flsbuf(c, stream) == EOF)
				return (total - left) / size;
			data++;
			left--;
			buffer_size = stream->_bufsiz > 0 ? stream->_bufsiz : 1;
		}
	}
	return count;
}

// Writes whole items. The byte count wraps at 32 bits. A zero total returns zero. If it wraps to a nonzero value, the
// call can report all items written after writing only the reduced byte count.
// @retail 0x3228bb
extern "C" size_t __cdecl fwrite(const void *buffer, size_t size, size_t count, FILE *stream)
{
	size_t result;
	lock_stream(stream);
	__try
	{
		result = _fwrite_lk(buffer, size, count, stream);
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// Reads a line with its line feed, or the first `count` - 1 characters of a longer one, and puts a 0 after them. Returns `text`, or
// null if there was nothing to read or `count` is not above 0. With a `count` of 1 nothing is read, and the text is empty.
// @retail 0x321b9f
extern "C" char *__cdecl fgets(char *text, int count, FILE *from)
{
	char *end = text;
	char *result = text;
	int c;
	if (count <= 0)
		return 0;
	FILE *stream = from;          // a second name only for the compiler (docs/STEERED.md)
	lock_stream(stream);
	__try
	{
		while (--count)
		{
			if ((c = getc(stream)) == EOF)
			{
				if (end == text)
				{
					result = 0;
					goto done;
				}
				break;
			}
			if ((*end++ = (char)c) == '\n')
				break;
		}
		*end = 0;
done:	;
	}
	__finally
	{
		unlock_stream(stream);
	}
	return result;
}

// ---- single characters

// Fills the empty buffer of a stream for getc, and makes the buffer first if there is none. Returns the first character, or EOF at the
// end of the file (sets _IOEOF) or on failure (sets _IOERR). A stream that is not open, or that only stands for memory (_IOSTRG), gives
// EOF without a flag. If fseek has made the buffer a small one, the first successful fill restores its full size for later reads.
// @retail 0x325e51
extern "C" int __cdecl _filbuf(FILE *stream)
{
	if (!IN_USE(stream) || (stream->_flag & _IOSTRG))
		return EOF;
	if (stream->_flag & _IOWRT)
	{
		stream->_flag |= _IOERR;
		return EOF;
	}
	stream->_flag |= _IOREAD;
	if (!HAS_BUFFER(stream))
		_getbuf(stream);
	else
		stream->_ptr = stream->_base;
	stream->_cnt = _read(stream->_file, stream->_base, stream->_bufsiz);
	if (stream->_cnt == 0 || stream->_cnt == -1)
	{
		stream->_flag |= stream->_cnt ? _IOERR : _IOEOF;
		stream->_cnt = 0;
		return EOF;
	}
	if (!(stream->_flag & (_IOWRT | _IORW)) && (FILE_FLAGS(stream->_file) & (_file_text | _file_at_end)) == (_file_text | _file_at_end))
		stream->_flag |= _stream_ends_with_mark;
	if (stream->_bufsiz == k_small_buffer_size && (stream->_flag & _IOMYBUF) && !(stream->_flag & _stream_chosen_size))
		stream->_bufsiz = k_buffer_size;
	stream->_cnt--;
	return *(unsigned char *)stream->_ptr++;
}

// The beginning of _flsbuf and _flswbuf makes a buffer if needed, except for stdout and stderr on the console. It sets `size`
// and `written` to 0. Returns `failure` from the function (sets _IOERR) if the stream cannot be written to: if it is for reading only, if
// it stands for memory, or if it is for both and was read last, but not up to the end of the file.
#define BEGIN_WRITING(stream, file, failure) \
	if (!(stream->_flag & (_IOWRT | _IORW)) || (stream->_flag & _IOSTRG)) \
	{ \
		stream->_flag |= _IOERR; \
		return failure; \
	} \
	if (stream->_flag & _IOREAD) \
	{ \
		stream->_cnt = 0; \
		if (stream->_flag & _IOEOF) \
		{ \
			stream->_ptr = stream->_base; \
			stream->_flag &= ~_IOREAD; \
		} \
		else \
		{ \
			stream->_flag |= _IOERR; \
			return failure; \
		} \
	} \
	stream->_flag |= _IOWRT; \
	stream->_flag &= ~_IOEOF; \
	written = size = stream->_cnt = 0; \
	if (!HAS_BUFFER(stream)) \
	{ \
		if (!((stream == stdout || stream == stderr) && _isatty(file))) \
			_getbuf(stream); \
	}

// Writes what is in the buffer of a stream, `size` bytes; that is 0 if the buffer is new. The buffer is empty then, but for the first
// `reserved` bytes, in which the caller puts its character.
#define WRITE_BUFFER(stream, file, reserved) \
	size = stream->_ptr - stream->_base; \
	stream->_ptr = stream->_base + reserved; \
	stream->_cnt = stream->_bufsiz - reserved; \
	if (size > 0) \
		written = _write(file, stream->_base, size); \
	else if (FILE_FLAGS(file) & _file_append) \
		_lseek(file, 0, SEEK_END);

// Takes a character from putc when the buffer is full or there is none: writes the buffer, or makes one, and puts the character in as
// the first. On the console stdout and stderr keep any buffer they have. Without a large buffer the character goes straight
// to the file. Returns the character as a number from 0 to 255, or EOF on failure (sets _IOERR).
// @retail 0x322fb1
extern "C" int __cdecl _flsbuf(int c, FILE *stream)
{
	int file = stream->_file;
	int size, written;
	BEGIN_WRITING(stream, file, EOF);
	// writes what is in the buffer, or without one the character itself
	if (HAS_BIG_BUFFER(stream))
	{
		WRITE_BUFFER(stream, file, 1)
		*stream->_base = (char)c;
	}
	else
	{
		size = 1;
		written = _write(file, &c, size);
	}
	if (written != size)
	{
		stream->_flag |= _IOERR;
		return EOF;
	}
	return c & 0xff;
}

// Writes a wide character when the buffer of the stream has no room for it, in the same way as _flsbuf. Returns the character as a number
// from 0 to 65535, or WEOF on failure.
// @retail 0x326391
extern "C" int __cdecl _flswbuf(int c, FILE *stream)
{
	int file = stream->_file;
	int size, written;
	BEGIN_WRITING(stream, file, WEOF);
	if (HAS_BIG_BUFFER(stream))
	{
		WRITE_BUFFER(stream, file, sizeof(wchar_t))
		*(wchar_t *)stream->_base = (wchar_t)c;
	}
	else
	{
		wchar_t text[2];
		text[0] = (wchar_t)c;
		size = sizeof(wchar_t);
		written = _write(file, text, size);
	}
	if (written != size)
	{
		stream->_flag |= _IOERR;
		return WEOF;
	}
	return c & 0xffff;
}

// Writes a wide character to a stream that the caller has locked. Into a text file it goes as the bytes that wctomb makes of it, which
// is one here; elsewhere as it is, 16 bits. Returns the character, or WEOF on failure (errno EILSEQ in a text file for a character above
// 255).
// @retail 0x321e34
extern "C" wchar_t __cdecl _putwc_lk(wchar_t c, FILE *stream)
{
	if (!(stream->_flag & _IOSTRG))
	{
		if (FILE_FLAGS(stream->_file) & _file_text)
		{
			char bytes[MB_LEN_MAX];
			int size = wctomb(bytes, c);
			if (size == -1)
			{
				*_errno() = EILSEQ;
				return WEOF;
			}
			for (int i = 0; i < size; i++)
				if (putc(bytes[i], stream) == EOF)
					return WEOF;
			return c;
		}
	}
	if ((stream->_cnt -= sizeof(wchar_t)) >= 0)
		return *(*(wchar_t **)&stream->_ptr)++ = c;
	return (wchar_t)_flswbuf(c, stream);
}

// Puts a character back into a stream that the caller has locked, so that it is read next. Returns the character as a number from 0 to
// 255. Returns EOF if `c` is EOF, if there is no room in the buffer, if the stream is not for reading, or if the stream has no file and
// the character that is there is another one.
// @retail 0x3262c0
extern "C" int __cdecl _ungetc_lk(int c, FILE *stream)
{
	if (c == EOF || !((stream->_flag & _IOREAD) || ((stream->_flag & _IORW) && !(stream->_flag & _IOWRT))))
		return EOF;
	if (stream->_base == 0)
		_getbuf(stream);
	if (stream->_ptr == stream->_base)
	{
		if (stream->_cnt)
			return EOF;
		stream->_ptr++;
	}
	if (stream->_flag & _IOSTRG)
	{
		if (*--stream->_ptr != (char)c)
		{
			++stream->_ptr;
			return EOF;
		}
	}
	else
		*--stream->_ptr = (char)c;
	stream->_cnt++;
	stream->_flag &= ~_IOEOF;
	stream->_flag |= _IOREAD;
	return c & 0xff;
}

// ---- buffers

// Gives a stream a buffer of 4096 bytes, or the two bytes inside of the stream if there is no memory.
// @retail 0x3264e4
extern "C" void __cdecl _getbuf(FILE *stream)
{
	g_stream_changes++;
	if ((stream->_base = (char *)malloc(k_buffer_size)) != 0)
	{
		stream->_flag |= _IOMYBUF;
		stream->_bufsiz = k_buffer_size;
	}
	else
	{
		stream->_flag |= _IONBF;
		stream->_base = (char *)&stream->_charbuf;
		stream->_bufsiz = k_inner_buffer_size;
	}
	stream->_ptr = stream->_base;
	stream->_cnt = 0;
}

// Frees the buffer of a stream if _getbuf has allocated it (_IOMYBUF).
// @retail 0x32604e
extern "C" void __cdecl _freebuf(FILE *stream)
{
	if (IN_USE(stream) && (stream->_flag & _IOMYBUF))
	{
		free(stream->_base);
		stream->_flag &= ~(_IOMYBUF | _stream_chosen_size);
		stream->_base = stream->_ptr = 0;
		stream->_cnt = 0;
	}
}

// Gives stdout or stderr a buffer for one call of printf, if it is the console and has none. The buffer has 4096 bytes and is kept for
// the next time; without memory it is the two bytes inside of the stream. Returns 1 if the stream has got one: then _ftbuf must
// follow. Else returns 0.
// @retail 0x324e4a
extern "C" int __cdecl _stbuf(FILE *stream)
{
	int index;
	if (!_isatty(stream->_file))
		return 0;
	if (stream == stdout)
		index = 0;
	else if (stream == stderr)
		index = 1;
	else
		return 0;
	g_stream_changes++;
	if (HAS_BUFFER(stream))
		return 0;
	if (g_console_buffers[index] == 0 && (g_console_buffers[index] = (char *)malloc(k_buffer_size)) == 0)
	{
		stream->_ptr = stream->_base = (char *)&stream->_charbuf;
		stream->_cnt = stream->_bufsiz = k_inner_buffer_size;
	}
	else
	{
		stream->_ptr = stream->_base = g_console_buffers[index];
		stream->_cnt = stream->_bufsiz = k_buffer_size;
	}
	stream->_flag |= _IOWRT | _stream_lent_buffer | _stream_printf_buffer;
	return 1;
}

// Writes the buffer that _stbuf has given to a stream, and takes it away again. `buffered` is the result of _stbuf; with 0 nothing
// happens.
// @retail 0x324ed2
extern "C" void __cdecl _ftbuf(int buffered, FILE *stream)
{
	if (buffered)
	{
		if (stream->_flag & _stream_printf_buffer)
		{
			_flush(stream);
			stream->_flag &= ~(_stream_lent_buffer | _stream_printf_buffer);
			stream->_bufsiz = 0;
			stream->_base = stream->_ptr = 0;
		}
	}
}
