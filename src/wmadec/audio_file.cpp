// The audio file object: decodes a stream, which comes from a file or through a callback, into the caller's buffers. Begin with
// WmaCreateInMemoryDecoderEx, at the end, and then c_audio_file::add_packet. The game only uses objects with a callback, and these
// decode at once. The code for files and for a queue of packets (is_asynchronous) is there too, but not the functions that would make
// such objects, nor the thread that would work on the queue.
// @flags /O1 /Oi /Ob1
// @symbol ??_7c_audio_file@@6B@ 0x4171ac
// @symbol ??0c_audio_file@@QAE@XZ 0x387d0f
// @symbol ??1c_audio_file@@QAE@XZ 0x387900
// @symbol ??_Gc_audio_file@@QAEPAXI@Z 0x387a2b
#include "wmadec_lib.h"
#include "atomic_numbers.h"
#include <xboxkrnl/xboxkrnl.h>
#include "layout_checks.h"
#include "media_objects.h"
#pragma warning(disable: 4035)

#define k_samples_at_once    0x800              // the most that is taken from the parser in one call, for each channel
#define k_invalid_size       0xffffffff
#define k_pause_timeout      2000               // ms
#define k_usual_yield_period 1000               // c_audio_file::yield_period
#define k_audio_file_takes_output 2             // from c_audio_file::get_status: there is room for a packet
#define k_reader_is_audio_file 1                // c_audio_file::type, and never c_memory_reader::type
#define k_spare_bytes        32                 // after the end of a c_memory_reader's ring
#define k_stream_size_known  0x10               // c_memory_reader::flags: stream_end - stream_begin is the size of the stream in bytes

// Marks that XMemAlloc and XMemFree get with a piece of memory; they say what it is for.
#define k_object_memory       0x6482a001
#define k_object_memory_freed 0x6482a000
#define k_buffer_memory       0x64820002
#define k_other_memory        0x64820003

// Lists: rings that go through the list itself, so an empty one points to itself.
#define list_initialize(list) ((list)->Flink = (list)->Blink = (list))

// Returns true if the list has no entry.
inline int list_is_empty(LIST_ENTRY *list)
{
	return list->Flink == list;
}

// Takes an entry out of its list. The entry itself keeps its two pointers.
inline void list_remove(LIST_ENTRY *entry)
{
	LIST_ENTRY *next = entry->Flink;
	LIST_ENTRY *previous = entry->Blink;
	previous->Flink = next;
	next->Blink = previous;
}

// Puts an entry in front of all others.
inline void list_insert_first(LIST_ENTRY *list, LIST_ENTRY *entry)
{
	LIST_ENTRY *next = list->Flink;
	entry->Flink = next;
	entry->Blink = list;
	next->Blink = entry;
	list->Flink = entry;
}

// Puts an entry after all others.
inline void list_insert_last(LIST_ENTRY *list, LIST_ENTRY *entry)
{
	LIST_ENTRY *previous = list->Blink;
	entry->Flink = list;
	entry->Blink = previous;
	previous->Flink = entry;
	list->Blink = entry;
}

// A buffer of the caller, for decoded samples. The same record as s_media_packet of media_objects.h, but some pointers have other types here,
// and one is `volatile`, of which docs/STEERED.md says more.
struct s_output_packet            // 0x18 bytes
{
	void *data;
	dword size;                   // 0x4: bytes that it has room for
	dword *volatile completed;    // 0x8: gets the number of bytes that were written; may be null
	HRESULT *status;              // 0xc: gets the result; may be null
	void *context;                // 0x10: here always an event, which is signaled at the end; may be null
	void *time;                   // 0x14: no library uses it
};
CHECK_SIZE(s_output_packet, 0x18);

struct s_wave_format              // the public wave format (WAVEFORMATEX)
{
	word tag;                     // WAVE_FORMAT_PCM
	word channels;
	dword rate;                   // samples per second
	dword bytes_per_second;
	word block_size;              // bytes of one sample of all channels
	word bits;                    // of a sample
	word extra_size;              // bytes that follow; none here
};
CHECK_SIZE(s_wave_format, 0x14);

struct s_audio_description { dword version, rate, channels, duration, bit_rate; };   // samples per second, ms, bits per second
CHECK_SIZE(s_audio_description, 0x14);

