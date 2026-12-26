// The audio file object: reads a compressed stream from a file, from a queue of packets or through a callback,
// decodes it into the caller's buffers, and hands blocks of the stream to the parser.
// @flags /O1 /Oi /Ob1
// @symbol ??_7c_audio_file@@6B@ 0x4171ac
// @symbol ??0c_audio_file@@QAE@XZ 0x387d0f
// @symbol ??1c_audio_file@@QAE@XZ 0x387900
// @symbol ??_Gc_audio_file@@QAEPAXI@Z 0x387a2b
#include "wmadec_lib.h"
#include <xboxkrnl/xboxkrnl.h>
#pragma warning(disable: 4035)

inline long increment(long *value)
{
	__asm
	{
		mov eax, 1
		mov ecx, value
		xadd [ecx], eax
		inc eax
	}
}

inline long decrement(long *value)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, value
		xadd [ecx], eax
		dec eax
	}
}

#define list_initialize(list) ((list)->Flink = (list)->Blink = (list))

inline int list_is_empty(LIST_ENTRY *list)
{
	return list->Flink == list;
}

inline void list_remove(LIST_ENTRY *entry)
{
	LIST_ENTRY *next = entry->Flink;
	LIST_ENTRY *previous = entry->Blink;
	previous->Flink = next;
	next->Blink = previous;
}

inline void list_insert_first(LIST_ENTRY *list, LIST_ENTRY *entry)
{
	LIST_ENTRY *next = list->Flink;
	entry->Flink = next;
	entry->Blink = list;
	next->Blink = entry;
	list->Flink = entry;
}

inline void list_insert_last(LIST_ENTRY *list, LIST_ENTRY *entry)
{
	LIST_ENTRY *previous = list->Blink;
	entry->Flink = list;
	entry->Blink = previous;
	previous->Flink = entry;
	list->Blink = entry;
}

struct s_packet                   // 0x18 bytes: a buffer of the caller
{
	void *buffer;
	dword size;
	dword *volatile completed;    // 0x8
	HRESULT *status;              // 0xc
	void *event;                  // 0x10
	void *time;                   // 0x14
};

struct s_object_info { dword type; dword field_4; dword output_size; dword field_c; };

struct s_wave_format
{
	word tag;
	word channels;
	dword rate;
	dword byte_rate;
	word block_size;
	word bits;
	word extra_size;
};

struct s_audio_description { dword version, rate, channels, duration, bit_rate; };

typedef dword (__stdcall *read_callback)(void *context, dword position, dword size, byte **out);

struct c_audio_file;
struct s_queued_packet            // 0x24 bytes
{
	LIST_ENTRY link;
	c_audio_file *owner;          // 0x8
	s_packet packet;              // 0xc
};

// what the parser reads from; the type tells the two kinds apart
struct c_memory_reader
{
	void *vtable;
	dword type;                   // 0x4: not 1
	byte unknown_08[0x34 - 8];
	byte *buffer;                 // 0x34
	dword position;               // 0x38
	byte unknown_3c[0x40 - 0x3c];
	dword flags;                  // 0x40
	byte unknown_44[0x4c - 0x44];
	dword bytes_read;             // 0x4c
	dword buffer_size;            // 0x50
	byte unknown_54[0x5c - 0x54];
	dword bytes_total;            // 0x5c
	byte unknown_60[0x88 - 0x60];
	dword field_88;

	dword function_387899(dword position, dword size, byte **out);
};

struct c_audio_file               // 0xcc bytes
{
	dword type;                   // 0x4: 1
	dword is_discontinuous;       // 0x8
	s_stream_info info;           // 0xc
	s_stream *stream;             // 0x34
	byte *buffer;                 // 0x38
	void *field_3c;
	dword buffer_position;        // 0x40
	dword wanted_position;        // 0x44
	read_callback callback;       // 0x48
	void *callback_context;       // 0x4c
	void *field_50;
	void *field_54;
	dword silence_left;           // 0x58
	void *field_5c;
	void *file;                   // 0x60
	s_overlapped overlapped;      // 0x64
	dword field_78;
	RTL_CRITICAL_SECTION lock;    // 0x7c
	void *thread;                 // 0x98
	long references;              // 0x9c
	long queued_count;            // 0xa0
	dword buffer_size;            // 0xa4
	dword field_a8;
	LIST_ENTRY free_packets;      // 0xac
	LIST_ENTRY queued_packets;    // 0xb4
	dword keep_file;              // 0xbc
	dword needs_block;            // 0xc0
	dword is_asynchronous;        // 0xc4
	dword yield_period;           // 0xc8

