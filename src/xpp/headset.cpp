// The headset: attaching, opening and closing, streams of voice. A headset has two devices in one, a microphone and an earphone; each is a
// c_communicator. Begin with headset_open. The title then hands over packets with c_communicator::queue_packet. A packet's way has two
// halves: fill_transfers cuts the waiting packets into transfers of up to 8 ms for the isochronous endpoint, and
// headset_voice_transfer_done takes them back, returns the packets that are through and calls fill_transfers again.
// headset_attach and headset_detach are called when a headset is put in or taken out.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "xpp_lib.h"

extern word g_earphones_left;            // how many may still be opened
extern word g_microphones_left;
extern s_voice_stream *g_free_voice_streams;
extern byte g_headset_rates[4];          // the rate of each headset
extern byte g_headset_open_counts[4];    // how many directions of it are open
extern byte g_microphone_type[], g_earphone_type[], g_wide_microphone_type[];   // public types
extern s_need g_communicator_need;
extern long g_communicators_started;
struct s_voice_rate { word hertz; signed char frame_size; signed char period; };   // as in s_voice_stream

#define RATE_COUNT 8
#define RATE_16000 2                    // places in g_voice_rates
#define RATE_NONE RATE_COUNT            // not one of the eight
#define RATES_ORDINARY 0x1f             // one bit for each rate: 8000, 11025, 16000, 22050, 24000
#define RATES_WIDE 0xb5                 // 8000, 16000, 24000, 32000, 48000
extern const s_voice_rate g_voice_rates[RATE_COUNT];

#define HEADSETS 4                      // one for each port of the console
#define FRAMES_PER_TRANSFER 8           // a frame of a transfer is a millisecond of voice
#define SHORTEST_PACKET 10              // ms
#define IDLE_1 1                        // s_voice_stream::idle
#define IDLE_2 2
#define SAMPLE_BYTES 2
#define TYPE_INDEX_MICROPHONE 0         // places of the public types in the table of the driver
#define TYPE_INDEX_EARPHONE 1
#define TYPE_INDEX_WIDE_MICROPHONE 2

// Requests of the headset itself: number 3, the index says which setting.
#define HEADSET_SET 3
#define SETTING_RATE 0
#define SETTING_OPTION 1
#define SETTING_RATE_VALUE 0x100        // and the place in g_voice_rates

#define HEADSET_NOT_CONNECTED HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)

// c_communicator::get_info, first number: which way the packets go
#define INFO_GIVES_PACKETS 9            // a microphone
#define INFO_TAKES_PACKETS 5            // an earphone
// c_communicator::get_status
#define CAN_TAKE_PACKET 1
#define CAN_GIVE_PACKET 2

// The status of a packet of an isochronous transfer (OHCI): the condition above, the number of bytes below.
#define PACKET_CONDITION 0xf000
#define PACKET_DATA_OVERRUN (CONDITION_DATA_OVERRUN << 12)
#define PACKET_DATA_UNDERRUN (CONDITION_DATA_UNDERRUN << 12)
#define PACKET_BYTES 0xfff

// in dsound: tell the title that a packet was taken, and that it is through
void __stdcall sound_packet_begin(const s_media_packet *packet);
void __stdcall sound_packet_finish(const s_media_packet *packet, dword done, void *callback, void *context, dword status);

inline long increment(long *number)
{
	__asm
	{
		mov eax, 1
		mov ecx, number
		xadd [ecx], eax
		inc eax
	}
}

struct s_short_request            // 0x1c bytes: for the isochronous endpoints
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word unknown_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	union
	{
		struct { byte address; byte number; word packet_size; word repeat; } open;    // 0x14
		struct { dword frame; dword at_once; } start;
		struct { byte delay; s_isochronous_buffer *buffer; } attach;
	};
};

#define SET_SHORT(r, function_) \
	((r)->size = sizeof(s_short_request), (r)->function = (function_), (r)->done = 0, (r)->context = 0)

// Takes one of the two transfers that is not under way; 0 if both are.
__forceinline s_voice_transfer *idle_transfer(c_communicator *communicator)
{
	if (communicator->stream->idle & IDLE_1)
	{
		communicator->stream->idle &= ~IDLE_1;
		return &communicator->stream->transfers[0];
	}
	if (communicator->stream->idle & IDLE_2)
	{
		communicator->stream->idle &= ~IDLE_2;
		return &communicator->stream->transfers[1];
	}
	return 0;
}

