// Headsets: attaching, opening and closing, streams of voice. A headset is two devices in one, a microphone and a headphone,
// and each is a c_communicator. Begin with headset_open. The title then hands over packets of sound with
// c_communicator::add_packet. fill_transfers cuts the packets that wait into transfers of up to 8 ms for the isochronous
// endpoint. When a transfer is done, headset_voice_transfer_done returns the packet to the title if it is complete and calls
// fill_transfers again. headset_attach and headset_detach are called when a headset is put in or taken out.
// @flags /O1 /Oi /Ob1
#include "xl.h"
#include "atomic_numbers.h"
#include "xpp_lib.h"
#include "layout_checks.h"

#define k_headsets 4                      // one for each port of the console

extern word g_headphones_left;             // how many may still be opened
extern word g_microphones_left;
extern s_voice_stream *g_free_voice_streams;
extern byte g_headset_rates[k_headsets];          // the rate of each headset, a place in g_voice_rates
extern byte g_headset_open_counts[k_headsets];    // how many directions of it are open; may be wrong, see headset_create
extern s_need g_communicator_need;        // what a microphone or a headphone needs; headset_start sets how many there may be
extern long g_communicators_started;      // set once headset_start has run

struct s_voice_rate { word hertz; signed char frame_size; signed char period; };   // a sample rate; the last two as in s_voice_stream
CHECK_SIZE(s_voice_rate, 0x4);
#define k_rate_count 8
#define k_rate_16000 2                    // its place in g_voice_rates
#define k_rate_none k_rate_count          // not one of the eight
#define k_rates_ordinary 0x1f             // one bit for each rate that is allowed: 8000, 11025, 16000, 22050, 24000
#define k_rates_wide 0xb5                 // for a wide microphone: 8000, 16000, 24000, 32000, 48000
// The frame is 16 bits for each sample of a millisecond, without the fraction. That is made up by `period`: every so many frames one is longer.
extern const s_voice_rate g_voice_rates[k_rate_count];

#define k_frames_per_transfer k_isochronous_packets_most     // a frame is a millisecond of voice
#define k_shortest_packet 10              // milliseconds of voice
#define k_idle_1 1                        // s_voice_stream::idle: the first transfer is not under way
#define k_idle_2 2                        // the second one is not
#define k_sample_bytes 2
#define k_type_index_microphone 0         // places of the device types in s_driver::types
#define k_type_index_headphone 1
#define k_type_index_wide_microphone 2
#define k_subclass_ordinary 0             // s_interface_descriptor::subclass of a headset
#define k_subclass_wide 1

// The request with which a headset gets a setting (k_setup_vendor). The index says which setting, the value is the setting.
#define k_headset_set 3
#define k_setting_rate 0
#define k_setting_option 1
#define k_setting_rate_value 0x100        // plus the place in g_voice_rates

#define k_headset_not_connected HRESULT_FROM_WIN32(ERROR_DEVICE_NOT_CONNECTED)

// c_communicator::get_status
#define k_can_take_packet 1
#define k_can_give_packet 2

// The status of a packet of an isochronous transfer (OHCI): the condition above, the number of bytes below.
#define k_packet_condition 0xf000
#define k_packet_data_overrun (k_condition_data_overrun << 12)
#define k_packet_data_underrun (k_condition_data_underrun << 12)
#define k_packet_bytes 0xfff

// In the sound library. The first one notes in a packet that it is under way. The second one ends it: puts the number of bytes and the
// status where the title wants them, then calls the title's callback or, without one, signals any event in packet->context.
void __stdcall sound_packet_begin(const s_media_packet *packet);
void __stdcall sound_packet_finish(const s_media_packet *packet, dword done, packet_function callback, void *context, dword status);