	c_audio_file();
	~c_audio_file();
	void *operator new(unsigned int size) { return function_012280(size, 0x6482a001); }
	void operator delete(void *memory) { function_0122c0(memory, 0x6482a000); }

	virtual long __stdcall function_3879ac();
	virtual long __stdcall function_387cb4();
	virtual HRESULT __stdcall function_387687(s_object_info *info);
	virtual HRESULT __stdcall function_3876b0(dword *status);
	virtual HRESULT __stdcall function_387a4b(const s_packet *in, const s_packet *out);
	virtual HRESULT __stdcall function_3876ab();
	virtual HRESULT __stdcall function_3873fa();
	virtual HRESULT __stdcall function_38774a(long offset, dword origin, dword *position);
	virtual HRESULT __stdcall function_3877ff(dword *size);
	virtual void __stdcall function_387845();
	virtual HRESULT __stdcall function_387710(s_audio_description *description);
	virtual HRESULT __stdcall function_3876f4(s_texts *texts);
	virtual HRESULT __stdcall function_387760(dword time, dword *out);
	virtual void __stdcall function_3877fc(dword);

	void function_3873e4();
	HRESULT function_3875f3(void *to, dword size, dword is_asynchronous, dword always);
	dword function_387848(dword index)
	{
		switch (index)
		{
		case 0: return 48000;
		case 1: return 44100;
		case 2: return 32000;
		case 3: return 22050;
		case 4: return 16000;
		case 5: return 11025;
		case 6: return 8000;
		}
		return 0;
	}
	void function_3879ca(const s_packet *packet);
	dword function_387b41(dword position, dword size, byte **out);
	HRESULT function_387c46(read_callback callback, void *context, dword yield_period, s_wave_format *format);
};

extern "C" extern dword data_3a05d8;

static dword get_rate_3873a0(dword index)
{
	switch (index)
	{
	case 0: return 48000;
	case 1: return 44100;
	case 2: return 32000;
	case 3: return 22050;
	case 4: return 16000;
	case 5: return 11025;
	case 6: return 8000;
	}
	return 0;
}

void c_audio_file::function_3873e4()
{
	while (!list_is_empty(&queued_packets))
		function_2d6426(5);
}

HRESULT __stdcall c_audio_file::function_3873fa()
{
	HRESULT result = 0;
	dword read;

	function_3873e4();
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
	if (function_3880de(&stream, this) != 0)
	{
		result = 0x80004005;
		RtlLeaveCriticalSection(&lock);
		return result;
	}
	if (function_388aa9(stream) != 0)
	{
		result = 0x80004005;
		RtlLeaveCriticalSection(&lock);
		return result;
	}
	if (function_38812a(stream, &info) != 0)
	{
		result = 0x80004005;
		RtlLeaveCriticalSection(&lock);
		return result;
	}
	if (info.is_protected != 0)
	{
		result = 0x80004005;
		RtlLeaveCriticalSection(&lock);
		return result;
	}
	needs_block = 1;
	RtlLeaveCriticalSection(&lock);
	return result;
}

HRESULT __stdcall function_387503(c_audio_file *file, const s_packet *packet)
{
	dword blocks = 0;
	HRESULT status = 0;
	dword count = packet->size / (file->info.channels * 2);
	dword done = 0;
	short *buffer = (short *)packet->buffer;

	while (done < count)
	{
		if (file->needs_block)
		{
			file->needs_block = 0;
			blocks++;
			if (blocks % file->yield_period == 0)
				SwitchToThread();
			dword error = function_388533(file->stream);
			if (error != 0)
			{
				if (error != 6)
					status = 0x80004005;
				break;
			}
		}
		short *to = buffer + file->info.channels * done;
		dword wanted = count - done;
		if (wanted > 0x800)
			wanted = 0x800;
		dword got = function_3886b0(file->stream, to, 0, wanted);
		if (got < wanted)
			file->needs_block = 1;
		done += got;
	}
	if (packet->completed)
		*packet->completed = done * file->info.channels * 2;
	if (packet->event)
		function_2d61cb(packet->event);
	if (packet->status)
		*packet->status = status;
	return 0;
}