// Brings a part of the stream: points `out` to the data at `position`, in bytes from the beginning, and returns how many of the
// `size` bytes are there, 0 for none.
typedef dword (__stdcall *read_callback)(void *context, dword position, dword size, byte **out);

struct c_audio_file;
struct s_queued_packet            // 0x24 bytes
{
	LIST_ENTRY link;              // in free_packets or queued_packets
	c_audio_file *owner;          // 0x8
	s_output_packet packet;              // 0xc
};
CHECK_SIZE(s_queued_packet, 0x24);

// The parser reads from one of two kinds of objects, which `type` tells apart: c_audio_file or this one. Nothing in the executable
// makes one of these; what is known comes from its function `read`.
struct c_memory_reader
{
	void *vtable;
	dword type;                   // 0x4: not k_reader_is_audio_file
	byte unknown_08[0x34 - 8];    // read skips all five unknown ranges.
	byte *buffer;                 // 0x34: a ring
	dword position;               // 0x38: in the stream, where was read last
	byte unknown_3c[0x40 - 0x3c];
	dword flags;                  // 0x40: k_stream_size_known; other bits are not known
	byte unknown_44[0x4c - 0x44];
	dword stream_begin;           // this and stream_end: only their difference is used, the size of the stream; what they count from does not show
	dword buffer_size;            // 0x50: bytes of the ring
	byte unknown_54[0x5c - 0x54];
	dword stream_end;
	byte unknown_60[0x88 - 0x60];
	dword has_no_spare;           // 0x88: 0 = the first k_spare_bytes of the ring are once more after its end

	dword read(dword position, dword size, byte **out);
};
CHECK_SIZE(c_memory_reader, 0x8c);

// The samples per second for each s_stream_info::rate_index.
#define SAMPLE_RATE_CASES \
	case 0: return 48000; \
	case 1: return 44100; \
	case 2: return 32000; \
	case 3: return 22050; \
	case 4: return 16000; \
	case 5: return 11025; \
	case 6: return 8000;

struct c_audio_file               // 0xcc bytes
{
	dword type;                   // 0x4: k_reader_is_audio_file
	dword is_discontinuous;       // 0x8: there was a seek: silence comes first, but only if there is a file
	s_stream_info info;           // 0xc
	s_stream *stream;             // 0x34
	byte *buffer;                 // 0x38: a part of the file
	void *unused_allocation;      // 0x3c: null at construction. The destructor frees it if set.
	dword buffer_position;        // 0x40: where the buffer begins in the file
	dword wanted_position;        // 0x44: where the parser read last; stays 0 with a callback
	read_callback callback;       // 0x48: null = there is a file
	void *callback_context;       // 0x4c
	void *pause_event;            // 0x50: tells the thread to pause, and then to go on
	void *paused_event;           // 0x54: the thread has paused
	dword silence_left;           // 0x58: bytes that fill_with_silence still has to write
	void *stop_event;             // 0x5c: the thread is to end
	void *file;                   // 0x60: INVALID_HANDLE_VALUE with a callback
	s_overlapped overlapped;      // 0x64
	dword field_78;               // set to 0; nothing reads it
	RTL_CRITICAL_SECTION lock;    // 0x7c
	void *thread;                 // 0x98: works on the queue; nothing here makes it
	long references;              // 0x9c
	long total_queued;            // 0xa0: all packets that were ever queued; nothing reads it
	dword buffer_size;            // 0xa4: bytes; 0 with a callback
	dword field_a8;               // set to 0; nothing reads it
	LIST_ENTRY free_packets;      // 0xac: records that are not in use
	LIST_ENTRY queued_packets;    // 0xb4
	dword keep_file;              // 0xbc: the file is not closed at the end
	dword needs_block;            // 0xc0: all samples of the last block have been taken, so the next one must be decoded
	dword is_asynchronous;        // 0xc4: add_packet only queues, and a thread decodes
	dword yield_period;           // 0xc8: audio_file_decode lets other threads run in front of every yield_period-th try to decode a block

	c_audio_file();
	~c_audio_file();
	void *operator new(size_t size) throw() { return XMemAlloc(size, k_object_memory); }      // null if there is no memory: throw() says so
	void operator delete(void *memory) { XMemFree(memory, k_object_memory_freed); }