struct s_short_request            // the first 0x1c bytes of an s_request, enough for the isochronous endpoints
{
	byte size;                    // 0x0
	byte function;                // 0x1
	word pad_02;
	long status;                  // 0x4
	request_callback done;        // 0x8
	void *context;                // 0xc
	void *endpoint;               // 0x10
	union
	{
		struct { byte device_address; byte endpoint_address; word packet_size; word repeat; } open;    // 0x14
		struct { dword frame; dword at_once; } start;
		struct { byte delay; s_isochronous_buffer *buffer; } attach;
	};
};
CHECK_SIZE(s_short_request, 0x1c);

// Fills the head of a request for an isochronous endpoint, without a callback.
#define SET_SHORT(r, function_) \
	((r)->size = sizeof(s_short_request), (r)->function = (function_), (r)->done = 0, (r)->context = 0)

// Takes one of the two transfers that is not under way and marks it as busy. Returns 0, and leaves *transfer as it was, if both are
// under way.
__forceinline long take_idle_transfer(c_communicator *communicator, s_voice_transfer **transfer)
{
	if (communicator->stream->idle & k_idle_1)
	{
		communicator->stream->idle &= ~k_idle_1;
		*transfer = &communicator->stream->transfers[0];
		return 1;
	}
	if (communicator->stream->idle & k_idle_2)
	{
		communicator->stream->idle &= ~k_idle_2;
		*transfer = &communicator->stream->transfers[1];
		return 1;
	}
	return 0;
}

void __stdcall headset_voice_transfer_done(void *result, void *context);

// The same record as in ohci_isochronous.cpp. Volatile only for the compiler (docs/STEERED.md).
struct s_isochronous_result { dword condition; dword count; volatile word status[k_isochronous_packets_most]; };
CHECK_SIZE(s_isochronous_result, 0x18);

struct s_wave_format { word tag; word channels; dword rate; };     // the beginning of Windows' WAVEFORMATEX
CHECK_SIZE(s_wave_format, 0x8);

// The compiler makes a start-up function for each array, with these names.
// @symbol _$E1 0x41130f
// @symbol _$E3 0x41133f
c_communicator g_microphones[k_headsets];
c_communicator g_headphones[k_headsets];

// Allocates the voice streams, one for each communicator that may be open, and links them into the free list. It does not check
// whether there was memory.
// @retail 0x4096f6
void __stdcall headset_allocate_voice_streams(dword microphones, dword headphones)
{
	s_voice_stream *streams;
	dword count = microphones + headphones;
	if (count)
		streams = (s_voice_stream *)ExAllocatePoolWithTag(count * sizeof(s_voice_stream), k_pool_tag_headsets);
	g_free_voice_streams = 0;
	for (dword i = 0; i < count; i++)
	{
		streams[i].next = g_free_voice_streams;
		g_free_voice_streams = &streams[i];
	}
	g_microphones_left = (word)microphones;
	memset(&g_headset_open_counts, 0, sizeof(g_headset_open_counts));
	g_headphones_left = (word)headphones;
}

// Works out how many microphones and headphones may be open at a time, at most four of each, reports what they need of USB and
// allocates their voice streams (driver start of the headsets). Ordinary and wide microphones count together. Two drivers have
// this start; the second call does nothing.
// @retail 0x40975d
void __stdcall headset_start(c_needs *needs)
{
	if (g_communicators_started)
		return;
	g_communicators_started = 1;
	dword microphones, headphones;
	if (needs->no_preallocation())
		microphones = headphones = k_headsets;
	else
	{
		dword wide_microphones = needs->preallocated_count(&g_wide_microphone_type);
		microphones = needs->preallocated_count(&XDEVICE_TYPE_VOICE_MICROPHONE_TABLE);
		headphones = needs->preallocated_count(&XDEVICE_TYPE_VOICE_HEADPHONE_TABLE);
		microphones += wide_microphones;
		if (microphones > k_headsets)
			microphones = k_headsets;
		if (headphones > k_headsets)
			headphones = k_headsets;
	}
	g_communicator_need.count = (byte)microphones;
	needs->add_need(&g_communicator_need);
	g_communicator_need.count = (byte)headphones;
	needs->add_need(&g_communicator_need);
	headset_allocate_voice_streams(microphones, headphones);
}