HRESULT c_audio_file::function_3875f3(void *to, dword size, dword is_asynchronous, dword always)
{
	dword old = buffer_position;
	if (wanted_position <= old || wanted_position - old >= buffer_size >> 1)
		buffer_position = wanted_position;
	if (old != buffer_position || always)
	{
		SetFilePointer(file, buffer_position, 0, 0);
		overlapped.offset = buffer_position;
		int ok = ReadFile(file, to, size, &always, is_asynchronous ? &overlapped : 0);
		if (!is_asynchronous && !ok)
			return HRESULT_FROM_WIN32(GetLastError());
	}
	return 0;
}

HRESULT __stdcall c_audio_file::function_387687(s_object_info *info)
{
	info->field_4 = info->field_c = 0;
	info->type = 3;
	info->output_size = this->info.channels << 12;
	return 0;
}

HRESULT __stdcall c_audio_file::function_3876ab()
{
	return 0;
}

HRESULT __stdcall c_audio_file::function_3876b0(dword *status)
{
	if (status)
	{
		*status = 2;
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

HRESULT __stdcall c_audio_file::function_3876f4(s_texts *texts)
{
	return function_388205(stream, texts) != 0 ? 0x80004005 : 0;
}

HRESULT __stdcall c_audio_file::function_387710(s_audio_description *description)
{
	memset(description, 0, sizeof(*description));
	description->version = info.version;
	description->rate = get_rate_3873a0(info.rate_index);
	description->channels = info.channels;
	description->duration = info.duration;
	description->bit_rate = info.bit_rate;
	return 0;
}

HRESULT __stdcall c_audio_file::function_38774a(long offset, dword origin, dword *position)
{
	if (position)
		*position = wanted_position;
	return 0;
}

HRESULT __stdcall c_audio_file::function_387760(dword time, dword *out)
{
	if (stream != 0)
	{
		if (is_asynchronous)
		{
			if (field_50 == 0)
				return 0x80004005;
			function_2d61cb(field_50);
			if (WaitForSingleObject(field_54, 2000) != 0)
				return 0x80004005;
			while (!list_is_empty(&queued_packets))
			{
				LIST_ENTRY *entry = queued_packets.Flink;
				list_remove(entry);
				list_insert_first(&free_packets, entry);
			}
			function_2d61cb(field_50);
		}
		time = function_388463(stream, time);
		if (out)
			*out = time;
		silence_left = 0;
		is_discontinuous = 1;
		return 0;
	}
	return 0x80004005;
}

void __stdcall c_audio_file::function_3877fc(dword)
{
}

HRESULT __stdcall c_audio_file::function_3877ff(dword *size)
{
	HRESULT result = 0;
	*size = GetFileSize(file, 0);
	if (*size == 0xffffffff)
		result = HRESULT_FROM_WIN32(GetLastError());
	return result;
}

void __stdcall c_audio_file::function_387845()
{
}

dword c_memory_reader::function_387899(dword position, dword size, byte **out)
{
	dword offset = position % buffer_size;
	dword count = size;
	if (offset + size > buffer_size + (field_88 ? 0 : 32))
		count = buffer_size - offset;
	if ((flags & 0x10) && position + size > bytes_total - bytes_read)
		return 0;
	*out = buffer + offset;
	this->position = position;
	return count;
}

c_audio_file::~c_audio_file()
{
	function_3873e4();
	if (field_5c)
		function_2d61cb(field_5c);
	if (thread)
		WaitForSingleObject(thread, 0xffffffff);
	if (stream)
		function_387ff7(&stream);
	if (buffer)
		function_0122c0(buffer, 0x64820002);
	if (field_3c)
		function_0122c0(field_3c, 0x64820003);
	if (file != (void *)0xffffffff && !keep_file)
		CloseHandle(file);
	if (field_5c)
		CloseHandle(field_5c);
	if (overlapped.event)
		CloseHandle(overlapped.event);
	if (field_50)
		CloseHandle(field_50);
	if (field_54)
		CloseHandle(field_54);
}

long __stdcall c_audio_file::function_3879ac()
{
	return increment(&references);
}

void c_audio_file::function_3879ca(const s_packet *packet)
{
	if (silence_left == 0)
		silence_left = function_387848(info.rate_index) * data_3a05d8 / 1000 * info.channels * 2;
	dword size = silence_left <= packet->size ? silence_left : packet->size;
	memset(packet->buffer, 0, size);
	silence_left -= size;
	if (silence_left == 0)
		is_discontinuous = 0;
}

HRESULT __stdcall c_audio_file::function_387a4b(const s_packet *in, const s_packet *out)
{
	HRESULT result = 0;

	if (!is_asynchronous && file == (void *)0xffffffff)
		return function_387503(this, out);
	if (is_asynchronous)
	{
		RtlEnterCriticalSection(&lock);
		if (list_is_empty(&free_packets))
		{
			result = 0x8007000e;
			RtlLeaveCriticalSection(&lock);
		}
		else
		{
			s_queued_packet *entry = (s_queued_packet *)free_packets.Blink;
			list_remove(&entry->link);
			queued_count++;
			entry->owner = this;
			entry->packet = *out;
			if (!list_is_empty(&queued_packets))
			{
				list_insert_last(&queued_packets, &entry->link);
				RtlLeaveCriticalSection(&lock);
				if (out->status)
					*out->status = 0x8000000a;
				return 0;
			}
			list_insert_last(&queued_packets, &entry->link);
			RtlLeaveCriticalSection(&lock);
			return 0;
		}
		return result;
	}
	result = function_3875f3(buffer, buffer_size, 0, 0);
	if (FAILED(result))
		return result;
	result = function_387503(this, out);
	if (SUCCEEDED(result) && is_discontinuous)
		function_3879ca(out);
	return result;
}

dword c_audio_file::function_387b41(dword position, dword size, byte **out)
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
		function_3875f3(buffer, buffer_size, is_asynchronous, 0);
		if (is_asynchronous && !GetOverlappedResult(file, &overlapped, &read, 1))
		{
			HRESULT_FROM_WIN32(GetLastError());
			return 0;
		}
	}
	*out = buffer - buffer_position + position;
	wanted_position = position;
	RtlLeaveCriticalSection(&lock);
	return size;
}