	virtual long __stdcall add_reference();
	virtual long __stdcall release();
	virtual HRESULT __stdcall get_info(s_media_info *info);
	virtual HRESULT __stdcall get_status(dword *status);
	virtual HRESULT __stdcall add_packet(const s_output_packet *in, const s_output_packet *out);
	virtual HRESULT __stdcall end_after_packets();
	virtual HRESULT __stdcall restart();
	virtual HRESULT __stdcall get_position(long offset, dword origin, dword *position);
	virtual HRESULT __stdcall get_size(dword *size);
	virtual void __stdcall do_nothing();
	virtual HRESULT __stdcall get_description(s_audio_description *description);
	virtual HRESULT __stdcall get_texts(s_texts *texts);
	virtual HRESULT __stdcall seek(dword time, dword *out);
	virtual void __stdcall ignore_number(dword);

	void wait_for_packets();
	HRESULT fill_buffer(void *to, dword size, dword is_asynchronous, dword always);
	// Returns the samples per second that an s_stream_info::rate_index stands for, or 0 if it is none of the seven. The executable has
	// this method and the function audio_file_sample_rate below, which does the same.
	// @symbol ?sample_rate@c_audio_file@@QAEKK@Z 0x387848
	dword sample_rate(dword index)
	{
		switch (index)
		{
		SAMPLE_RATE_CASES
		}
		return 0;
	}
	void fill_with_silence(const s_output_packet *packet);
	dword read(dword position, dword size, byte **out);
	HRESULT open(read_callback callback, void *context, dword yield_period, s_wave_format *format);
};
CHECK_SIZE(c_audio_file, 0xcc);

extern "C" dword g_silence_after_seek;   // ms

// Returns the samples per second that an s_stream_info::rate_index stands for, or 0 if it is none of the seven.
// @retail 0x3873a0
static dword audio_file_sample_rate(dword index)
{
	switch (index)
	{
	SAMPLE_RATE_CASES
	}
	return 0;
}

// Waits until no packet is queued anymore; looks every 5 ms. Only an asynchronous object has packets in the queue.
// @retail 0x3873e4
void c_audio_file::wait_for_packets()
{
	while (!list_is_empty(&queued_packets))
		Sleep(5);
}

// Gives the lock back and leaves c_audio_file::restart, which fails.
#define FAIL_RESTART \
	{ \
		result = E_FAIL; \
		RtlLeaveCriticalSection(&lock); \
		return result; \
	}

// Starts the stream over: waits for the queued packets, reads the beginning of the file into the buffer (not needed with a callback)
// and opens a new parser. Returns 0, E_FAIL if the parser fails for any reason or if the stream is protected, or the error of the
// system if the file cannot be read.
// @retail 0x3873fa
HRESULT __stdcall c_audio_file::restart()
{
	HRESULT result = 0;
	dword read;

	wait_for_packets();
	RtlEnterCriticalSection(&lock);
	buffer_position = 0;
	wanted_position = 0;
	if (callback == 0)
	{
		SetFilePointer(file, 0, 0, 0);
		overlapped.offset = 0;
		overlapped.offset_high = 0;
		int ok = ReadFile(file, buffer, buffer_size, &read, is_asynchronous ? &overlapped : 0);
		if (!ok && !is_asynchronous)
		{
			RtlLeaveCriticalSection(&lock);
			return HRESULT_FROM_WIN32(GetLastError());
		}
		if (is_asynchronous)
		{
			ok = GetOverlappedResult(file, &overlapped, &read, 1);
			if (!ok)
			{
				RtlLeaveCriticalSection(&lock);
				return HRESULT_FROM_WIN32(GetLastError());
			}
		}
	}
	if (asf_create(&stream, this) != 0)
		FAIL_RESTART
	if (asf_open(stream) != 0)
		FAIL_RESTART
	if (asf_get_info(stream, &info) != 0)
		FAIL_RESTART
	if (info.is_protected != 0)
		FAIL_RESTART
	needs_block = 1;
	RtlLeaveCriticalSection(&lock);
	return result;
}

