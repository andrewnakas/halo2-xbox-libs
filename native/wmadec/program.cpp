// The WMA test driver reads a file and playback steps from tests/test_wmadec.py. Follow main to run_file for the game's
// in-memory decoder. The other modes test disk reads, a packet queue, a header in a ring buffer and individual functions.
// Playback reports metadata and samples. run_without_memory counts outstanding allocations.
#include "message.h"
#include "rounding.h"
#include "compare_values.h"
#include "wmadec_lib.h"
#include "media_objects.h"
#include "title_memory.h"
#include "win32_functions.h"
#include "single_calls.h"
#include <xboxkrnl/xboxkrnl.h>

static uint32_t g_allocations_until_failure;   // Fail the Nth request. Zero disables the countdown.
static uint32_t g_blocks;                      // Outstanding allocations.

#ifdef k_count_decoder_blocks
// The decoder uses ordinary malloc as well as the file object's application allocator.
static uint32_t g_heap_blocks;
extern "C" void *__real_malloc(size_t);
extern "C" void __real_free(void *);

extern "C" void *__wrap_malloc(size_t size)
{
	void *block = __real_malloc(size);
	g_heap_blocks += block != NULL;
	return block;
}

extern "C" void __wrap_free(void *block)
{
	g_heap_blocks -= block != NULL;
	__real_free(block);
}
#endif

// What a port gives. Memory, with zeros if the attributes ask for them:
extern "C" void *XMemAlloc(unsigned long size, unsigned long attributes)
{
	void *block = g_allocations_until_failure != 0 && --g_allocations_until_failure == 0 ? NULL : malloc(size);

	if (block != NULL)
	{
		memset(block, attributes & k_attribute_zero ? 0 : 0xcd, size);
		g_blocks++;
	}
	return block;
}

extern "C" void XMemFree(void *memory, unsigned long)
{
	g_blocks -= memory != NULL;
	free(memory);
}

// Locks, and a pause for other threads. This program has only one thread.
extern "C" void RtlInitializeCriticalSection(RTL_CRITICAL_SECTION *) { }
extern "C" void RtlEnterCriticalSection(RTL_CRITICAL_SECTION *) { }
extern "C" void RtlLeaveCriticalSection(RTL_CRITICAL_SECTION *) { }
extern "C" int SwitchToThread(void) { return 0; }

struct s_file { byte *data; dword size; };

// One file on the disk, for an object that reads from it. Every read counts, and the one with the number g_bad_read fails.
static s_file g_disk;
static dword g_disk_position, g_reads, g_bad_read, g_last_error;
static uint32_t g_closed, g_signals;
#define k_disk ((void *)0x44)             // the handle of the file
#define k_event ((void *)0x48)            // and of every event
#define k_error_of_disk 23                // what the system says of a sector that cannot be read
#define k_waited_too_long 0x102           // what waiting for an event returns after its time

extern "C" unsigned long GetLastError(void) { return g_last_error; }
extern "C" int CloseHandle(void *) { g_closed++; return 1; }
extern "C" int SetEvent(void *) { g_signals++; return 1; }
extern "C" unsigned long WaitForSingleObject(void *, unsigned long) { return g_signals % 3 != 0 ? 0 : k_waited_too_long; }
static void drop_queue(void);
extern "C" void Sleep(unsigned long) { drop_queue(); }          // only whoever waits for the queue to be empty sleeps

extern "C" unsigned long SetFilePointer(void *, long distance, long *, unsigned long)
{
	return g_disk_position = distance;
}

extern "C" int ReadFile(void *, void *to, unsigned long size, unsigned long *done, s_overlapped *overlapped)
{
	if (overlapped != NULL)
		g_disk_position = overlapped->offset;
	*done = g_disk_position < g_disk.size ? MIN(size, g_disk.size - g_disk_position) : 0;
	if (++g_reads == g_bad_read)
	{
		g_last_error = k_error_of_disk;
		return 0;
	}
	memcpy(to, g_disk.data + g_disk_position, *done);
	g_disk_position += *done;
	return overlapped == NULL;            // the bytes are copied now, but an overlapped read reports completion through GetOverlappedResult
}