void __stdcall headset_voice_transfer_done(void *result, void *context);

// volatile only for the compiler (docs/STEERED.md)
struct s_isochronous_result { dword condition; dword count; volatile word status[8]; };

struct s_wave_format { word format; word channels; dword samples_per_second; };

inline long decrement(long *number)
{
	__asm
	{
		mov eax, 0xffffffff
		mov ecx, number
		xadd [ecx], eax
		dec eax
	}
}

// @symbol _$E1 0x41130f
// @symbol _$E3 0x41133f
c_communicator g_microphones[HEADSETS];
c_communicator g_earphones[HEADSETS];

// Makes the list of free voice streams, one for each communicator that may be open. It does not check whether it got the memory.
// @retail 0x4096f6
void __stdcall headset_allocate_voice_streams(dword inputs, dword outputs)
{
	s_voice_stream *streams;
	dword count = inputs + outputs;
	if (count)
		streams = (s_voice_stream *)ExAllocatePoolWithTag(count * sizeof(s_voice_stream), 'kwah');
	g_free_voice_streams = 0;
	for (dword i = 0; i < count; i++)
	{
		streams[i].next = g_free_voice_streams;
		g_free_voice_streams = &streams[i];
	}
	g_microphones_left = (word)inputs;
	memset(&g_headset_open_counts, 0, sizeof(g_headset_open_counts));
	g_earphones_left = (word)outputs;
}

// Driver start of the headsets: at most four microphones, ordinary and wide ones together, and four earphones. It is the driver of two
// classes and is called for both; the second call does nothing.
// @retail 0x40975d
void __stdcall headset_start(c_needs *needs)
{
	if (g_communicators_started)
		return;
	g_communicators_started = 1;
	dword inputs, outputs;
	if (needs->no_preallocation())
		inputs = outputs = HEADSETS;
	else
	{
		dword both = needs->preallocated_count(g_wide_microphone_type);
		inputs = needs->preallocated_count(g_microphone_type);
		outputs = needs->preallocated_count(g_earphone_type);
		inputs += both;
		if (inputs > HEADSETS)
			inputs = HEADSETS;
		if (outputs > HEADSETS)
			outputs = HEADSETS;
	}
	g_communicator_need.count = (byte)inputs;
	needs->add_need(&g_communicator_need);
	g_communicator_need.count = (byte)outputs;
	needs->add_need(&g_communicator_need);
	headset_allocate_voice_streams(inputs, outputs);
}

// Driver attach: an interface of a headset, either the microphone or the earphone, whichever isochronous endpoint it has. Refuses unknown
// subclasses, a wide earphone, and what sits in the second socket of a controller.
// @retail 0x4104a8
void __stdcall headset_attach(c_node *node)
{
	dword port = node->get_slot();
	if (port < SLOT_SECOND_SOCKET)
	{
		dword wide;
		s_interface_descriptor *descriptor = (s_interface_descriptor *)node->get_interface_descriptor();
		if (descriptor->subclass == 0)
			wide = 0;
		else if (descriptor->subclass == 1)
			wide = 1;
		else
		{
			node->attach_done(USB_NOT_SUPPORTED);
			return;
		}
		c_communicator *communicator;
		s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)node->find_endpoint(ENDPOINT_ISOCHRONOUS, 1, 0);
		if (endpoint != 0)
		{
			communicator = &g_microphones[port];
			communicator->wide = (byte)wide;
			communicator->input = 1;
		}
		else
		{
			endpoint = (s_endpoint_descriptor *)node->find_endpoint(ENDPOINT_ISOCHRONOUS, 0, 0);
			if (endpoint == 0 || wide)
			{
				node->attach_done(USB_NOT_SUPPORTED);
				return;
			}
			communicator = &g_earphones[port];
			communicator->input = 0;
		}
		communicator->connected = 1;
		node->set_extension(communicator);
		communicator->node = node;
		communicator->number = endpoint->address;
		communicator->packet_size = endpoint->packet_size;
		node->set_type_index(communicator->input ? wide ? TYPE_INDEX_WIDE_MICROPHONE : TYPE_INDEX_MICROPHONE : TYPE_INDEX_EARPHONE);
		node->attach_done(0);
	}
	else
		node->attach_done(USB_NOT_SUPPORTED);
}