// Fills the caller's buffer with samples, block by block. The number of bytes and the result go where the packet says, and its event is
// signaled; the function itself always returns 0. At the end of the stream there are fewer bytes, and the result is still 0. After an
// error the result is E_FAIL, and the bytes before it count. As in the original the event is signaled before the result is written, so
// that a thread which waits for the event can still find the old result; the game asks neither for the event nor for the result. If
// asf_decode_block returns 0 but brings no samples, because data is not there yet, the loop tries again at once: other threads only get a
// chance in front of every yield_period-th try. If it returns k_asf_wait, for a packet that is not there, that is an error like others.
// @retail 0x387503
HRESULT __stdcall audio_file_decode(c_audio_file *file, const s_output_packet *packet)
{
	dword tries = 0;                              // to decode a block
	HRESULT status = 0;
	dword count = packet->size / (file->info.channels * k_bytes_per_sample);     // samples of each channel, as is `done`
	dword done = 0;
	short *buffer = (short *)packet->data;

	while (done < count)
	{
		if (file->needs_block)
		{
			file->needs_block = 0;
			tries++;
			if (tries % file->yield_period == 0)
				SwitchToThread();
			dword error = asf_decode_block(file->stream);
			if (error != 0)
			{
				if (error != k_asf_end)
					status = E_FAIL;
				break;
			}
		}
		short *to = buffer + file->info.channels * done;
		dword wanted = count - done;
		if (wanted > k_samples_at_once)
			wanted = k_samples_at_once;
		dword got = asf_take_samples(file->stream, to, 0, wanted);
		if (got < wanted)
			file->needs_block = 1;
		done += got;
	}
	if (packet->completed)
		*packet->completed = done * file->info.channels * k_bytes_per_sample;
	if (packet->context)
		SetEvent(packet->context);
	if (packet->status)
		*packet->status = status;
	return 0;
}

// Moves the buffer to the wanted position and reads `size` bytes of the file into `to`, which is the buffer. As long as the wanted
// position lies in the first half of the buffer it does not move, and nothing is read unless `always` is set. Returns 0 or the error
// of the system. An asynchronous read is only begun: its end and its errors are the caller's business.
// @retail 0x3875f3
HRESULT c_audio_file::fill_buffer(void *to, dword size, dword is_asynchronous, dword always)
{
	dword old = buffer_position;
	if (wanted_position <= old || wanted_position - old >= buffer_size >> 1)
		buffer_position = wanted_position;
	if (old != buffer_position || always)
	{
		SetFilePointer(file, buffer_position, 0, 0);
		overlapped.offset = buffer_position;
		// `always` is not needed anymore and gets the number of bytes that were read, which is not looked at
		int ok = ReadFile(file, to, size, &always, is_asynchronous ? &overlapped : 0);
		if (!is_asynchronous && !ok)
			return HRESULT_FROM_WIN32(GetLastError());
	}
	return 0;
}

// Tells the caller how large its buffers should be: 4,096 bytes for each channel, which are 2,048 samples. Returns 0.
// @retail 0x387687
HRESULT __stdcall c_audio_file::get_info(s_media_info *info)
{
	info->input_size = info->lookahead = 0;
	info->kind = k_media_decoder;
	info->output_size = this->info.channels * (k_samples_at_once * k_bytes_per_sample);
	return 0;
}

// Does nothing and returns 0. It has the place of the function of that name in c_media_object (include/media_objects.h).
// @retail 0x3876ab
HRESULT __stdcall c_audio_file::end_after_packets()
{
	return 0;
}

// Gets whether add_packet can take a packet: `status` gets k_audio_file_takes_output, or 0 if the object is asynchronous and all records of
// the queue are in use. `status` may be null. Returns 0.
// @retail 0x3876b0
HRESULT __stdcall c_audio_file::get_status(dword *status)
{
	if (status)
	{
		*status = k_audio_file_takes_output;
		if (is_asynchronous)
		{
			RtlEnterCriticalSection(&lock);
			if (list_is_empty(&free_packets))
				*status = 0;
			RtlLeaveCriticalSection(&lock);
		}
	}
	return 0;
}

// Copies title, author, copyright, description and rating of the stream; asf_get_texts says how. Returns 0, or E_FAIL if they cannot
// be read.
// @retail 0x3876f4
HRESULT __stdcall c_audio_file::get_texts(s_texts *texts)
{
	return asf_get_texts(stream, texts) != 0 ? E_FAIL : 0;
}

// Tells version, samples per second, channels, duration in milliseconds and bits per second of the stream. Returns 0.
// @retail 0x387710
HRESULT __stdcall c_audio_file::get_description(s_audio_description *description)
{
	memset(description, 0, sizeof(*description));
	description->version = info.version;
	description->rate = audio_file_sample_rate(info.rate_index);
	description->channels = info.channels;
	description->duration = info.duration;
	description->bit_rate = info.bit_rate;
	return 0;
}