extern "C" int GetOverlappedResult(void *, s_overlapped *, unsigned long *, int)
{
	return g_reads != g_bad_read;
}

extern "C" unsigned long GetFileSize(void *file, unsigned long *)
{
	g_last_error = ERROR_INVALID_HANDLE;
	return file == k_disk ? g_disk.size : 0xffffffff;
}

// The methods of c_audio_file (src/wmadec/audio_file.cpp) in their order, for whoever has only a pointer to the object.
struct c_sound_file
{
	virtual long __stdcall add_reference() = 0;
	virtual long __stdcall release() = 0;
	virtual HRESULT __stdcall get_info(s_media_info *info) = 0;
	virtual HRESULT __stdcall get_status(dword *status) = 0;
	virtual HRESULT __stdcall add_packet(const s_media_packet *in, const s_media_packet *out) = 0;
	virtual HRESULT __stdcall end_after_packets() = 0;
	virtual HRESULT __stdcall restart() = 0;
	virtual HRESULT __stdcall get_position(long offset, dword origin, dword *position) = 0;
	virtual HRESULT __stdcall get_size(dword *size) = 0;
	virtual void __stdcall do_nothing() = 0;
	virtual HRESULT __stdcall get_description(dword *description) = 0;       // five numbers: s_audio_description
	virtual HRESULT __stdcall get_texts(s_texts *texts) = 0;
	virtual HRESULT __stdcall seek(dword time, dword *out) = 0;
	virtual void __stdcall ignore_number(dword number) = 0;
};

// The fields of c_audio_file, under their names there and in their places.
struct s_sound_file_fields
{
	void *methods;
	dword type, is_discontinuous;
	s_stream_info info;
	s_stream *stream;
	byte *buffer;
	void *unused_allocation;
	dword buffer_position, wanted_position;
	void *callback, *callback_context, *pause_event, *paused_event;
	dword silence_left;
	void *stop_event, *file;
	s_overlapped overlapped;
	dword unused_78;
	RTL_CRITICAL_SECTION lock;
	void *thread;
	long references, total_queued;
	dword buffer_size, unused_a8;
	LIST_ENTRY free_packets, queued_packets;
	dword keep_file, needs_block, is_asynchronous, yield_period;
};
CHECK_SIZE(s_sound_file_fields, 0xcc);

// A packet in the queue of a c_audio_file: s_queued_packet there.
struct s_queued { LIST_ENTRY link; void *owner; s_media_packet packet; };

// The fields of c_memory_reader, which reads from a ring in memory.
struct s_memory_reader_fields
{
	void *methods;
	dword type;
	byte unused_08[0x34 - 8];
	byte *buffer;
	dword position;
	byte unused_3c[0x40 - 0x3c];
	dword flags;
	byte unused_44[0x4c - 0x44];
	dword stream_begin, buffer_size;
	byte unused_54[0x5c - 0x54];
	dword stream_end;
	byte unused_60[0x88 - 0x60];
	dword has_no_spare;
};
CHECK_SIZE(s_memory_reader_fields, 0x8c);

// of the library, but in no header
extern "C" long __stdcall write_samples(s_codec *codec, short *to, short *count, dword unused);
extern "C" void __stdcall drop_samples(s_codec *codec, word *count, word size, byte *to);
extern "C" long __stdcall decoder_read_own_data(byte **data, dword *size, void *context, byte *copy);
extern "C" dword decoder_return_zero(void);
HRESULT __stdcall audio_file_decode(struct c_audio_file *file, const struct s_output_packet *packet);