// Accepts one interface of a headset (driver attach). It is a microphone if it has an isochronous endpoint to the console, or
// else a headphone if it has one from the console. Refuses unknown subclasses, a wide headphone, and a headset in the second
// socket of a gamepad.
// @retail 0x4104a8
void __stdcall headset_attach(c_node *node)
{
	dword port = node->get_slot();        // in the first socket the slot is the port
	if (port < k_slot_second_socket)
	{
		// an ordinary headset, or a wide microphone?
		dword wide;
		s_interface_descriptor *descriptor = (s_interface_descriptor *)node->get_interface_descriptor();
		if (descriptor->subclass == k_subclass_ordinary)
			wide = 0;
		else if (descriptor->subclass == k_subclass_wide)
			wide = 1;
		else
		{
			node->attach_done(k_usb_not_supported);
			return;
		}
		// the direction of its endpoint says which half of the headset this is
		c_communicator *communicator;
		s_endpoint_descriptor *endpoint = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_isochronous, 1, 0);
		if (endpoint != 0)
		{
			communicator = &g_microphones[port];
			communicator->wide = (byte)wide;
			communicator->input = 1;
		}
		else
		{
			endpoint = (s_endpoint_descriptor *)node->find_endpoint(k_endpoint_isochronous, 0, 0);
			if (endpoint == 0 || wide)
			{
				node->attach_done(k_usb_not_supported);
				return;
			}
			communicator = &g_headphones[port];
			communicator->input = 0;
		}
		// what is needed to open it later
		communicator->connected = 1;
		node->set_extension(communicator);
		communicator->node = node;
		communicator->endpoint_address = endpoint->address;
		communicator->packet_size = endpoint->packet_size;
		node->set_type_index(communicator->input ? wide ? k_type_index_wide_microphone : k_type_index_microphone : k_type_index_headphone);
		node->attach_done(0);
	}
	else
		node->attach_done(k_usb_not_supported);
}

// Counts one more user of the communicator and returns how many there are now.
// @retail 0x41058f
dword __stdcall c_communicator::add_reference()
{
	return increment(&references);
}

// Tells the title whether the communicator gives or takes packets, and the size of the smallest one: ten frames of 1 ms, without the
// one sample more that some frames have at some rates. Always returns 0. The communicator must be open.
// @retail 0x4105ab
long __stdcall c_communicator::get_info(s_media_info *info)
{
	if (input)
	{
		info->kind = k_media_recorder;
		info->output_size = stream->frame_size * k_shortest_packet;
		info->input_size = 0;
	}
	else
	{
		info->kind = k_media_player;
		info->input_size = stream->frame_size * k_shortest_packet;
		info->output_size = 0;
	}
	info->lookahead = 0;
	return 0;
}


// @retail 0x4105f6
long __stdcall c_communicator::flush()
{
	return E_NOTIMPL;
}

// Does nothing and returns 0: only a sound stream has to know that no packets will follow.
// @retail 0x4105fe
long __stdcall c_communicator::end_after_packets()
{
	return 0;
}

// Tells the title whether another packet can be queued: `status` gets k_can_give_packet for a microphone or k_can_take_packet
// for a headphone, or 0 if the queue is full or the communicator is not open anymore. Always returns 0.
// @retail 0x410603
long __stdcall c_communicator::get_status(dword *status)
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	if (open && stream->free.first != 0)
		*status = input ? k_can_give_packet : k_can_take_packet;
	else
		*status = 0;
	KfLowerIrql(irql);
	return 0;
}