// Tells the position in the file, in bytes, at which the parser read last. It is always 0 if there is a callback instead of a file.
// `position` may be null. The other two parameters look like those for a move, but nothing is moved. Returns 0.
// @retail 0x38774a
HRESULT __stdcall c_audio_file::get_position(long offset, dword origin, dword *position)
{
	if (position)
		*position = wanted_position;
	return 0;
}

// Goes to about the time `time`, in milliseconds; `out`, which may be null, gets the time that was really reached; asf_seek says what it
// gets if the packet there does not tell its time. An asynchronous object first has its thread pause, for which it waits up to 2 seconds,
// and drops the queued packets. What is left of the last block is still handed out first. If there is a file, silence takes the place of
// the first samples (fill_with_silence). Returns 0, or E_FAIL if there is no stream or if no thread answers. As in the original an error of
// asf_seek is taken for a time: if `restart` has left a stream without a decoder, this returns 0 all the same, and `out` gets 2, which is
// k_asf_bad_argument; the game never seeks.
// @retail 0x387760
HRESULT __stdcall c_audio_file::seek(dword time, dword *out)
{
	if (stream != 0)
	{
		if (is_asynchronous)
		{
			if (pause_event == 0)
				return E_FAIL;
			SetEvent(pause_event);
			if (WaitForSingleObject(paused_event, k_pause_timeout) != 0)
				return E_FAIL;
			while (!list_is_empty(&queued_packets))
			{
				LIST_ENTRY *entry = queued_packets.Flink;
				list_remove(entry);
				list_insert_first(&free_packets, entry);
			}
			SetEvent(pause_event);
		}
		time = asf_seek(stream, time);
		if (out)
			*out = time;
		silence_left = 0;
		is_discontinuous = 1;
		return 0;
	}
	return E_FAIL;
}

// Does nothing. What the number would be for is not known.
// @retail 0x3877fc
void __stdcall c_audio_file::ignore_number(dword)
{
}

// Tells the size of the file in bytes. Returns 0 or the error of the system, which it always is with a callback instead of a file.
// @retail 0x3877ff
HRESULT __stdcall c_audio_file::get_size(dword *size)
{
	HRESULT result = 0;
	*size = GetFileSize(file, 0);
	if (*size == k_invalid_size)
		result = HRESULT_FROM_WIN32(GetLastError());
	return result;
}

// Does nothing.
// @retail 0x387845
void __stdcall c_audio_file::do_nothing()
{
}

// Points `out` to the data at `position` of the stream, which is in a ring of buffer_size bytes. Returns how many of the `size`
// bytes are there in one piece: fewer where the ring ends, unless the spare bytes after its end cover the rest. If the size of the
// stream is known and it ends before the last of the bytes, the result is 0, and `out` stays as it is.
// @retail 0x387899
dword c_memory_reader::read(dword position, dword size, byte **out)
{
	dword offset = position % buffer_size;
	dword count = size;
	if (offset + size > buffer_size + (has_no_spare ? 0 : k_spare_bytes))
		count = buffer_size - offset;
	if ((flags & k_stream_size_known) && position + size > stream_end - stream_begin)
		return 0;
	*out = buffer + offset;
	this->position = position;
	return count;
}

// Waits for the queued packets, has the thread end and waits for it. Then frees the parser and the memory and closes the events, and the
// file too, unless keep_file is set. The handle of the thread stays open, see `release`.
c_audio_file::~c_audio_file()
{
	wait_for_packets();
	if (stop_event)
		SetEvent(stop_event);
	if (thread)
		WaitForSingleObject(thread, INFINITE);
	if (stream)
		asf_close(&stream);
	if (buffer)
		XMemFree(buffer, k_buffer_memory);
	if (unused_allocation)
		XMemFree(unused_allocation, k_other_memory);
	if (file != INVALID_HANDLE_VALUE && !keep_file)
		CloseHandle(file);
	if (stop_event)
		CloseHandle(stop_event);
	if (overlapped.event)
		CloseHandle(overlapped.event);
	if (pause_event)
		CloseHandle(pause_event);
	if (paused_event)
		CloseHandle(paused_event);
}

// Adds a reference and returns their number.
// @retail 0x3879ac
long __stdcall c_audio_file::add_reference()
{
	return increment(&references);
}