typedef dword (__stdcall *read_callback)(void *context, dword position, dword size, byte **out);
extern "C" HRESULT __stdcall WmaCreateInMemoryDecoderEx(read_callback callback, void *context, dword yield_period, void *format, c_sound_file **out);

// Points `out` to a part of the file that is in memory. Returns how many of the `size` bytes are there. `out` has to be set in any case.
static dword __stdcall read_file(void *context, dword position, dword size, byte **out)
{
	s_file *file = (s_file *)context;

	if (position > file->size)
		position = file->size;
	*out = file->data + position;
	return MIN(size, file->size - position);
}

#define k_text_size 64                    // bytes of each buffer for a text
#define k_spare 64                        // zeros after the file, which a look over its end finds

// What a case does with a file.
enum
{
	_way_of_the_game,                  // plays it from memory
	_way_from_disk,                    // the object is changed into one that reads from the disk
	_way_with_a_queue,                 // the same, and it only queues the buffers, for a thread that fills them
	_way_of_any_number,                // write arbitrary sample counts, then check decoder helpers
	_way_into_the_header,              // the header is read from a ring in memory, and the parser tells what it keeps of it
	_way_silent_frames,                // count samples and packets for the silent stream test
	_way_ring                          // read only from a ring with a known stream length
};

#define k_queue_size 2                 // records for packets that wait
// Steps. Each submits a buffer, which can stay queued. What is not one of these is a time in milliseconds to go to first.
#define k_step_goes_on 0xffffffff
#define k_step_starts_over 0xfffffffe  // the stream begins from its start again
#define k_step_of_the_thread 0xfffffffd   // the thread works on what waits

// How a file is played, in the order of the message.
struct s_playing
{
	uint32_t way;
	uint32_t bytes;                    // of sound that are wanted at once
	uint32_t buffer_size;              // of the object, for a file on the disk
	uint32_t bad_read;                 // the number of the read that fails, 0 = none
	uint32_t is_kept;                  // the object leaves the file open at its end
};

static s_sound_file_fields *g_queued_file;  // the one with a queue

static void insert_first(LIST_ENTRY *list, LIST_ENTRY *entry)
{
	entry->Flink = list->Flink;
	entry->Blink = list;
	list->Flink->Blink = entry;
	list->Flink = entry;
}

// Takes the first packet out of the queue and gives its record back. With `decodes` its buffer is filled before.
static void end_first_packet(int decodes)
{
	LIST_ENTRY *entry = g_queued_file->queued_packets.Flink;

	if (decodes)
		audio_file_decode((struct c_audio_file *)g_queued_file, (const struct s_output_packet *)&((s_queued *)entry)->packet);
	entry->Blink->Flink = entry->Flink;
	entry->Flink->Blink = entry->Blink;
	insert_first(&g_queued_file->free_packets, entry);
}

static void drop_queue(void)
{
	while (g_queued_file->queued_packets.Flink != &g_queued_file->queued_packets)
		end_first_packet(0);
}

// Has an object that is open read from the disk, where the same file lies.
static void read_from_disk(s_sound_file_fields *object, const s_file *file, const s_playing *playing)
{
	g_disk = *file;
	g_disk_position = g_reads = 0;
	g_bad_read = playing->bad_read;
	object->callback = NULL;
	object->file = k_disk;
	object->keep_file = playing->is_kept;
	object->buffer = (byte *)XMemAlloc(playing->buffer_size, 0);
	object->unused_allocation = XMemAlloc(1, 0);
	object->buffer_size = playing->buffer_size;
}

// Gives an object a queue. The events with which the thread is told to pause come only with the first step for the thread, so that a jump fails before.
static void make_queue(s_sound_file_fields *object, s_queued *records)
{
	int i;

	g_queued_file = object;
	object->is_asynchronous = 1;
	object->thread = object->stop_event = object->overlapped.event = k_event;
	for (i = 0; i < k_queue_size; i++)
		insert_first(&object->free_packets, &records[i].link);
}