// One more user; returns their number.
// @retail 0x41058f
dword __stdcall c_communicator::add_reference()
{
	return increment(&references);
}

// Whether the packets come from the communicator or go to it, and the bytes of the smallest packet, 10 ms: info[1] for one that takes
// packets, info[2] for one that gives them. It must be open.
// @retail 0x4105ab
long __stdcall c_communicator::get_info(dword *info)
{
	if (input)
	{
		info[0] = INFO_GIVES_PACKETS;
		info[2] = stream->frame_size * SHORTEST_PACKET;
		info[1] = 0;
	}
	else
	{
		info[0] = INFO_TAKES_PACKETS;
		info[1] = stream->frame_size * SHORTEST_PACKET;
		info[2] = 0;
	}
	info[3] = 0;
	return 0;
}

// A method that communicators do not have.
// @retail 0x4105f6
long __stdcall c_communicator::not_supported()
{
	return E_NOTIMPL;
}

// A method that has nothing to do here; succeeds.
// @retail 0x4105fe
long __stdcall c_communicator::do_nothing()
{
	return 0;
}

// Whether another packet can be queued: CAN_GIVE_PACKET for a microphone, CAN_TAKE_PACKET for an earphone, 0 if the queue is full or the
// headset is gone.
// @retail 0x410603
long __stdcall c_communicator::get_status(dword *status)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (open && stream->free.first != 0)
		*status = input ? CAN_GIVE_PACKET : CAN_TAKE_PACKET;
	else
		*status = 0;
	KfLowerIrql(irql);
	return 0;
}

// Tells the headset a setting. `irql` is what the caller had before he raised it: waiting for the answer needs that. The headset may be
// taken out meanwhile; headset_detach has then left the removal to this function.
// SEND_SETTING leaves the function that uses it with an error if the headset is not there. (A macro for that reason.)
#define SEND_SETTING(value, setting, after) \
	if (!connected) \
		return HEADSET_NOT_CONNECTED; \
	s_request request; \
	SET_OPEN_CONTROL(&request); \
	long status = node->send_request(&request); \
	if (status >= 0) \
	{ \
		busy = 1; \
		KfLowerIrql(irql); \
		SET_CONTROL(&request, 0, 0, 0, 0, 0, 0, SETUP_VENDOR | SETUP_INTERFACE, HEADSET_SET, value, setting, 0); \
		status = node->send_request(&request); \
		SET_CLOSE_CONTROL(&request, 0, 0); \
		node->send_request(&request); \
		KeRaiseIrqlToDpcLevel(); \
		flags &= ~(COMMUNICATOR_USED | COMMUNICATOR_BUSY); \
		if (removed) \
		{ \
			node->set_extension(0); \
			node->detach_done(); \
			removed = 0; \
			node = 0; \
			return HEADSET_NOT_CONNECTED; \
		} \
		after \
	} \
	return HRESULT_FROM_WIN32(usb_win32_error(status));

// Tells the headset its sample rate, a place in g_voice_rates. If the headset refuses 16000 Hz, that is no error.
// @retail 0x410646
long c_communicator::set_rate(byte rate, KIRQL irql)
{
	SEND_SETTING(SETTING_RATE_VALUE | rate, SETTING_RATE, if (rate == RATE_16000) status = 0;)
}

// Changes setting 1 of the headset; what the setting means does not show here. Opening a headset sets it to 0.
// @retail 0x410755
long c_communicator::set_option(byte value, KIRQL irql)
{
	SEND_SETTING(value, SETTING_OPTION, )
}

// Puts a packet at the end of a list.
// @retail 0x41085a
void s_packet_list::append(s_packet_entry *entry)
{
	entry->next = 0;
	if (last != 0)
		last->next = entry;
	else
		first = entry;
	last = entry;
}

// Takes the first packet out of a list; 0 if it is empty.
// @retail 0x410876
s_packet_entry *s_packet_list::take_first()
{
	s_packet_entry *entry = first;
	if (entry != 0)
	{
		first = entry->next;
		if (first == 0)
			last = 0;
		return entry;
	}
	return 0;
}