// The body of set_rate and set_option: sends a setting to the headset and waits until that has ended. `after` is a statement that
// may change `status` then. The caller has raised the interrupt level from `irql`; during the wait it is `irql` again. If the
// headset is taken out meanwhile, headset_detach leaves the end of the removal to this code. (A macro, because it returns from
// the function that uses it.)
#define SEND_SETTING(value, setting, after) \
	if (!connected) \
		return k_headset_not_connected; \
	s_request request; \
	SET_OPEN_CONTROL(&request); \
	long status = node->send_request(&request); \
	if (status >= 0) \
	{ \
		busy = 1; \
		KfLowerIrql(irql); \
		SET_CONTROL_NO_DATA(&request, 0, 0, k_setup_vendor | k_setup_interface, k_headset_set, value, setting); \
		status = node->send_request(&request); \
		SET_CLOSE_CONTROL(&request, 0, 0); \
		node->send_request(&request); \
		KeRaiseIrqlToDpcLevel(); \
		flags &= ~(k_communicator_used | k_communicator_busy); \
		if (removed) \
		{ \
			node->set_extension(0); \
			node->detach_done(); \
			removed = 0; \
			node = 0; \
			return k_headset_not_connected; \
		} \
		after \
	} \
	return HRESULT_FROM_WIN32(usb_win32_error(status));

// Tells the headset its sample rate, a place in g_voice_rates. Returns an HRESULT. For 16000 Hz it is a success even if the
// headset refuses the setting.
// @retail 0x410646
long c_communicator::set_rate(byte rate, KIRQL irql)
{
	SEND_SETTING(k_setting_rate_value | rate, k_setting_rate, if (rate == k_rate_16000) status = 0;)
}

// Changes setting 1 of the headset. What it means does not show here; headset_create sets it to 0. Returns an HRESULT.
// @retail 0x410755
long c_communicator::set_option(byte value, KIRQL irql)
{
	SEND_SETTING(value, k_setting_option, )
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

// Takes the first packet out of a list. Returns 0 if it is empty.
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

// Opens the stream of a communicator, with entries for `count` packets, and starts its isochronous endpoint. That runs from now
// on, though there is nothing to move until the first packet comes. As in the original the result of starting the endpoint is not
// looked at: if that fails, the stream counts as open, but nothing moves. `rate` is a place in g_voice_rates. Returns an HRESULT;
// after a failure the voice stream is free again. It does not check that there is a free one, because headset_create has counted
// them.
// @retail 0x41088c
long c_communicator::open_stream(dword count, dword rate)
{
	dword size = count * sizeof(s_packet_entry);
	s_packet_entry *entries = (s_packet_entry *)ExAllocatePoolWithTag(size, k_pool_tag_headsets);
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
	opened->idle = k_idle_1 | k_idle_2;
	opened->transfers[0].owner = opened->transfers[1].owner = this;
	opened->transfers[0].bit = k_idle_1;
	opened->transfers[1].bit = k_idle_2;
	s_short_request request;
	SET_SHORT(&request, k_usb_open_isochronous);
	request.open.endpoint_address = endpoint_address;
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
	SET_SHORT(&start, k_usb_start_isochronous);
	start.endpoint = opened->endpoint;
	start.start.frame = 0;
	start.start.at_once = 1;
	node->send_request((s_request *)&start);
	stream = opened;
	return 0;
}

// Hands packets that wait to the controller, as long as one of the two transfers is idle. Each transfer has up to
// k_frames_per_transfer frames, all from one packet. Only its last frame may go on in the next packet; then the transfer is
// split, and all of it goes through the block of the stream. For a headphone the data of the two packets is put together there,
// with silence if no other packet waits. For a microphone headset_voice_transfer_done copies the data to the two packets. One
// block is enough for both transfers as long as the title brings packets of 10 ms of voice at least, the size that get_info names; that
// is not checked. A transfer has 8 ms at most, so the one after a split transfer is then never split itself.
// @retail 0x4109de
void c_communicator::fill_transfers()
{
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	s_isochronous_buffer buffer;
	s_voice_transfer *transfer = 0;       // the one to fill, 0 = none is idle
	take_idle_transfer(this, &transfer);
	buffer.done = headset_voice_transfer_done;
	while (transfer != 0)
	{
		// the next packet; if none waits the transfer stays idle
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
					buffer.lengths[i] += k_sample_bytes;
					stream->phase = 0;
				}
			}
			transfer->length += buffer.lengths[i];
			if (transfer->length > packet->size)
			{
				// this frame goes on in the next packet
				stream->next_bytes = transfer->length - packet->size;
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
		while (i < k_frames_per_transfer);
		// `data` and `size` of the packet move on by what this transfer takes. After its last transfer the packet leaves the list.
		packet->size -= transfer->length;
		buffer.context = transfer;
		buffer.count = i;
		buffer.data = packet->data;
		packet->data += transfer->length;
		if (transfer->last)
			stream->waiting.take_first();
		// A split transfer goes through the block. The rest of its last frame comes from the next packet, which gets shorter by that.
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
					memcpy(voice->block + transfer->length, voice->next_data, voice->next_bytes);
				next->data = voice->next_data + voice->next_bytes;
				next->size -= voice->next_bytes;
			}
			else
			{
				voice->next_packet = 0;
				voice->next_data = 0;
				if (!input)
					memset(voice->block + transfer->length, 0, voice->next_bytes);
			}
		}
		// to the controller
		s_short_request request;
		SET_SHORT(&request, k_usb_attach_buffer);
		request.endpoint = stream->endpoint;
		request.attach.delay = 0;
		request.attach.buffer = &buffer;
		node->send_request((s_request *)&request);
		if (!take_idle_transfer(this, &transfer))
			transfer = 0;
	}
	KfLowerIrql(irql);
}