// Overwrites the beginning of the caller's buffer with silence; the samples that were there are lost. After a seek
// g_silence_after_seek milliseconds are silent, over several buffers if one is too small. Then is_discontinuous goes back to 0.
// @retail 0x3879ca
void c_audio_file::fill_with_silence(const s_output_packet *packet)
{
	if (silence_left == 0)
		silence_left = sample_rate(info.rate_index) * g_silence_after_seek / 1000 * info.channels * k_bytes_per_sample;
	dword size = silence_left <= packet->size ? silence_left : packet->size;
	memset(packet->data, 0, size);
	silence_left -= size;
	if (silence_left == 0)
		is_discontinuous = 0;
}

// Fills the caller's buffer `out` with samples (audio_file_decode); `in` is not used. A synchronous object does it at once. An error
// in the stream is not returned, it is only in the packet's status; an error of the system in reading the file is returned only if
// it comes in the first read. An asynchronous object only queues the packet and returns 0, or E_OUTOFMEMORY if all records of the
// queue are in use. As in the original the status of a packet becomes E_PENDING only if another packet is waiting already, so that
// whoever asks for the status of the first one finds its old value; nothing in the executable makes an asynchronous object, though.
// @retail 0x387a4b
HRESULT __stdcall c_audio_file::add_packet(const s_output_packet *in, const s_output_packet *out)
{
	HRESULT result = 0;

	if (!is_asynchronous && file == INVALID_HANDLE_VALUE)
		return audio_file_decode(this, out);
	if (is_asynchronous)
	{
		RtlEnterCriticalSection(&lock);
		if (list_is_empty(&free_packets))
		{
			result = E_OUTOFMEMORY;
			RtlLeaveCriticalSection(&lock);
		}
		else
		{
			s_queued_packet *entry = (s_queued_packet *)free_packets.Blink;
			list_remove(&entry->link);
			total_queued++;
			entry->owner = this;
			entry->packet = *out;
			if (!list_is_empty(&queued_packets))
			{
				list_insert_last(&queued_packets, &entry->link);
				RtlLeaveCriticalSection(&lock);
				if (out->status)
					*out->status = E_PENDING;
				return 0;
			}
			list_insert_last(&queued_packets, &entry->link);
			RtlLeaveCriticalSection(&lock);
			return 0;
		}
		return result;
	}
	result = fill_buffer(buffer, buffer_size, 0, 0);       // ahead of the parser, which goes on from where it read last
	if (FAILED(result))
		return result;
	result = audio_file_decode(this, out);
	if (SUCCEEDED(result) && is_discontinuous)
		fill_with_silence(out);
	return result;
}

// Points `out` to `size` bytes at `position` of the stream and returns their number, or 0 on failure. With a callback it hands the call on,
// and the callback may bring fewer. With a file they come out of the buffer, which moves there if they begin outside of it. It fails if
// they are more than the buffer holds, or if they begin in the buffer but reach over its end. As in the original three things go wrong with
// a file, which the game does not use: a request that begins exactly at the end of the buffer fails, though the buffer could move there;
// any failure keeps the lock, so that another thread waits for it forever; and if a synchronous read fails, the old contents of the buffer
// count as the new ones.
// @retail 0x387b41
dword c_audio_file::read(dword position, dword size, byte **out)
{
	dword read;

	if (callback)
		return callback(callback_context, position, size, out);
	RtlEnterCriticalSection(&lock);
	if (size > buffer_size)
		return 0;
	if (size > buffer_position + buffer_size - position)
		return 0;
	if (position < buffer_position || position > buffer_position + buffer_size)
	{
		wanted_position = position;
		fill_buffer(buffer, buffer_size, is_asynchronous, 0);
		if (is_asynchronous && !GetOverlappedResult(file, &overlapped, &read, 1))
		{
			HRESULT_FROM_WIN32(GetLastError());         // the result is dropped
			return 0;
		}
	}
	*out = buffer - buffer_position + position;
	wanted_position = position;
	RtlLeaveCriticalSection(&lock);
	return size;
}

// Describes the samples that come out as a WAVE format: plain samples (PCM) of 16 bits. Returns 0.
// @retail 0x387bff
HRESULT __stdcall audio_file_get_format(c_audio_file *file, s_wave_format *format)
{
	format->tag = WAVE_FORMAT_PCM;
	format->rate = file->sample_rate(file->info.rate_index);
	format->channels = (word)file->info.channels;
	format->extra_size = 0;
	format->block_size = format->channels * k_bytes_per_sample;
	format->bytes_per_second = format->block_size * format->rate;
	format->bits = 16;
	return 0;
}