// Takes a voice stream with places for `count` packets, opens the isochronous endpoint and starts it at once; without packets it gives
// nothing to the controller. If memory or the endpoint fails, the stream is given back. There must be a free one: that is not checked
// here, headset_create has counted them.
// @retail 0x41088c
long c_communicator::open_stream(dword count, dword rate)
{
	dword size = count * sizeof(s_packet_entry);
	s_packet_entry *entries = (s_packet_entry *)ExAllocatePoolWithTag(size, 'kwah');
	if (entries == 0)
		return HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY);
	memset(entries, 0, size);
	s_voice_stream *opened = g_free_voice_streams;
	g_free_voice_streams = opened->next;
	memset(opened, 0, sizeof(*opened));
	opened->entries = entries;
	for (dword i = 0; i < count; i++)
		opened->free.append(&entries[i]);
	opened->frame_size = g_voice_rates[rate].frame_size;
	opened->period = g_voice_rates[rate].period;
	opened->idle = IDLE_1 | IDLE_2;
	opened->transfers[0].owner = opened->transfers[1].owner = this;
	opened->transfers[0].bit = IDLE_1;
	opened->transfers[1].bit = IDLE_2;
	s_short_request request;
	SET_SHORT(&request, USB_OPEN_ISOCHRONOUS);
	request.open.number = number;
	request.open.packet_size = packet_size;
	request.open.repeat = 0;
	long status = node->send_request((s_request *)&request);
	if (status < 0)
	{
		ExFreePool(entries);
		opened->next = g_free_voice_streams;
		g_free_voice_streams = opened;
		return HRESULT_FROM_WIN32(usb_win32_error(status));
	}
	opened->endpoint = request.endpoint;
	s_short_request start;
	SET_SHORT(&start, USB_START);
	start.endpoint = opened->endpoint;
	start.start.frame = 0;
	start.start.at_once = 1;
	node->send_request((s_request *)&start);
	stream = opened;
	return 0;
}

// Hands the waiting packets to the controller, up to FRAMES_PER_TRANSFER ms in each transfer, as long as there are packets and one of the
// two transfers is idle. A transfer has data of one packet; a frame at its end that goes on in the next packet makes it go through the
// block of the stream. If there is no next packet, an earphone gets silence for the rest of the frame.
// @retail 0x4109de
void c_communicator::fill_transfers()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_isochronous_buffer buffer;
	s_voice_transfer *transfer = 0;       // as in idle_transfer; with a call of it here the code is not the same
	if (stream->idle & IDLE_1)
	{
		stream->idle &= ~IDLE_1;
		transfer = &stream->transfers[0];
	}
	else if (stream->idle & IDLE_2)
	{
		stream->idle &= ~IDLE_2;
		transfer = &stream->transfers[1];
	}
	buffer.done = headset_voice_transfer_done;
	while (transfer != 0)
	{
		s_packet_entry *packet = stream->waiting.first;
		if (packet == 0)
		{
			stream->idle |= transfer->bit;
			break;
		}
		transfer->packet = packet;
		transfer->data = packet->data;
		transfer->length = 0;
		// The sizes of the frames, until the packet or the transfer is full. One frame in `period` has a sample more.
		long i = 0;
		transfer->phase = stream->phase;
		transfer->split = 0;
		transfer->last = 0;
		do
		{
			buffer.lengths[i] = stream->frame_size;
			if (stream->period)
			{
				stream->phase++;
				if (stream->phase == stream->period)
				{
					buffer.lengths[i] += SAMPLE_BYTES;
					stream->phase = 0;
				}
			}
			transfer->length += buffer.lengths[i];
			if (transfer->length > packet->size)
			{
				stream->rest = transfer->length - packet->size;
				transfer->length = packet->size;
				transfer->split = 1;
				if (!input)
					memcpy(stream->block, packet->data, transfer->length);
			}
			i++;
			if (transfer->length == packet->size)
			{
				transfer->last = 1;
				break;
			}
		}
		while (i < FRAMES_PER_TRANSFER);
		// The packet: moves on by what this transfer has of it, and leaves the list after its last one.
		packet->size -= transfer->length;
		buffer.context = transfer;
		buffer.count = i;
		buffer.data = packet->data;
		packet->data += transfer->length;
		if (transfer->last)
			stream->waiting.take_first();
		// A frame that crosses into the next packet: takes the missing bytes from there.
		if (transfer->split)
		{
			s_voice_stream *voice = stream;
			buffer.data = voice->block;
			s_packet_entry *next = voice->waiting.first;
			if (next != 0)
			{
				voice->next_packet = next;
				voice->next_data = next->data;
				if (!input)
					memcpy(voice->block + transfer->length, voice->next_data, voice->rest);
				next->data = voice->next_data + voice->rest;
				next->size -= voice->rest;
			}
			else
			{
				voice->next_packet = 0;
				voice->next_data = 0;
				if (!input)
					memset(voice->block + transfer->length, 0, voice->rest);
			}
		}
		// to the controller
		s_short_request request;
		SET_SHORT(&request, USB_ATTACH_BUFFER);
		request.endpoint = stream->endpoint;
		request.attach.delay = 0;
		request.attach.buffer = &buffer;
		node->send_request((s_request *)&request);
		transfer = idle_transfer(this);
	}
	KfLowerIrql(irql);
}