// Takes back a transfer that is done. The voice of a microphone is mended first: a frame that the controller reports as too short
// is filled up with its last sample, or with silence if it is empty; after any other error the data stays as it came. What went
// through the block is copied to its packets. Then the bytes are added to what the packets count as completed. If the transfer
// had the end of its packet, the packet goes back to the title, always as a success. As long as the communicator is open,
// fill_transfers goes on with the next packets.
// @retail 0x410c10
void __stdcall headset_voice_transfer_done(void *transfer_result, void *context)
{
	s_isochronous_result *result = (s_isochronous_result *)transfer_result;
	s_voice_transfer *transfer = (s_voice_transfer *)context;
	s_packet_entry *packet = transfer->packet;
	c_communicator *communicator = transfer->owner;
	s_voice_stream *stream = communicator->stream;
	signed char extra_phase = stream->period;     // the phase of the frame that has a sample more, 0 = none has
	if (extra_phase)
		extra_phase--;
	if (communicator->input)
	{
		byte *data = transfer->split ? stream->block : transfer->data;
		// Repair short microphone frames before dividing the transfer between packets.
		for (dword i = 0; i < result->count; i++)
		{
			long size = stream->frame_size;        // what the frame should have
			if (extra_phase && transfer->phase + i == extra_phase)
				size += k_sample_bytes;
			word status = result->status[i];
			if ((status & k_packet_condition) == k_packet_data_underrun)
			{
				if (status & k_packet_bytes)
				{
					// it came short: the last sample again for each one that is missing. `got` has the bytes that came
					dword got = result->status[i];
					got &= k_packet_bytes;
					dword missing = (size - got) / k_sample_bytes;
					data += got - k_sample_bytes;
					word sample = *(word *)data;
					data += k_sample_bytes;
					for (dword j = 0; j != missing; j++)
					{
						*(word *)data = sample;
						data += k_sample_bytes;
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
			// For a rate with an extra sample, treat a longer frame as the one with that sample. Shift the count by the
			// difference between the expected and actual frame numbers. As in the original this can take `phase` past the
			// period if the expected frame has not yet begun. Then fill_transfers misses the extra sample until the count
			// has gone around.
			if (extra_phase && (result->status[i] & k_packet_condition) == k_packet_data_overrun)
				stream->phase += (signed char)(extra_phase - transfer->phase - i);
		}
		// from the block to the two packets
		if (transfer->split)
		{
			memcpy(transfer->data, stream->block, transfer->length);
			if (stream->next_packet != 0)
				memcpy(stream->next_data, stream->block + transfer->length, stream->next_bytes);
		}
	}
	// the bytes that are done; then the packet itself, if this was its end
	if (packet->completed != 0)
		*packet->completed += transfer->length;
	if (transfer->split && stream->next_packet != 0 && stream->next_packet->completed != 0)
		*stream->next_packet->completed += stream->next_bytes;
	dword last = transfer->last;
	stream->idle |= transfer->bit;
	// Return the packet record to the free list before the callback can ask for another.
	if (last != 0)
	{
		dword done = 0;
		s_media_packet copy = *packet;
		if (copy.completed != 0)
			done = *copy.completed;
		stream->free.append(packet);
		sound_packet_finish(&copy, done, communicator->callback, communicator->context, 0);
	}
	if (communicator->flags & k_communicator_open)
		communicator->fill_transfers();
}

// Gives packets back to the title with E_ABORT and 0 bytes: all that wait, and before them one whose last transfer is under way,
// because that packet is not in the list anymore. As in the original only one packet whose last transfer is under way comes
// back, even if there are two.
// @retail 0x410df6
void c_communicator::return_packets()
{
	s_packet_entry *packet;
	if (!((!(stream->idle & k_idle_1) && stream->transfers[0].last && (packet = stream->transfers[0].packet) != 0)
		|| (!(stream->idle & k_idle_2) && stream->transfers[1].last && (packet = stream->transfers[1].packet) != 0)))
		packet = stream->waiting.take_first();
	while (packet != 0)
	{
		s_media_packet copy = *packet;
		stream->free.append(packet);
		sound_packet_finish(&copy, 0, callback, context, E_ABORT);
		packet = stream->waiting.take_first();
	}
}

// Queues a packet of voice for the title: a microphone fills the packet `out`, a headphone plays the packet `in`; the other
// parameter is not used. The packet must not be smaller than get_info says, see fill_transfers; that is not checked. The packet itself
// is copied, but its data, and what else it points to, has to stay until it is done; then sound_packet_finish tells the title.
// Returns 0, k_headset_not_connected if the communicator is not open, or the HRESULT of ERROR_BUSY if the queue is full. After such
// an error sound_packet_finish is called at once, with E_FAIL.
// @retail 0x410e77
long __stdcall c_communicator::add_packet(const s_media_packet *in, const s_media_packet *out)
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
		result = k_headset_not_connected;
	sound_packet_finish(packet, 0, callback, context, E_FAIL);
done:
	KfLowerIrql(irql);
	return result;
}

// Opens one direction of a headset. `format` gives the sample rate; without it that is 16000 Hz. Both directions of a headset
// must have the same rate; a wide microphone has its own. Returns an HRESULT. After a failure `out` is 0, but it is not written
// if as many as possible are open already, if the headset has the other kind of microphone, or if the two rates differ.
//
// Two things are odd. As in the original a rate that is not in the table or not allowed becomes k_rate_none, which is sent to the
// headset like any other: if the headset does not refuse it, open_stream reads past the end of g_voice_rates. The count of open
// directions can be wrong, as in the original: it stays one too high after two rates that differ, and a wide microphone, which is
// not counted when it is opened, lowers it when it is closed or when its rate or its stream cannot be set up.
// @retail 0x410f0c
long __stdcall headset_create(s_device_type *type, dword port, dword count, const s_wave_format *format, c_communicator **out)
{
	c_communicator *communicator = 0;
	long result;
	byte rate = k_rate_16000;
	byte allowed = k_rates_ordinary;
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	// which one it is, and whether another one may be open
	if (type == &XDEVICE_TYPE_VOICE_MICROPHONE_TABLE || type == &g_wide_microphone_type)
	{
		if (g_microphones_left == 0)
		{
			KfLowerIrql(irql);
			return HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY);
		}
		communicator = &g_microphones[port];
		if (type == &g_wide_microphone_type)
		{
			if (!communicator->wide)
			{
				KfLowerIrql(irql);
				return k_headset_not_connected;
			}
			allowed = k_rates_wide;
		}
		else if (communicator->wide)
		{
			KfLowerIrql(irql);
			return k_headset_not_connected;
		}
	}
	else if (type == &XDEVICE_TYPE_VOICE_HEADPHONE_TABLE)
	{
		if (g_headphones_left == 0)
		{
			KfLowerIrql(irql);
			return HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY);
		}
		communicator = &g_headphones[port];
	}
	// the place of the rate in the table
	if (format != 0)
	{
		// Stop at the requested rate even if this device cannot use it.
		for (rate = 0; rate < k_rate_count; rate++)
		{
			if (format->rate == g_voice_rates[rate].hertz)
			{
				if (!(allowed & 1 << rate))
					rate = k_rate_none;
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
			// The rate: the first direction sets it, the second one must have the same. A wide microphone sets its own and is not counted.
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
				communicator->flags |= k_communicator_open | k_communicator_used;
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
			result = k_headset_not_connected;
		}
		// Only a working stream counts against the title's supply of microphones or headphones.
		if (communicator != 0)
		{
			if (communicator->input)
				g_microphones_left--;
			else
				g_headphones_left--;
		}
	}
	KfLowerIrql(irql);
	*out = communicator;
	return result;
}

// Goes on with the closing of a stream when its isochronous endpoint is closed: gives back the packets that are not done, see
// return_packets for the exception. If the headset was taken out, this ends its removal. If a thread waits in close(), it is
// woken.
// @retail 0x4110c7
void __stdcall headset_communicator_closed(s_request *, void *context)
{
	c_communicator *communicator = (c_communicator *)context;
	communicator->stream->endpoint = 0;
	long port;
	if (communicator->input)
		port = communicator - g_microphones;
	else
		port = communicator - g_headphones;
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
		communicator->flags &= ~(k_communicator_used | k_communicator_busy);
		KeSetEvent(&communicator->stream->closed, 0, 0);
	}
	communicator->closing = 0;
}