HRESULT __stdcall function_387bff(c_audio_file *file, s_wave_format *format)
{
	format->tag = 1;
	format->rate = file->function_387848(file->info.rate_index);
	format->channels = (word)file->info.channels;
	format->extra_size = 0;
	format->block_size = format->channels * 2;
	format->byte_rate = format->block_size * format->rate;
	format->bits = 16;
	return 0;
}

HRESULT c_audio_file::function_387c46(read_callback callback, void *context, dword yield_period, s_wave_format *format)
{
	is_asynchronous = 0;
	buffer_size = 0;
	this->yield_period = yield_period;
	this->callback = callback;
	callback_context = context;
	list_initialize(&free_packets);
	list_initialize(&queued_packets);
	function_3879ac();
	HRESULT result = function_3873fa();
	if (SUCCEEDED(result) && format)
		function_387bff(this, format);
	return result;
}

long __stdcall c_audio_file::function_387cb4()
{
	long count = decrement(&references);
	if (count == 0)
		delete this;
	return count;
}

extern "C" dword __stdcall function_387cea(s_stream *, void *reader, dword position, dword size, byte **out)
{
	if (((c_memory_reader *)reader)->type == 1)
		return ((c_audio_file *)reader)->function_387b41(position, size, out);
	return ((c_memory_reader *)reader)->function_387899(position, size, out);
}

c_audio_file::c_audio_file()
{
	file = (void *)0xffffffff;
	buffer = 0;
	field_a8 = 0;
	field_3c = 0;
	is_asynchronous = 0;
	keep_file = 0;
	references = 0;
	queued_count = 0;
	buffer_position = 0;
	wanted_position = 0;
	callback = 0;
	callback_context = 0;
	thread = 0;
	field_5c = 0;
	field_78 = 0;
	is_discontinuous = 0;
	field_50 = 0;
	field_54 = 0;
	silence_left = 0;
	type = 1;
	yield_period = 1000;
	needs_block = 1;
	stream = 0;
	memset(&stream, 0, sizeof(stream));
	memset(&info, 0, sizeof(info));
	memset(&overlapped, 0, sizeof(overlapped));
	RtlInitializeCriticalSection(&lock);
	list_initialize(&queued_packets);
}

HRESULT __stdcall function_387db0(read_callback callback, void *context, dword yield_period, s_wave_format *format, c_audio_file **out)
{
	if (yield_period == 0)
		yield_period = 1000;
	if (callback == 0)
	{
		*out = 0;
		return 0x80004005;
	}
	c_audio_file *file = new c_audio_file;
	if (file == 0)
		return 0x8007000e;
	HRESULT result = file->function_387c46(callback, context, yield_period, format);
	if (SUCCEEDED(result))
		*out = file;
	else
	{
		*out = 0;
		file->function_387cb4();
	}
	return result;
}

HRESULT __stdcall function_387e31(read_callback callback, void *context, dword yield_period, s_wave_format *format, c_audio_file **out)
{
	return function_387db0(callback, context, yield_period, format, out);
}