// A transfer is through. For a microphone the data is put in order first: a frame that came short is filled up with its last sample, an
// empty one with silence, and what went through the block is copied to its packets. Then the bytes are added to what the packets count as
// completed; if this was the last transfer of its packet, the packet goes back to the title, always as a success. As long as the
// communicator is open, the next packets are handed over.
// @retail 0x410c10
void __stdcall headset_voice_transfer_done(void *result_, void *context)
{
	s_isochronous_result *result = (s_isochronous_result *)result_;
	s_voice_transfer *transfer = (s_voice_transfer *)context;
	s_packet_entry *packet = transfer->packet;
	c_communicator *communicator = transfer->owner;
	s_voice_stream *stream = communicator->stream;
	signed char period = stream->period;
	if (period)
		period--;
	if (communicator->input)
	{
		byte *data = transfer->split ? stream->block : transfer->data;
		for (dword i = 0; i < result->count; i++)
		{
			long size = stream->frame_size;
			if (period && transfer->phase + i == period)
				size += SAMPLE_BYTES;
			word status = result->status[i];
			if ((status & PACKET_CONDITION) == PACKET_DATA_UNDERRUN)
			{
				if (status & PACKET_BYTES)
				{
					dword got = result->status[i]; got &= PACKET_BYTES;
					size -= got;
					size = (dword)size >> 1;      // from here on in samples
					data += got - SAMPLE_BYTES;
					word sample = *(word *)data;
					data += SAMPLE_BYTES;
					for (dword j = 0; j != size; j++)
					{
						*(word *)data = (word)sample;
						data += SAMPLE_BYTES;
					}
				}
				else
				{
					memset(data, 0, size);
					data += size;
				}
			}
			else
				data += size;
			// The headset had the frame with one sample more earlier or later than expected: counts from there.
			if (period && (result->status[i] & PACKET_CONDITION) == PACKET_DATA_OVERRUN)
				stream->phase += (signed char)(period - transfer->phase - i);
		}
		if (transfer->split)
		{
			memcpy(transfer->data, stream->block, transfer->length);
			if (stream->next_packet != 0)
				memcpy(stream->next_data, stream->block + transfer->length, stream->rest);
		}
	}
	if (packet->bytes_completed != 0)
		*packet->bytes_completed += transfer->length;
	if (transfer->split && stream->next_packet != 0 && stream->next_packet->bytes_completed != 0)
		*stream->next_packet->bytes_completed += stream->rest;
	dword last = transfer->last;
	stream->idle |= transfer->bit;
	if (last != 0)
	{
		dword done = 0;
		s_media_packet copy = *packet;
		if (copy.bytes_completed != 0)
			done = *copy.bytes_completed;
		stream->free.append(packet);
		sound_packet_finish(&copy, done, communicator->callback, communicator->context, 0);
	}
	if (communicator->flags & COMMUNICATOR_OPEN)
		communicator->fill_transfers();
}