// Opens one direction of a headset for the title, see headset_create, and notes the title's callback, which is called for each
// packet that is done. `count` is how many packets may be queued at a time. Returns an HRESULT.
// @retail 0x411143
long __stdcall headset_open(s_device_type *type, dword port, dword count, const s_wave_format *format, packet_function callback, void *context, c_media_object **out)
{
	c_communicator **made = (c_communicator **)out;           // it has the methods of c_media_object, in the same order
	long result = headset_create(type, port, count, format, made);
	if (result >= 0)
	{
		c_communicator *communicator = *made;
		communicator->context = context;
		communicator->callback = callback;
	}
	return result;
}

// Begins to close the stream: takes no more packets and closes the endpoint, unless that has begun already. Then
// headset_communicator_closed goes on.
// @retail 0x411173
void c_communicator::begin_close()
{
	open = 0;
	if (!closing)
	{
		closing = 1;
		stream->close_request.size = sizeof(s_close_request);
		stream->close_request.function = k_usb_close_isochronous;
		stream->close_request.done = headset_communicator_closed;
		stream->close_request.context = this;
		stream->close_request.endpoint = stream->endpoint;
		node->send_request((s_request *)&stream->close_request);
	}
}

// Closes the stream, waits until that has ended and frees it. If the headset was taken out, the endpoint is closed already or is
// just being closed.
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
		g_headphones_left++;
	ExFreePool(stream->entries);
	stream->next = g_free_voice_streams;
	g_free_voice_streams = stream;
	stream = 0;
}

// Takes back one direction of a headset that was taken out (driver detach). If it is open, this begins to close its endpoint, and
// headset_communicator_closed ends the removal; the stream stays until the title closes the communicator. If a thread is in the
// middle of closing it or of changing a setting, headset_communicator_closed, set_rate or set_option ends the removal. Otherwise it
// ends here.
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

// Counts one user of the communicator less and returns how many are left. When the last one is gone, this closes the
// communicator.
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