// Prepares an object that reads through a callback, takes the first reference and opens the stream. `format`, which may be null, gets
// the format of the samples that will come out. Returns what `restart` returns.
// @retail 0x387c46
HRESULT c_audio_file::open(read_callback callback, void *context, dword yield_period, s_wave_format *format)
{
	is_asynchronous = 0;
	buffer_size = 0;
	this->yield_period = yield_period;
	this->callback = callback;
	callback_context = context;
	list_initialize(&free_packets);
	list_initialize(&queued_packets);
	add_reference();
	HRESULT result = restart();
	if (SUCCEEDED(result) && format)
		audio_file_get_format(this, format);
	return result;
}

// Gives back a reference; the last one destroys the object. Returns how many are left. As in the original the destructor waits
// until the object's thread has ended, but does not close its handle; nothing in the executable gives an object a thread, though.
// @retail 0x387cb4
long __stdcall c_audio_file::release()
{
	long count = decrement(&references);
	if (count == 0)
		delete this;
	return count;
}

// Points `out` to `size` bytes at `position` of the stream, from one of the two kinds of readers. Returns how many of them are there,
// 0 for none. The memory belongs to the reader, and the next call may change it.
// @retail 0x387cea
extern "C" dword __stdcall asf_read(s_stream *, void *reader, dword position, dword size, byte **out)
{
	if (((c_memory_reader *)reader)->type == k_reader_is_audio_file)
		return ((c_audio_file *)reader)->read(position, size, out);
	return ((c_memory_reader *)reader)->read(position, size, out);
}

// Makes an object that is not open; `open` comes next.
c_audio_file::c_audio_file()
{
	file = INVALID_HANDLE_VALUE;
	buffer = 0;
	field_a8 = 0;
	unused_allocation = 0;
	is_asynchronous = 0;
	keep_file = 0;
	references = 0;
	total_queued = 0;
	buffer_position = 0;
	wanted_position = 0;
	callback = 0;
	callback_context = 0;
	thread = 0;
	stop_event = 0;
	field_78 = 0;
	is_discontinuous = 0;
	pause_event = 0;
	paused_event = 0;
	silence_left = 0;
	type = k_reader_is_audio_file;
	yield_period = k_usual_yield_period;
	needs_block = 1;
	stream = 0;
	memset(&stream, 0, sizeof(stream));       // once more
	memset(&info, 0, sizeof(info));
	memset(&overlapped, 0, sizeof(overlapped));
	RtlInitializeCriticalSection(&lock);
	list_initialize(&queued_packets);
}

// Makes an audio file object that reads through a callback, and opens the stream. When the object decodes, other threads get a chance to
// run in front of every `yield_period`-th try of a call to decode a block, also if a try brings no samples; 0 stands for 1,000.
// `format`, which may be null, gets the format of the samples. `out` gets the object, which the caller gives back with `release`.
// Returns 0, or E_FAIL without a callback or if the stream cannot be opened; `out` is null then. If there is no memory for the object it
// returns E_OUTOFMEMORY, and `out` stays as it is.
// @retail 0x387db0
HRESULT __stdcall audio_file_create(read_callback callback, void *context, dword yield_period, s_wave_format *format, c_audio_file **out)
{
	if (yield_period == 0)
		yield_period = k_usual_yield_period;
	if (callback == 0)
	{
		*out = 0;
		return E_FAIL;
	}
	c_audio_file *file = new c_audio_file;
	if (file == 0)
		return E_OUTOFMEMORY;
	HRESULT result = file->open(callback, context, yield_period, format);
	if (SUCCEEDED(result))
		*out = file;
	else
	{
		*out = 0;
		file->release();
	}
	return result;
}

// Makes an object that decodes a stream, which the callback hands over piece by piece; the only public entry that the game uses. Parameters
// and results are those of audio_file_create.
// @retail 0x387e31
extern "C" HRESULT __stdcall WmaCreateInMemoryDecoderEx(read_callback callback, void *context, dword yield_period, s_wave_format *format,
	c_audio_file **out)
{
	return audio_file_create(callback, context, yield_period, format, out);
}