// Gives all packets back to the caller with E_ABORT and 0 bytes: first one that has left the list of waiting packets already, because its
// last transfer is under way, then those that wait. (Of two such packets only one comes back.)
// @retail 0x410df6
void c_communicator::return_packets()
{
	s_packet_entry *packet;
	if (!((!(stream->idle & IDLE_1) && stream->transfers[0].last && (packet = stream->transfers[0].packet) != 0)
		|| (!(stream->idle & IDLE_2) && stream->transfers[1].last && (packet = stream->transfers[1].packet) != 0)))
		packet = stream->waiting.take_first();
	while (packet != 0)
	{
		s_media_packet copy = *packet;
		stream->free.append(packet);
		sound_packet_finish(&copy, 0, callback, context, E_ABORT);
		packet = stream->waiting.take_first();
	}
}

// Queues a packet of voice: a microphone fills the packet `out`, an earphone plays the packet `in`; the other one is not looked at. The
// title hears of the end through the packet and the callback. If the communicator is not open or all places are taken, the packet comes
// back at once with E_FAIL, and the result says why.
// @retail 0x410e77
long __stdcall c_communicator::queue_packet(const s_media_packet *in, const s_media_packet *out)
{
	long result = 0;
	const s_media_packet *packet = input ? out : in;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (open)
	{
		s_packet_entry *entry = stream->free.take_first();
		if (entry != 0)
		{
			sound_packet_begin(packet);
			*(s_media_packet *)entry = *packet;
			stream->waiting.append(entry);
			fill_transfers();
			goto done;
		}
		result = HRESULT_FROM_WIN32(ERROR_BUSY);
	}
	else
		result = HEADSET_NOT_CONNECTED;
	sound_packet_finish(packet, 0, callback, context, E_FAIL);
done:
	KfLowerIrql(irql);
	return result;
}

// Opens a headset direction with one of the eight sample rates; without a format with 16000 Hz. Both directions of a headset must have the
// same one, but a wide microphone stands alone. A rate that is not in the table or not allowed is not refused here: the headset gets its
// number, RATE_NONE, and has to refuse it. After a failure `out` is 0, or is not written if the reason is found at the beginning or the
// rates differ. (In that last case the count of open directions stays one too high.)
// @retail 0x410f0c
long __stdcall headset_create(void *type, dword port, dword count, const s_wave_format *format, c_communicator **out)
{
	c_communicator *communicator = 0;
	long result;
	byte rate = RATE_16000;
	byte allowed = RATES_ORDINARY;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	// which one it is, and whether another one may be open
	if (type == g_microphone_type || type == g_wide_microphone_type)
	{
		if (g_microphones_left == 0)
		{
			KfLowerIrql(irql);
			return HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY);
		}
		communicator = &g_microphones[port];
		if (type == g_wide_microphone_type)
		{
			if (!communicator->wide)
			{
				KfLowerIrql(irql);
				return HEADSET_NOT_CONNECTED;
			}
			allowed = RATES_WIDE;
		}
		else if (communicator->wide)
		{
			KfLowerIrql(irql);
			return HEADSET_NOT_CONNECTED;
		}
	}
	else if (type == g_earphone_type)
	{
		if (g_earphones_left == 0)
		{
			KfLowerIrql(irql);
			return HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY);
		}
		communicator = &g_earphones[port];
	}
	// the place of the rate in the table
	if (format != 0)
	{
		for (rate = 0; rate < RATE_COUNT; rate++)
		{
			if (format->samples_per_second == g_voice_rates[rate].hertz)
			{
				if (!(allowed & 1 << rate))
					rate = RATE_NONE;
				break;
			}
		}
	}
	if (communicator->used)
	{
		communicator = 0;
		result = HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION);
	}
	else
	{
		if (communicator->connected)
		{
			// The rate: the first direction sets it, the second one must have the same.
			if (communicator->wide)
				result = communicator->set_rate(rate, irql);
			else if (g_headset_open_counts[port])
			{
				g_headset_open_counts[port]++;
				if (g_headset_rates[port] != rate)
				{
					KfLowerIrql(irql);
					return HRESULT_FROM_WIN32(ERROR_INVALID_PARAMETER);
				}
				result = 0;
			}
			else
			{
				g_headset_open_counts[port] = 1;
				g_headset_rates[port] = rate;
				result = communicator->set_rate(rate, irql);
				if (result >= 0)
					result = communicator->set_option(0, irql);
			}
			// the stream
			if (result >= 0)
				result = communicator->open_stream(count, rate);
			if (result >= 0)
			{
				communicator->flags |= COMMUNICATOR_OPEN | COMMUNICATOR_USED;
				communicator->references = 1;
			}
			else
			{
				communicator = 0;
				g_headset_open_counts[port]--;
			}
		}
		else
		{
			communicator = 0;
			result = HEADSET_NOT_CONNECTED;
		}
		if (communicator != 0)
		{
			if (communicator->input)
				g_microphones_left--;
			else
				g_earphones_left--;
		}
	}
	KfLowerIrql(irql);
	*out = communicator;
	return result;
}

