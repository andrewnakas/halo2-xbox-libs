// What a title uses for all objects that take or give sound: a stream of the sound library (src/dsound/stream.cpp), a microphone or a headphone
// (src/xpp/headset.cpp) and the audio decoder (src/wmadec/audio_file.cpp). They begin with the same methods, take the sound in the same packets
// and describe themselves with the same record.
#pragma once
#include "layout_checks.h"

struct s_media_packet             // 0x18 bytes: a piece of sound
{
	unsigned char *data;
	unsigned long size;           // 0x4: bytes available. A headset advances data and reduces size in its own copy
	unsigned long *completed;     // 0x8: gets the number of bytes that are done, from a sound stream always the whole size; may be null
	unsigned long *status;        // 0xc: gets the result when the packet is done, and E_PENDING until then; the audio decoder writes that only
	                              // for a packet that waits behind another one. May be null
	void *context;                // 0x10: is handed to the title's function; without such a function it is an event, or 0
	void *time;                   // 0x14: no library uses it
};
CHECK_SIZE(s_media_packet, 0x18);

// The title's function that a stream or a headset calls for each packet that is done: with the title's context for the object, that of the
// packet, and the result
typedef void (__stdcall *packet_function)(void *context, void *packet_context, unsigned long status);

struct s_media_info               // 0x10 bytes: what an object is and which packets it wants
{
	unsigned long kind;           // 0x0: one of the numbers below
	unsigned long input_size;     // 0x4: bytes that a packet for it should have at least, 0 = it takes none
	unsigned long output_size;    // 0x8: the same for a packet that it fills, 0 = it fills none
	unsigned long lookahead;      // 0xc: bytes a stream reads ahead, two processor frames or two blocks, whichever is larger
};
CHECK_SIZE(s_media_info, 0x10);

#define k_media_decoder 3         // fills packets with the sound of a file
#define k_media_player 5          // takes packets: a sound stream or a headphone
#define k_media_recorder 9        // fills packets: a microphone

// ---- of the sound library, for the voice library as well

// a flag of a sound stream: packets that were played go back to the title as soon as the stream goes through its parts
// (c_hardware_stream::turn_parts), not later in DirectSoundDoWork. Mostly the deferred procedure of the sound processor does that, but also the
// title's own call when it adds a packet or lets a stream go on that has held its packets back. The other flags are the k_voice_ numbers of
// dsound_parameters.h
#define k_voice_packets_at_once 0x40000000

// c_media_object::get_status of a sound stream
#define k_stream_takes_packets  0x00001         // there is a free place for a packet
#define k_stream_playing        0x10000
#define k_stream_paused         0x20000
#define k_stream_starved        0x40000         // paused because it has no packets
#define k_stream_release_ended  0x80000

// IDirectSoundStream_FlushEx stops a stream and gives its packets back. Without flags it does both at once, whatever the time; only if the
// caller runs at a raised interrupt level, DirectSoundDoWork gives the packets back. With these flags it begins to stop at the given time,
// or at once if the time is 0 or has passed; when the stream has stopped, DirectSoundDoWork gives the packets back. A stream that does not play
// at that time keeps its packets. In a stream with k_voice_takes_late this return can be lost, see c_hardware_stream::flush.
#define k_flush_later           1               // stops without a release of the envelopes
#define k_flush_by_release      2               // begins the release; the stream stops when that has ended
#define k_flush_after_release   4               // the same, but the stream itself looks for the end of the release, not the event that the
                                              // other two start, and the status then shows k_stream_release_ended

#define k_volume_silent         (-10000)        // volumes are in hundredths of a decibel, 0 = full strength

struct s_mixbin_volume { unsigned long mixbin; long volume; };     // how loud a voice is in one of the mix bins, the channels of the mix
CHECK_SIZE(s_mixbin_volume, 0x8);

// The methods that they have in common.
class __declspec(novtable) c_media_object
{
public:
	c_media_object() {}
	virtual unsigned long __stdcall add_reference() = 0;
	virtual unsigned long __stdcall release() = 0;
	virtual long __stdcall get_info(s_media_info *info) = 0;
	virtual long __stdcall get_status(unsigned long *status) = 0;
	virtual long __stdcall add_packet(const s_media_packet *in, const s_media_packet *out) = 0;    // one of the two, as get_info says
	virtual long __stdcall end_after_packets() = 0;                    // no packets will follow. Only a sound stream does something then
	virtual long __stdcall flush() = 0;                                // a sound stream stops and gives all packets back, a headset only returns
	                                                                   // E_NOTIMPL, and the decoder begins its file again
};
CHECK_SIZE(c_media_object, 0x4);