// Has the slower function write the samples from now on.
static void write_any_number(s_sound_file_fields *object)
{
	object->stream->decoder->decoder->codec->write_samples = write_samples;
}

// Exercise drop_samples, decoder_read_own_data and decoder_return_zero after playback.
static void check_decoder_helpers(s_sound_file_fields *object, byte *samples, uint32_t bytes)
{
	s_decoder *decoder = object->stream->decoder->decoder;
	s_codec *codec = decoder->codec;
	word size = codec->channel_count * k_bytes_per_sample, count;
	dword own[4] = { 1, 2, 3, 4 }, found_size = 5;
	byte *found = NULL;
	int i;

	codec->samples_to_drop = bytes / size / 3;
	for (i = 0; i < 2; i++)
	{
		count = i == 0 ? codec->samples_to_drop / 2 : bytes / size;           // fewer than are to go, then more
		drop_samples(codec, &count, size, samples);
		put_number(count);
		put_number(codec->samples_to_drop);
	}
	put_block(samples, bytes);
	decoder->data = own;
	decoder->data_size = sizeof(own);
	for (i = 0; i < 3; i++)                                                       // the second time there is nothing left, then there is no decoder
	{
		put_number(decoder_read_own_data(&found, &found_size, i < 2 ? decoder : NULL, NULL));
		put_number(found == (byte *)own);
		put_number(found_size);
	}
	put_number(decoder_return_zero());
}

// What the object says of itself while it plays.
static void ask_object(c_sound_file *sound)
{
	dword status = 7, position = 7, size = 7;

	put_number(sound->add_reference());
	put_number(sound->release());
	put_number(sound->get_status(&status));
	put_number(status);
	put_number(sound->get_status(NULL));
	put_number(sound->get_position(3, 1, &position));
	put_number(position);
	put_number(sound->get_position(0, 0, NULL));
	put_number(sound->get_size(&size));
	put_number(size);
	put_number(sound->end_after_packets());
	sound->do_nothing();
	sound->ignore_number(1);
}

// What the file says about itself.
static void tell_about_file(c_sound_file *sound)
{
	byte texts[5][k_text_size];
	dword description[5];
	s_media_info info;
	s_texts wanted;

	sound->get_info(&info);
	put_block(&info, sizeof(info));
	sound->get_description(description);
	put_block(description, sizeof(description));
	memset(texts, 0, sizeof(texts));
	wanted.title = texts[0], wanted.author = texts[1], wanted.copyright = texts[2], wanted.description = texts[3], wanted.rating = texts[4];
	wanted.title_size = wanted.author_size = wanted.copyright_size = wanted.description_size = wanted.rating_size = k_text_size;
	put_number(sound->get_texts(&wanted));
	put_block(&wanted, 5 * sizeof(short));
	put_block(texts, sizeof(texts));
}

// A buffer and what the object writes besides.
struct s_filled { byte *buffer; unsigned long completed, status; s_media_packet packet; };