// The isochronous endpoint is closed: gives the packets back that have not been played or filled. If the headset was taken out, its removal
// is complete now; if a thread waits in close(), it is woken.
// @retail 0x4110c7
void __stdcall headset_communicator_closed(s_request *, void *context)
{
	c_communicator *communicator = (c_communicator *)context;
	communicator->stream->endpoint = 0;
	long port;
	if (communicator->input)
		port = communicator - g_microphones;
	else
		port = communicator - g_earphones;
	g_headset_open_counts[port]--;
	communicator->return_packets();
	if (communicator->removed)
	{
		communicator->node->set_extension(0);
		communicator->node->detach_done();
		communicator->removed = 0;
		communicator->node = 0;
	}
	if (communicator->busy)
	{
		communicator->flags &= ~(COMMUNICATOR_USED | COMMUNICATOR_BUSY);
		KeSetEvent(&communicator->stream->closed, 0, 0);
	}
	communicator->closing = 0;
}

// Public entry: opens a headset direction and sets its callback. `count` is how many packets may wait at a time. After a failure `out` has
// nothing to use, see headset_create.
// @retail 0x411143
long __stdcall headset_open(void *type, dword port, dword count, const s_wave_format *format, void *callback, void *context, c_communicator **out)
{
	long result = headset_create(type, port, count, format, out);
	if (result >= 0)
	{
		c_communicator *communicator = *out;
		communicator->context = context;
		communicator->callback = callback;
	}
	return result;
}

// Begins to close the stream: takes no more packets and closes the endpoint; a second call only does the first of the two.
// headset_communicator_closed does the rest.
// @retail 0x411173
void c_communicator::begin_close()
{
	open = 0;
	if (!closing)
	{
		closing = 1;
		stream->close_request.size = sizeof(s_close_request);
		stream->close_request.function = USB_CLOSE_ISOCHRONOUS;
		stream->close_request.done = headset_communicator_closed;
		stream->close_request.context = this;
		stream->close_request.endpoint = stream->endpoint;
		node->send_request((s_request *)&stream->close_request);
	}
}

// Closes the stream, waits for that and frees it. If the headset was taken out, the endpoint may be closed already, or is being closed.
// @retail 0x4111ce
void c_communicator::close()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (stream->endpoint != 0)
	{
		busy = 1;
		INIT_EVENT(&stream->closed, SynchronizationEvent, 0);
		if (!removed)
			begin_close();
		KfLowerIrql(irql);
		KeWaitForSingleObject(&stream->closed, Executive, KernelMode, 0, 0);
	}
	else
	{
		used = 0;
		KfLowerIrql(irql);
	}
	if (input)
		g_microphones_left++;
	else
		g_earphones_left++;
	ExFreePool(stream->entries);
	stream->next = g_free_voice_streams;
	g_free_voice_streams = stream;
	stream = 0;
}

// Driver detach: the headset was taken out. If it is open, its stream is closed, and headset_communicator_closed completes the removal; if a
// setting is being sent, set_rate or set_option does that; otherwise it is complete at once.
// @retail 0x411295
void __stdcall headset_detach(c_node *node)
{
	c_communicator *communicator = (c_communicator *)node->get_extension();
	communicator->connected = 0;
	communicator->removed = 1;
	if (communicator->open)
		communicator->begin_close();
	else if (!communicator->busy)
	{
		communicator->node = 0;
		node->set_extension(0);
		node->detach_done();
		communicator->removed = 0;
	}
}

// One user less; the last one closes it. Returns how many are left.
// @retail 0x4112dc
dword __stdcall c_communicator::release()
{
	long left = decrement(&references);
	if (left < 0)
		return 0;
	if (left == 0)
		close();
	return left;
}