// Does the steps, one buffer for each, and tells afterwards what is in the buffers: a thread step fills queued buffers. The last ones may be dropped.
static void play(c_sound_file *sound, const s_playing *playing, const uint32_t *steps, uint32_t step_count)
{
	s_sound_file_fields *object = (s_sound_file_fields *)sound;
	s_filled *filled = (s_filled *)calloc(step_count, sizeof(s_filled));
	uint32_t i;

	for (i = 0; i < step_count; i++)
	{
		s_filled *f = &filled[i];
		dword reached = 0;

		f->buffer = (byte *)calloc(playing->bytes, 1);
		if (playing->way == _way_silent_frames)
			memset(f->buffer, 0xcd, playing->bytes);
		f->packet.data = f->buffer, f->packet.size = playing->bytes, f->packet.completed = &f->completed, f->packet.status = &f->status;
		if (steps[i] == k_step_starts_over)
		{
			put_number(sound->restart());
			if (playing->way == _way_of_any_number)
				write_any_number(object);
		}
		else if (steps[i] == k_step_of_the_thread)
		{
			while (object->queued_packets.Flink != &object->queued_packets)
				end_first_packet(1);
			object->pause_event = object->paused_event = k_event;
		}
		else if (steps[i] != k_step_goes_on)
			put_number(sound->seek(steps[i], &reached));
		put_number(sound->add_packet(NULL, &f->packet));
		put_number(reached);
	}
	if (playing->way == _way_silent_frames)
	{
		put_number(object->stream->packet_count);
		put_number(object->info.packet_size);
		put_number(object->info.first_packet);
		put_number(object->info.last_packet);
		put_number(object->stream->samples_done);
	}
	else if (playing->way != _way_of_the_game)
		ask_object(sound);
	if (playing->way == _way_with_a_queue)
		drop_queue();
	for (i = 0; i < step_count; i++)
	{
		put_number(filled[i].completed);
		put_number(filled[i].status);
		put_block(filled[i].buffer, playing->bytes);
	}
	if (playing->way == _way_of_any_number)
		check_decoder_helpers(object, filled[0].buffer, playing->bytes);
	for (i = 0; i < step_count; i++)
		free(filled[i].buffer);
	free(filled);
}

// Opens the file as the game does, changes the object if the case wants another one, and plays.
static void run_file(s_file *file, const s_playing *playing)
{
	uint32_t step_count;
	uint32_t *steps = (uint32_t *)take_block(&step_count);
	byte format[0x14] = { 0 };
	s_queued records[k_queue_size];
	c_sound_file *sound = NULL;
	HRESULT result = WmaCreateInMemoryDecoderEx(read_file, file, 0, format, &sound);

	g_closed = g_signals = 0;
	put_number(result);
	if (sound != NULL)
	{
		s_sound_file_fields *object = (s_sound_file_fields *)sound;

		put_block(format, sizeof(format));
		if (playing->way == _way_from_disk || playing->way == _way_with_a_queue)
		{
			read_from_disk(object, file, playing);
			if (playing->way == _way_with_a_queue)
				make_queue(object, records);
			put_number(sound->restart());
		}
		else if (playing->way == _way_of_any_number)
			write_any_number(object);
		tell_about_file(sound);
		play(sound, playing, steps, step_count / sizeof(uint32_t));
		put_number(sound->release());
		put_number(g_closed);
		put_number(g_signals);
	}
	free(steps);
}

// Supply one full turn of a ring. The logical stream lasts two turns.
static void read_ring(s_file *file)
{
	s_memory_reader_fields reader = { };
	reader.buffer = file->data;
	reader.buffer_size = file->size;
	reader.has_no_spare = take_number();
	reader.flags = 0x10;
	reader.stream_end = 2 * file->size;
	if (file->size < 32)
		give_up("need a full turn");
	if (!reader.has_no_spare)
		memcpy(file->data + file->size, file->data, 32);
	for (uint32_t left = take_number(); left; left--)
	{
		byte *found = NULL;
		uint32_t at = take_number();
		uint32_t size = take_number();
		uint32_t used = asf_read(NULL, &reader, at, size, &found);
		put_number(reader.position);
		put_block(found, used);
	}
}

// Reads the header from a ring in memory, which holds the whole file, and tells what the parser keeps of it. Then come single reads: for each a position and
// a size, and the answer is how many bytes there are, and where in the ring.
static void run_header(s_file *file)
{
	s_memory_reader_fields reader;
	s_stream *stream = NULL;
	s_stream_info info;
	byte *found;
	uint32_t *reads;
	uint32_t count, i;

	memset(&reader, 0, sizeof(reader));
	memset(&info, 0, sizeof(info));
	reader.buffer = file->data;
	reader.buffer_size = take_number();
	reader.flags = take_number();
	reader.stream_begin = 100;
	reader.stream_end = reader.stream_begin + file->size;
	reader.has_no_spare = take_number();
	reads = (uint32_t *)take_block(&count);
	put_number(asf_create(&stream, &reader));
	put_number(asf_open(stream));
	put_number(asf_get_info(stream, &info));
	put_block(&info, sizeof(info));
	put_block(stream->secret, sizeof(stream->secret));
	put_number(stream->secret_size);
	put_block(stream->protection, sizeof(stream->protection));
	put_block(stream->key_id, sizeof(stream->key_id));
	put_block(stream->extra, stream->extra != NULL ? stream->extra_size : 0);
	put_number(asf_decode_block(stream));
	put_number(asf_close(&stream));
	for (i = 0; i < count / sizeof(uint32_t); i += 2)
	{
		found = file->data;
		put_number(asf_read(NULL, &reader, reads[i], reads[i + 1], &found));
		put_number(found - file->data);
		put_number(reader.position);
	}
	free(reads);
}

// Opens a file while one of the requests for memory is refused, and gives the object back if there is one. Tells how many blocks stay behind.
static void run_without_memory(void)
{
	c_sound_file *sound = NULL;
	byte format[0x14] = { 0 };
	uint32_t refused = take_number(), size;
	s_file file = { take_block(&size), 0 };

#ifdef k_count_decoder_blocks
	uint32_t before = g_heap_blocks;
#endif
	file.size = size - k_spare;
	g_blocks = 0;
	g_allocations_until_failure = refused;
	put_number(WmaCreateInMemoryDecoderEx(read_file, &file, 0, format, &sound));
	g_allocations_until_failure = 0;
	put_number(sound != NULL);
	if (sound != NULL)
		put_number(sound->release());
	put_number(g_blocks);
#ifdef k_count_decoder_blocks
	put_number(g_heap_blocks - before);
#endif
	free(file.data);
}

// Start after the codebook lookup with a spectrum supplied by the test.
static void run_spectrum(void)
{
	s_codec codec = { };
	uint32_t bytes;
	float *lines = (float *)take_block(&bytes);
	long result = -1;

	codec.block_samples = bytes / sizeof(float);
	codec.fourier_transform = fourier_transform_sse;
	put_number(inverse_transform(&codec, lines, 1.0f, &result));
	put_number(result);
	put_block(lines, bytes);
	free(lines);
}

#define k_spectrum 0xfffffffc
#define k_single_call 0xfffffffe        // instead of the size of a file: a call of a single function, see single_calls.h
#define k_without_memory 0xfffffffd     // the same: see run_without_memory

// A case: the size of the file, the file, and what to do with it: a way with its numbers (s_playing) and a list of steps, or _way_into_the_header and what
// run_header takes.
int main()
{
	uint32_t size;

	round_as_the_console();
#ifdef k_count_decoder_blocks
	// Keep the first write from allocating a standard output buffer during the count.
	setvbuf(stdout, NULL, _IONBF, 0);
#endif
	values_read_or_end();
	while (read_number(&size))
	{
		if (size == (uint32_t)k_compare_values)
		{
			compare_values();
			continue;
		}
		if (size == k_spectrum)
		{
			run_spectrum();
			continue;
		}
		if (size == k_single_call)
		{
			call_single();
			continue;
		}
		if (size == k_without_memory)
		{
			run_without_memory();
			continue;
		}
		s_file file = { (byte *)calloc(size + k_spare, 1), size };
		s_playing playing = { };

		if (file.data == NULL || fread(file.data, 1, size, stdin) != size)
			give_up("the file does not come");
		playing.way = take_number();
		if (playing.way == _way_ring)
			read_ring(&file);
		else if (playing.way == _way_into_the_header)
			run_header(&file);
		else
		{
			playing.bytes = take_number();
			playing.buffer_size = take_number();
			playing.bad_read = take_number();
			playing.is_kept = take_number();
			run_file(&file, &playing);
		}
		free(file.data);
	}
	return 0;
}
