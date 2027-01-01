// The voice engine: it carries the voices of the players between their headsets and the network, and records and plays voice
// mail. The title calls CXHVEngine::DoWork often. The engine's timer starts a frame every 20 ms.
//
// Words used here:
//   title            the game, the program that uses this library
//   port             a controller, 0 to 3, with a headset: a microphone and a headphone
//   local talker     the player at a port
//   remote talker    a player on another console, known by its XUID
//   mode             what the voice of a local talker is used for: nothing, back to its own headphone (loopback), talk with others
//                    (chat) or voice mail. The title enables modes, and puts each local talker into one of them.
//   frame            20 ms of sound
//   packet           a frame, as sound or encoded; to the network go 10 bytes: 2 of numbers and 8 of the codec
//   spurt            a run of speech from one talker. The engine counts up to ten quiet frames (200 ms) as speech. It advances
//                    the spurt number on the next quiet frame or once the run exceeds 30 seconds. The receiver may adjust its delay
//                    when the number changes. If the title itself finds out who speaks, all packets belong to one spurt, and the delay stays.
//   delay            how far playback trails the frame times, to allow for late packets
//   mix bin          one of the 32 sums into which the sound processor mixes what it plays; each headphone has one for itself, the
//                    speakers have others
//   effect           a program for the sound processor, from an image that the title has loaded. One for each headphone takes what
//                    was mixed for it, 48,000 samples a second, and writes it to a ring in memory at the 16,000 of the headset;
//                    from there the engine copies it to the headphone.
//
// A result of type HRESULT is 0 when all went well and negative after an error; the comments name the errors. "Returns 0" means
// that there are none. "The error of a step" is the one that the function called there has returned. Two functions of voice mail
// also return more than 0: c_microphone_input::start_mail a size, c_mail_decoder::decode k_mail_over.
//
// DoWork runs in the title's thread. When a timer expires, the kernel runs a deferred procedure call in the middle of whatever
// thread is running. The engine's timer calls DoDPCWork every 20 ms. Between frames the chat timer calls c_chat_mode::run_work,
// which decodes and encodes on a stack of its own. The headsets and the sound streams also
// call functions of the engine when a packet is done. KeRaiseIrqlToDpcLevel keeps deferred calls away while something is changed that both
// places use; KfLowerIrql lets them in again. A deferred call must save the state of the floating point unit before it computes with it.
//
// The class CXHVEngine and what begins with _XHV are the names the title sees; the rest is ours. The title must give a right port:
// only c_remote_talker::set_playback_priority checks it, and lets some wrong ones pass. A comment that begins with a number gives
// the offset.
#pragma once
#include <xboxkrnl/xboxkrnl.h>
#include "xl.h"
#include "atomic_numbers.h"
#include "win32_values.h"
#include "win32_functions.h"
#include "media_objects.h"
#include "controller_ports.h"
#include "device_types.h"
#include "title_memory.h"
#include "layout_checks.h"
#include "short_addresses.h"

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	int __stdcall QueryPerformanceCounter(LARGE_INTEGER *);
	int __stdcall QueryPerformanceFrequency(LARGE_INTEGER *);
}

#define k_not_used (-1)                // no port, no index
#define k_millisecond 10000            // in the kernel's unit of time, 100 ns
#define k_frame_time 20                // ms; everything here works in steps of that length

// the modes a local talker can be in; mode 3 does not exist
#define k_mode_inactive 0
#define k_mode_loopback 1
#define k_mode_chat 2
#define k_mode_mail 4
#define k_mode_count 5

// sizes in bytes. A headset takes and gives 16000 samples of 16 bits a second, a stream of a remote talker is played with 8000.
#define k_headset_rate 16000
#define k_stream_rate 8000             // also that of the voice mails
#define k_sample_bytes 2               // of a sample in the headset, a stream and a mail
#define k_headset_packet_samples 320
#define k_headset_packet_size 0x280    // 20 ms
#define k_headset_packet_count 2
#define k_headset_buffer_size 0x500    // both packets
#define k_effect_packet_size 0x500     // what the sound processor writes in 20 ms: 32 bits for a sample
#define k_stream_packet_size 0x140     // 20 ms
#define k_stream_packet_count 2
#define k_decoded_frames 2             // kept for a stream of chat or loopback: the one decoded last, and the one played next
#define k_chat_header_size 2           // four bits for the spurt, twelve for the packet
#define k_chat_code_size 8             // a frame of the codec
#define k_chat_packet_size 10
#define k_packet_number_mask 0xfff
#define k_no_packet_number 0xffff      // larger than any number of a packet
#define k_mail_over 1                  // what c_mail_decoder::decode returns at the end of a mail and after an error
#define k_mail_frames 3                // the mail codec decodes 60 ms at once
#define k_mail_ring_size 4             // packets of the headset that wait to be encoded for a mail
#define k_codec_stack_size 0x6000

// tags of the heap, which say who has a piece of memory: first for data, then for the objects of each class
#define k_tag_buffers 0x21             // sound data
#define k_tag_local_list 0x22          // lists of local talkers
#define k_tag_remote_list 0x23         // lists of remote talkers
#define k_tag_chat_encoder 0x8016
#define k_tag_chat_decoder 0x8017
#define k_tag_local_talker 0x8019
#define k_tag_engine 0x801a
#define k_tag_microphone_input 0x801b
#define k_tag_remote_talker 0x801c
#define k_tag_packet_queue 0x8024
#define k_tag_queued_packet 0x8025
#define k_tag_mail_encoder 0x8028
#define k_tag_mail_decoder 0x8029

#define WAVE_FORMAT_WMAVOICE9 10
#define k_speaker_front_center 4
#define _mixbin_front_center 2
#define k_priority_mute (-1)

#define k_speakers 4                   // in place of a port: the loudspeakers instead of a headphone
#define k_max_speaker_bins 4
#define k_usual_streams 16             // remote talkers heard at once until the title sets another number; fewer if max_remote_talkers is less
#define k_max_encoded_talkers 2        // local talkers whose voice is encoded in one frame
#define k_max_chat_work (k_max_encoded_talkers + k_usual_streams)
#define k_max_voice_time 340           // ms of voice after which a player's own headphone is quietest

// The number of a mix bin from its address in the sound processor's memory, which counts samples. The mix bins begin at 0x1400
// there, each has 32 samples.
#define MIXBIN_AT(offset) (((offset) - 0x1400) >> 5)
#define k_effect_gain 0x20             // offset of the loudness in the data of the headphone's effect
#define k_effect_one 8388607.0f        // 1 as a number of 24 bits

// the parameter of the callback for a changed headset
#define k_headset_inserted 0
#define k_headset_removed 1

#pragma pack(push, 4)
struct _XUID { ULONGLONG id; DWORD flags; };  // chat looks up a remote talker by id alone
CHECK_SIZE(_XUID, 0xc);
#pragma pack(pop)

// How a voice is changed, each from 0 to 1; a negative number leaves it as it is.
struct _XHV_VOICE_MASK          // s_voice_mask of chat_codec.h
{
	float spectrum;              // where the resonances of the voice lie: 0 high, as with a small head, 1 low, as with a large one
	float pitch;                 // 0 low, 1 high
	float whisper;               // how much of the voicing is left: 0 is a pure whisper
	float robot;                 // the one pitch that a robot always speaks with, 0 low, 1 high
};
CHECK_SIZE(_XHV_VOICE_MASK, 0x10);
struct _XHV_LOCAL_TALKER_STATUS { BOOL removed; BOOL talking; };
CHECK_SIZE(_XHV_LOCAL_TALKER_STATUS, 0x8);

struct _DSMIXBINS { DWORD count; s_mixbin_volume *entries; };
CHECK_SIZE(_DSMIXBINS, 0x8);

struct s_effect_state           // the parameter block of one effect in the sound processor's image
{
	byte unknown_00[0x14];       // nothing here looks at it
	DWORD mixbin_offset;         // 0x14  address of the mix bin that the voices for this headphone are played into, see MIXBIN_AT
	byte unknown_18[4];          // nothing here looks at it
	DWORD field_1c;              // set to 3 for the effects of the headphones; nothing here reads it
	DWORD gain;                  // 0x20  how loud, k_effect_one = 1; set_headphone_gain writes it through the sound library
	byte unknown_24[0x10];       // nothing here looks at it
	DWORD position;              // 0x34  where in its ring the effect writes next, bytes
};
CHECK_SIZE(s_effect_state, 0x38);

struct _DSEFFECTMAP             // 0x20 bytes: where an effect is, the same as s_effect_entry in dsound_hardware.h; sizes in bytes
{
	DWORD code;
	DWORD code_size;
	SHORT_POINTER(s_effect_state) state;    // 0x8
	DWORD state_size;
	DWORD second_data_address;    // 0x10: see s_effect_entry in dsound_hardware.h
	DWORD second_data_size;
	SHORT_POINTER(void) scratch; // 0x18  of a headphone's effect: the ring that it writes, 32 bits for a sample
	DWORD scratch_size;          // 0x1c
};
CHECK_SIZE(_DSEFFECTMAP, 0x20);

// Where the effects of an image are; dsound_hardware.h says more.
struct s_effects_layout { DWORD count; DWORD scratch_size; _DSEFFECTMAP maps[1]; };
CHECK_SIZE(s_effects_layout, 0x28);

struct _XHV_RUNTIME_PARAMS      // 0x24 bytes
{
	DWORD max_remote_talkers;    // 0x0
	DWORD max_local_talkers;     // 0x4
	DWORD max_packets;           // 0x8  encoded packets that are kept for the title between two calls of DoWork, for each port
	DWORD unknown_0c;            // the game gives 0; nothing reads it
	s_effects_layout *effects;   // 0x10
	DWORD first_effect;          // 0x14  number of the headphones' effects in `effects`: this one for port 0, the next for port 1 and so on
	DWORD max_out_of_range;      // see s_queue_settings
	BOOL custom_detection;       // 0x1c  the title says whether somebody speaks, see ITitleXHV::microphone_data
	BOOL headphone;              // 0x20  play through the headphones in the inactive mode too; this needs `effects`, see headphone_packet_done
};
CHECK_SIZE(_XHV_RUNTIME_PARAMS, 0x24);

#pragma pack(push, 1)
struct s_wave_format            // 0x12 bytes: the public wave format (WAVEFORMATEX)
{
	word tag, channels;
	DWORD rate;                  // samples per second
	DWORD bytes_per_second;
	word block_size;             // bytes of one sample of all channels
	word bits;                   // of a sample
	word extra_size;             // bytes that follow
};
CHECK_SIZE(s_wave_format, 0x12);
#pragma pack(pop)

struct ITitleXHV                // what the title implements
{
	virtual HRESULT __stdcall packet_ready(DWORD port, DWORD size, void *data) = 0;
	virtual HRESULT __stdcall device_changed(DWORD port, DWORD event) = 0;
	virtual HRESULT __stdcall unknown_08() = 0;    // No caller here. The game supplies a three-argument function that returns E_NOTIMPL (0x55630).
	virtual HRESULT __stdcall microphone_data(DWORD port, DWORD size, void *data, BOOL *talking) = 0;
	virtual HRESULT __stdcall mail_recorded(DWORD port, DWORD duration, DWORD size) = 0;
	virtual HRESULT __stdcall mail_stopped(DWORD port) = 0;
};
CHECK_SIZE(ITitleXHV, 0x4);

struct s_device;                 // the sound device

struct s_stream_description     // 0x18 bytes
{
	DWORD flags;                   // k_voice_packets_at_once for a remote talker's stream
	DWORD packet_count;            // number of packets the stream can hold at once
	s_wave_format *format;
	packet_function callback;
	void *context;
	const _DSMIXBINS *mixbins;
};
CHECK_SIZE(s_stream_description, 0x18);

extern "C"
{
	// sound library
	HRESULT __stdcall DirectSoundCreate(void *unused, s_device **out, void *unused_2);
	ULONG __stdcall IDirectSound_Release(s_device *);
	HRESULT __stdcall IDirectSound_SetEffectData(s_device *, DWORD effect, DWORD offset, const void *data, DWORD size, DWORD flags);
	HRESULT __stdcall IDirectSound_SetMixBinHeadroom(s_device *, DWORD mixbin, DWORD headroom);
	HRESULT __stdcall IDirectSoundStream_SetHeadroom(c_media_object *stream, DWORD headroom);
	HRESULT __stdcall IDirectSoundStream_SetMixBinVolumes(c_media_object *stream, const _DSMIXBINS *);
	HRESULT __stdcall IDirectSoundStream_FlushEx(c_media_object *stream, unsigned __int64 time, DWORD flags);
	void __stdcall DirectSoundDoWork();
	HRESULT __stdcall IDirectSoundStream_SetMixBins(c_media_object *stream, const _DSMIXBINS *);
	HRESULT __stdcall sound_create_stream(const s_stream_description *, c_media_object **out);
}
// devices
DWORD __stdcall input_get_devices(s_device_type *, DWORD *previous, DWORD *exchanged);
HRESULT __stdcall headset_open(s_device_type *, DWORD port, DWORD packet_count, const s_wave_format *,
	packet_function callback, void *context, c_media_object **out);

struct s_chat_codec;
struct s_chat_codec_io       // 0x18 bytes: one call of the chat codec; the same as in chat_codec.h
{
	void *samples;               // read by the encoder, written by the decoder
	DWORD sample_count;          // the decoder writes the lower half only, so the caller clears it before
	void *bits;                  // 0x8  the encoded frame
	word size;                   // ring size in bytes. The voice engine counts an extra byte when decoding to distinguish full from empty
	word read_byte;              // where the decoder reads
	byte read_bit;               // 0x10  0 to 7 from the low bit
	byte pad_11;
	word write_byte;             // where the encoder writes, and where the data for the decoder ends
	byte write_bit;              // 0x14  0 to 7 from the low bit
	byte pad_15[3];
};
CHECK_SIZE(s_chat_codec_io, 0x18);
// How the encoder changes a voice; all 0 = not at all. The engine only keeps it: chat_codec_make_voice_effect fills it, and
// chat_codec.h says what is in the 0x48 bytes that the codec uses.
struct s_voice_effect_block { DWORD values[21]; };
CHECK_SIZE(s_voice_effect_block, 0x54);

struct s_wma_format             // 0x40 bytes; the same as s_wmav_format in wmav_lib.h
{
	DWORD samples_per_second;    // 0x0
	DWORD bytes_per_second;      // 0x4
	word channels;               // 0x8
	word packet_size;            // 0xa  bytes
	word tag;                    // 0xc
	word sample_bytes;           // 0xe  always 2
	word frame_samples;          // 0x10
	word superframe_frames;      // 0x12
	word packet_superframes;     // 0x14
	word frame_parts;            // 0x16
	word buffer_packets;         // 0x18  over how many packets the encoder may save bits
	word pad_1a;
	DWORD lookahead_samples;     // 0x1c
	word lookahead_packets;      // 0x20
	word pad_22;
	DWORD field_24;              // 0x24  always 0; the decoder keeps a copy, which nothing reads
	DWORD mode;                  // 0x28  k_wmav_speech_only for recording. Playback takes the music flag from flags
	DWORD decoder_buffer_bits;   // 0x2c
	word music_options;          // 0x30  music decoder options. Recording writes 0. Playback reads the mail header
	word pad_32;
	DWORD flags;                 // 0x34  k_wmav_flag_... and the fields at k_wmav_..._bit in wmav_lib.h
	DWORD mode_tree[2];          // 0x38  three bits per mode. A value n means a code of 2(n + 1) bits
};
CHECK_SIZE(s_wma_format, 0x40);

#pragma pack(push, 1)
struct s_mail_wave_header       // 0x40 bytes, the "fmt " chunk of a voice mail: up to 0x24 the public wave format of WMA 9, then values of the codec
{
	word tag;                    // 0x0  WAVE_FORMAT_WMAVOICE9
	word channels;               // 0x2
	DWORD rate;                  // 0x4  samples per second
	DWORD bytes_per_second;      // 0x8
	word block_size;             // 0xc  bytes per encoded packet
	word bits;                   // 0xe  bits per decoded sample
	word extra_size;             // 0x10  bytes after this field
	word valid_bits;             // 0x12
	DWORD channel_mask;          // 0x14  k_speaker_front_center for mono
	DWORD reserved_18, reserved_1c; // 0
	word music_options;          // 0x20  the encode options of the public format, see s_wma_format
	word reserved_22;            // 0x22  0
	DWORD codec_flags;           // 0x24  k_wmav_flag_... and the packed fields of s_wma_format
	DWORD mode_tree[2];          // 0x28  three bits per mode as in s_wma_format
	DWORD field_30, field_34, field_38, field_3c; // set to 0; the decoder does not look at them
};
CHECK_SIZE(s_mail_wave_header, 0x40);
#pragma pack(pop)

struct s_wma_encoder;
struct s_wma_decoder;
extern "C"
{
	int __cdecl chat_codec_encode_16khz(void *codec, s_chat_codec_io *, s_voice_effect_block *effect);
	// The third parameter points to floats, see chat_codec.h. The engine always gives null, and declares it as the encoder has it, so that
	// call_chat_codec_on_stack takes both functions.
	int __cdecl chat_codec_decode(void *codec, s_chat_codec_io *, s_voice_effect_block *parameters);
	int __stdcall chat_codec_make_voice_effect(s_voice_effect_block *, const _XHV_VOICE_MASK *);
	word __cdecl voice_effect_from_mask(s_voice_effect_block *, const _XHV_VOICE_MASK *);
	int __cdecl chat_encoder_create(s_chat_codec **, DWORD mode);
	HRESULT __stdcall speech_encoder_create(s_wma_encoder **);
	void __stdcall speech_encoder_delete(s_wma_encoder *);
	HRESULT __stdcall speech_encoder_init_format(s_wma_format *, DWORD samples_per_second, word channels, DWORD bytes_per_second,
		word buffer_packets, int mode);
	// The pointers behind `written` may be null, and the engine gives 0 for all arguments there.
	HRESULT __stdcall speech_encoder_encode(s_wma_encoder *, const void *in, DWORD input_size, DWORD *used, __int64 time,
		byte *packet, DWORD packet_size, DWORD *written, int *samples, __int64 *packet_time, short *output, DWORD output_size,
		DWORD *output_written, void *reserved);
	HRESULT __stdcall speech_encoder_flush(s_wma_encoder *, byte *packet, DWORD packet_size, DWORD *written, int *samples,
		__int64 *packet_time, short *output, int output_size, DWORD *output_written, void *reserved);
	HRESULT __stdcall speech_decoder_create(s_wma_decoder **);
	void __stdcall speech_decoder_delete(s_wma_decoder *);
	HRESULT __stdcall speech_decoder_init(s_wma_decoder *, s_wma_format *);
	HRESULT __stdcall speech_decoder_begin_flush(s_wma_decoder *);
	HRESULT __stdcall speech_decoder_decode(void *codec, byte *data, DWORD bytes, DWORD *used, int is_new_block, __int64 time, DWORD *samples);
	int __stdcall speech_decoder_get_samples(void *codec, DWORD *samples, byte *buffer, DWORD bytes, DWORD *written, __int64 *time);
	int __stdcall chat_encoder_open(s_chat_codec **, DWORD mode);
	int __stdcall chat_decoder_open(s_chat_codec **, DWORD want_parameters);
	int __stdcall chat_encoder_close(s_chat_codec **);
	int __stdcall chat_decoder_close(s_chat_codec **);
	HRESULT __stdcall speech_encoder_set_up(s_wma_encoder *, s_wma_format *);
}

// Returns a number other than zero while a deferred procedure call runs on this processor.
inline DWORD in_deferred_call()
{
	__asm mov eax, fs:[0x58]
}

// Stores `value` and returns the old one, in one step that no other thread or deferred call can interrupt; atomic_numbers.h has more such steps.
inline LONG exchange(volatile LONG *target, LONG value)
{
	__asm
	{
		mov edx, value
		mov ecx, target
		mov eax, [ecx]
again:
		cmpxchg [ecx], edx
		jne again
	}
}

// The same for an address.
inline void *exchange(void *volatile *target, void *value)
{
	__asm
	{
		mov edx, value
		mov ecx, target
		mov eax, [ecx]
again:
		cmpxchg [ecx], edx
		jne again
	}
}

void *__stdcall voice_engine_allocate(unsigned int size, DWORD tag);
void __stdcall voice_engine_free(void *, DWORD tag);
HRESULT __stdcall codec_stack_create();
int __stdcall call_chat_codec_on_stack(void *stack, int (__cdecl *function)(void *, s_chat_codec_io *, s_voice_effect_block *),
	s_chat_codec *codec, s_chat_codec_io *block, s_voice_effect_block *effect);
int __stdcall call_mail_decode_on_stack(void *stack, HRESULT (__stdcall *function)(void *, byte *, DWORD, DWORD *, int, __int64, DWORD *),
	void *codec, byte *data, DWORD bytes, DWORD *used, int is_new_block, __int64 time, DWORD *samples);
int __stdcall call_mail_take_samples_on_stack(void *stack, int (__stdcall *function)(void *, DWORD *, byte *, DWORD, DWORD *, __int64 *),
	void *codec, DWORD *samples, byte *buffer, DWORD bytes, DWORD *written, __int64 *time);
void __stdcall codec_stack_free();

// The memory of a class. `new` returns null if there is none left, and throw() says so: without it a compiler may take for granted that there is an
// object.
#define XHV_HEAP(tag) \
	static void *operator new(size_t size) throw() { return voice_engine_allocate(size, tag); } \
	static void *operator new[](size_t size) throw() { return voice_engine_allocate(size, tag); } \
	static void operator delete(void *p) { voice_engine_free(p, tag); } \
	static void operator delete[](void *p) { voice_engine_free(p, tag); }

// how far recording (c_local_talker) or playing (c_remote_talker) a voice mail is
enum e_mail
{
	_mail_off,                    // the talker is not in the mail mode
	_mail_recording,
	_mail_playing,
	_mail_ending,                 // the work of this mail must still be finished
	_mail_idle
};

// what happened to a headset since apply_device_changes looked
enum e_change
{
	_change_none,
	_change_removed,
	_change_inserted,
	_change_exchanged             // removed, and one inserted again
};

class c_mode;
class c_local_talker;
class c_remote_talker;

struct s_encoder_input      // 0x68 bytes
{
	s_encoder_input();
	byte spurt;                  // 0x0  number of the spurt; four bits of it go into a packet
	word packet_number;          // 0x2  number of the frame in the last packet, 12 bits; nothing reads it
	DWORD spurt_time;            // 0x4  milliseconds of voice in this spurt
	BOOL talking;                // 0x8  the title's answer or the detector's, which includes up to 200 ms of quiet
	BOOL was_talking;            // 0xc  previous value of talking, saved only by the detector
	DWORD silence_time;          // 0x10  milliseconds since the last loud packet or since the detector started
	s_voice_effect_block voice_effect; // 0x14
};
CHECK_SIZE(s_encoder_input, 0x68);

class c_chat_encoder             // 0x70 bytes
{
public:
	XHV_HEAP(k_tag_chat_encoder)
	c_chat_encoder();
	~c_chat_encoder() { close(); }
	HRESULT open();
	HRESULT encode(byte *in, DWORD frame_number, byte *out);
	HRESULT set_voice_mask(const _XHV_VOICE_MASK *);
	BOOL detect_voice(byte *);
	void close();
protected:
	BOOL is_loud(byte *, DWORD limit);
public:
	s_chat_codec *codec;         // 0x0
	s_encoder_input input;       // 0x4
	DWORD threshold;             // 0x6c  a sample counts as loud if its absolute value exceeds this limit
};
CHECK_SIZE(c_chat_encoder, 0x70);

class c_mail_encoder          // 0x184 bytes
{
public:
	XHV_HEAP(k_tag_mail_encoder)
	c_mail_encoder() : codec(0) {}
	~c_mail_encoder() { close(); }
	void close();
	HRESULT encode(byte *in, byte *out, DWORD size, DWORD *written);
	HRESULT flush(byte *out, DWORD size, DWORD *written);
	DWORD write_header(byte *, DWORD size);
	void write_sizes(byte *, DWORD size);
	HRESULT open(BOOL restart);

	s_wma_encoder *codec;        // 0x0
	s_wma_format format;         // 0x4
	short samples[k_headset_packet_samples / 2]; // 0x44  a frame at half the headset's rate
};
CHECK_SIZE(c_mail_encoder, 0x184);

class c_chat_decoder             // 4 bytes
{
public:
	XHV_HEAP(k_tag_chat_decoder)
	c_chat_decoder() : codec(0) {}
	~c_chat_decoder() { close(); }
	void close();
	HRESULT open();
	HRESULT decode(byte *in, byte *out);

	s_chat_codec *codec;
};
CHECK_SIZE(c_chat_decoder, 0x4);

class c_mail_decoder          // 0x58 bytes
{
public:
	XHV_HEAP(k_tag_mail_decoder)
	c_mail_decoder() : codec(0), is_new_block(1), data(0), remaining(0), chunk(0), is_ending(0) {}
	~c_mail_decoder() { close(); }
	void close();
	HRESULT decode(byte *out, DWORD size);
	HRESULT read_header(const byte *, DWORD size);
	HRESULT create_codec();
	HRESULT open(const byte *, DWORD size);

	s_wma_decoder *codec;        // 0x0
	s_wma_format format;         // 0x4
	DWORD is_new_block;          // 0x44  the data at `data` begins a block of the codec
	byte *data;                  // 0x48  next encoded byte
	DWORD remaining;             // 0x4c  unread bytes in the mail, including the rest of this packet
	DWORD chunk;                 // 0x50  unread bytes in this packet
	DWORD is_ending;             // all data was read; the codec gives what it still holds
};
CHECK_SIZE(c_mail_decoder, 0x58);

class c_microphone_input          // 0x94 bytes
{
public:
	XHV_HEAP(k_tag_microphone_input)
	class c_packet_buffer                  // 0xc bytes
	{
	public:
		c_packet_buffer() : data(0), frame_number(0), size(0) {}
		~c_packet_buffer() { voice_engine_free(data, k_tag_buffers); }
		HRESULT allocate(DWORD bytes);
		byte *data;
		DWORD frame_number;      // 12 bits
		DWORD size;                // capacity in bytes
	};
	c_microphone_input(BOOL custom_detection);
	~c_microphone_input();
	void clean_up();      // does nothing
	HRESULT open();
	HRESULT open_encoder();
	void close_encoder();
	HRESULT open_mail_encoder();
	void close_mail_encoder();
	HRESULT add_packet(byte *, BOOL is_talking);
	byte *encode_packet();
	HRESULT encode_mail(byte *out, DWORD size, DWORD *written);
	HRESULT flush_mail(byte *out, DWORD size, DWORD *written);
	void detect_voice();
	BOOL process_chat_frame();
	BOOL process_mail_frame();
	BOOL skip_frame();
	BOOL process_loopback_frame();
	HRESULT start_mail(byte *buffer, DWORD size);
	void finish_mail(byte *buffer, DWORD size);
	HRESULT set_voice_mask(const _XHV_VOICE_MASK *);
	BOOL is_voice_detected();
private:
	BOOL take_packet();
public:
	c_packet_buffer input[k_headset_packet_count]; // 0x0
	DWORD input_index;           // 0x18  next slot the microphone fills
	DWORD output_index;          // 0x1c  next slot take_packet copies, even if no new packet has arrived
	c_chat_encoder *encoder;     // 0x20
	c_packet_buffer output;      // 0x24
	c_packet_buffer encoded;     // 0x30
	DWORD frame_number;          // 0x3c  of the next frame, 12 bits
	BOOL talking;                // 0x40  the title's answer for the latest packet, which may differ from the one in output
	BOOL custom_detection;       // 0x44
	c_mail_encoder *mail_encoder; // 0x48
	c_packet_buffer mail_input[k_mail_ring_size]; // 0x4c
	c_packet_buffer mail_output; // 0x7c
	DWORD mail_input_index;      // 0x88  next slot process_mail_frame fills
	DWORD mail_output_index;     // 0x8c  next slot encode_mail reads
	BOOL restarts_codec;         // 0x90  always 1, so each mail begins with a new codec
};
CHECK_SIZE(c_microphone_input, 0x94);

class c_local_talker              // 0x7c bytes
{
public:
	XHV_HEAP(k_tag_local_talker)
	c_local_talker();
	~c_local_talker();
	HRESULT set_mode(void *new_mode);
	HRESULT get_status(_XHV_LOCAL_TALKER_STATUS *);
	void switch_mode(c_mode *);
	HRESULT handle_removal();
	HRESULT handle_insertion();
	HRESULT note_removal();
	HRESULT note_insertion();
	void apply_device_changes(ITitleXHV *);
	HRESULT start_headphone();
	HRESULT start_microphone();
	HRESULT prepare();
	void skip_frame();
	void shut_down();
	HRESULT prepare_loopback();
	void shut_down_loopback();
	void process_loopback_frame(c_remote_talker *);
	HRESULT prepare_chat();
	void shut_down_chat();
	HRESULT detect_voice();
	void encode_packet();
	void send_packets(ITitleXHV *);
	void forget_packets();
	HRESULT set_voice_mask(const _XHV_VOICE_MASK *);
	HRESULT prepare_mail();
	void shut_down_mail();
	BOOL process_mail_frame();
	BOOL count_mail_frame();
	void encode_mail();
	void finish_mail();
	HRESULT start_mail(DWORD duration, DWORD size, byte *buffer);
	HRESULT stop_mail();
	void flush_mail();
	HRESULT close_headset();
	static void __stdcall microphone_callback(void *talker, void *context, DWORD status);
	static void __stdcall headphone_callback(void *talker, void *context, DWORD status);
private:
	// Allocates the buffer of the headphone, if there is none yet. Returns false if there is no memory.
	__forceinline BOOL allocate_headphone_buffer()
	{
		if (headphone_buffer == 0)
			headphone_buffer = (byte *)voice_engine_allocate(k_headset_buffer_size, k_tag_buffers);
		return headphone_buffer != 0;
	}
	HRESULT get_microphone_packet(s_media_packet *, DWORD index);
	HRESULT get_headphone_packet(s_media_packet *, DWORD index);
	void microphone_packet_done(void *);
	void headphone_packet_done(void *);
public:
	DWORD port;                  // 0x0  k_not_used or 0 to 3
	c_media_object *microphone;  // 0x4
	c_media_object *headphone;   // 0x8
	DWORD unknown_0c;            // nothing uses it
	byte *microphone_buffer;     // 0x10
	byte *headphone_buffer;      // 0x14
	c_microphone_input *input;   // 0x18
	c_mode *mode;                // 0x1c
	c_mode *previous_mode;       // 0x20
	volatile BOOL removed;       // 0x24
	volatile DWORD change;       // 0x28  _change_...
	DWORD source_offset;         // 0x2c  where to read next in the ring of the headphone's effect, bytes
	DWORD voice_time;            // 0x30  ms, grows with voice and falls with silence; the longer, the quieter the headphone (0 to k_max_voice_time)
	byte *packets;               // 0x34  encoded ones for the title, a ring
	DWORD max_packets;           // 0x38  size of the ring
	volatile LONG packet_index;  // 0x3c  the place that is written next
	volatile LONG packet_count;  // 0x40  packets written since the ring was emptied, also when it is full
	DWORD field_44, field_48, field_4c;    // from here to 0x60: cleared at the start; nothing else uses them
	DWORD field_50, field_54, field_58, field_5c, field_60;
	DWORD mail_state;            // 0x64  _mail_...
	byte *mail_buffer;           // 0x68
	DWORD mail_written;          // 0x6c  bytes, with the header
	DWORD mail_size;             // 0x70  capacity of mail_buffer in bytes, including the header
	DWORD mail_max_time;         // 0x74  ms rounded down to whole frames
	DWORD mail_time;             // 0x78  ms
};
CHECK_SIZE(c_local_talker, 0x7c);

struct s_queue_settings              // 0x28 bytes
{
	DWORD packet_time;           // 0x0  ms per packet, 0 selects k_frame_time
	DWORD packet_size;           // 0x4  bytes including the chat header
	DWORD max_delay;             // ms, also the size of the queue; 0 = 500
	DWORD min_delay;             // ms; 0 = 80
	DWORD initial_delay;         // ms; 0 = 240
	DWORD pad_14;
	double wanted_loss;          // share of packets that may come too late; 0 = 0.005
	DWORD max_out_of_range;      // after more packets than that in a row with a wrong number the queue starts over; 0 = 10
	DWORD pad_24;
};
CHECK_SIZE(s_queue_settings, 0x28);

struct s_queued_packet             // 0x18 bytes
{
	XHV_HEAP(k_tag_queued_packet)
	s_queued_packet();
	~s_queued_packet() {}
	ULONGLONG time;              // 0x0  ms from c_packet_queue::start_time; it is played when `delay` has passed after that
	byte *data;                  // 0x8
	s_queued_packet *previous;   // 0xc
	s_queued_packet *next;       // 0x10
};
CHECK_SIZE(s_queued_packet, 0x18);

struct s_last_packet            // a copy of the last packet played, to fill one gap
{
	s_last_packet() : data(0), used(0) {}
	void free();
	BOOL allocate(DWORD size);
	byte *data;
	BOOL used;                     // 0 allows one repeat with the next packet number
};
CHECK_SIZE(s_last_packet, 0x8);

class c_packet_queue             // 0xb0 bytes
{
public:
	XHV_HEAP(k_tag_packet_queue)
	enum e_packet_state { _packet_valid, _packet_late, _packet_out_of_range };
	c_packet_queue() :
		records(0), memory(0), free_list(0), first(0), last(0), output_time(0), start_time(0), start_index(k_no_packet_number),
		in_use(0), started(0), losses(0), synchronized(1), out_of_range(0), max_out_of_range(0)
	{
		frequency.QuadPart = 0;
	}
	~c_packet_queue() { shut_down(); }
	HRESULT open(s_queue_settings *);
	HRESULT flush();
	HRESULT add_packet(byte *);
	HRESULT take_packet(byte *, DWORD *size);
	BOOL is_delay_over();
protected:
	ULONGLONG get_time();
	void set_delay(ULONGLONG);
	static void __stdcall set_common_start(ULONGLONG, DWORD);
	static ULONGLONG __stdcall round_to_common_start(ULONGLONG);
	void set_defaults(s_queue_settings *);
	e_packet_state get_packet_time(DWORD, ULONGLONG *);
	s_queued_packet *take_first(s_queued_packet **head, s_queued_packet **tail);
	BOOL has_packet_at(ULONGLONG time);
	HRESULT insert(s_queued_packet *);
	s_queued_packet *take_due_packet(BOOL *);
	void add_free(s_queued_packet *);
	// Moves all waiting packets to the list of free ones.
	__forceinline void free_waiting_packets()
	{
		while (in_use)
		{
			s_queued_packet *record = take_first(&first, &last);
			in_use--;
			add_free(record);
		}
	}
	void adapt_delay();
	void shut_down();
	void restart(DWORD);
	s_queued_packet *take_free();
public:
	s_queued_packet *records;    // 0x0  record_count of them
	byte *memory;                // 0x4  packet data, packet_size bytes per record
	DWORD record_count;          // 0x8  max_delay divided by packet_time, rounded down
	DWORD packet_time;           // 0xc  ms per packet
	DWORD packet_size;           // 0x10  bytes including the chat header
	s_queued_packet *free_list;  // 0x14
	s_queued_packet *first;      // 0x18  the packets that wait, by their time
	s_queued_packet *last;       // 0x1c
	ULONGLONG output_time;       // 0x20  ms, of the packet that is played next
	ULONGLONG start_time;        // 0x28  performance counter in ms at the queue's origin. Add output_time and delay for the next deadline
	DWORD start_index;           // 0x30  number of the packet whose time is 0, 12 bits
	DWORD pad_34;
	ULONGLONG delay;             // 0x38  ms added to each packet's scheduled time
	ULONGLONG initial_delay;     // 0x40  ms
	DWORD delay_packets;         // 0x48  `delay` in packets
	DWORD max_delay_packets;     // longest delay; packets further off are out of range
	DWORD min_delay_packets;     // shortest delay, the one of losses[0]
	DWORD in_use;                // 0x54  packets that wait, from `first` to `last`
	BOOL started;                // 0x58  a packet has come since the queue was made or emptied
	double *losses;              // 0x5c: for each delay the share of packets that came too late with it, 1 = all; untried: wanted_loss
	DWORD loss_count;            // 0x60  one entry per delay from min_delay_packets through max_delay_packets
	DWORD pad_64;
	double wanted_loss;          // the delay is chosen so that this share comes too late
	double packet_weight;        // how much a packet counts in `losses`: its part of 30 seconds
	double last_weight;          // weight of the last spurt; nothing reads it
	DWORD received;              // 0x80  arrivals counted for loss, even late or out of range. Rejected duplicates are subtracted
	byte spurt;                  // 0x84  four bits from the packet header. A change triggers adapt_delay
	byte pad_85[3];
	DWORD late;                  // 0x88  packets of this spurt that came too late
	DWORD pad_8c;
	LARGE_INTEGER frequency;     // 0x90  performance counter ticks per second
	BOOL synchronized;           // 0x98  start at a multiple of the packet time counted from the first queue; always 1
	s_last_packet last_packet;   // 0x9c
	DWORD out_of_range;          // 0xa4  consecutive arrivals outside the range of expected packet numbers
	DWORD max_out_of_range;      // 0xa8  restart when out_of_range exceeds this count
	DWORD pad_ac;
};
CHECK_SIZE(c_packet_queue, 0xb0);

class c_remote_talker             // 0x60 bytes
{
public:
	XHV_HEAP(k_tag_remote_talker)
	c_remote_talker() :
		decoder(0), queue(0), packet_size(0), stream(0), stream_buffer(0), packet(0), samples(0), mixbin_volumes(0), packet_was_due(0),
		talking(0), index(k_not_used), mail_decoder(0), mail_part(0), state(_mail_idle)
	{
		memset(&xuid, 0, sizeof(xuid));
		memset(&mixbins, 0, sizeof(mixbins));
	}
	~c_remote_talker() {}
	void reset();
	// Waits until the stream plays no more; a paused one counts as stopped, too. `status` gets its last status.
	__forceinline void wait_until_stopped(DWORD *status)
	{
		do
		{
			DirectSoundDoWork();
			stream->get_status(status);
		} while (*status & k_stream_playing);
	}
	void start_stream();
	void close_stream();
	HRESULT open_stream(_DSMIXBINS *, DWORD max_mixbins, DWORD frame_count);
	HRESULT prepare_loopback(_DSMIXBINS *);
	void process_loopback_frame();
	HRESULT prepare_chat(_DSMIXBINS *);
	void shut_down_chat();
	HRESULT prepare_mail(_DSMIXBINS *);
	void shut_down_mail();
	HRESULT submit_packets(void *, DWORD size);
	void get_stream_packet(s_media_packet *, DWORD number);
	void fetch_packet();
	void decode_packet();
	// In place of decode_packet: the next frame is silence.
	__forceinline void prepare_silence() { memset(samples, 0, k_stream_packet_size); talking = 0; }
	// Has the stream stop playing a mail; finish_mail must follow.
	__forceinline void begin_mail_end() { state = _mail_ending; IDirectSoundStream_FlushEx(stream, 0, k_flush_later); }
	void free_packet_and_samples();
	void mail_packet_done(void *);
	void chat_packet_done(void *);
	DWORD get_first_priority();
	HRESULT set_playback_priority(DWORD port, DWORD priority);
	HRESULT set_mixbin_mapping(DWORD port, const _DSMIXBINS *);
	void mute_port(DWORD port);
	void unmute_port(DWORD port);
	HRESULT play_mail(DWORD size, const byte *data, BOOL speakers);
	void stop_mail();
	void finish_mail();
	static void __stdcall chat_callback(void *talker, void *context, DWORD status);
	static void __stdcall mail_callback(void *talker, void *context, DWORD status);

	_XUID xuid;                  // 0x0
	c_chat_decoder *decoder;     // 0xc
	c_packet_queue *queue;       // 0x10
	DWORD packet_size;           // 0x14  encoded bytes returned by the queue, 0 if nothing was due or a gap could not be filled
	c_media_object *stream;      // 0x18
	byte *stream_buffer;         // 0x1c
	byte *packet;                // 0x20  last encoded packet fetched. A zero packet_size leaves it in place
	byte *samples;               // 0x24  decoded samples for two chat frames or three mail frames
	DWORD priorities[k_port_count + 1]; // 0x28  for each headphone and for the speakers. Lowest wins. k_priority_mute silences that output
	s_mixbin_volume *mixbin_volumes; // 0x3c
	_DSMIXBINS mixbins;          // 0x40  the outputs, `mixbin_volumes`: in the chat mode the four headphones, then the speakers; else one headphone
	BOOL packet_was_due;         // since `reset` it was time for a packet at least once; nothing reads it
	volatile BOOL talking;       // 0x4c  set by decode_packet and cleared by reset or prepare_silence
	DWORD index;                 // 0x50  k_not_used, or the place in c_chat_mode::remote_memory
	c_mail_decoder *mail_decoder; // 0x54
	DWORD mail_part;             // which third of the decoded 60 ms of a mail is played next
	DWORD state;                 // 0x5c  _mail_...
};
CHECK_SIZE(c_remote_talker, 0x60);

class c_mode                 // 0x10 bytes
{
public:
	virtual DWORD get_id();
	virtual HRESULT prepare_talker(c_local_talker *) = 0;
	virtual void shut_down();
	virtual void release_talker(c_local_talker *) = 0;
	virtual void process_frame() = 0;
	virtual HRESULT check_enabled() = 0;
	virtual BOOL uses_headphone();
	virtual HRESULT register_remote(_XUID);
	virtual HRESULT unregister_remote(_XUID);
	virtual HRESULT get_remotes(DWORD *count, _XUID *);
	virtual HRESULT open();
	virtual void add_talker(c_local_talker *);
	virtual void remove_talker(c_local_talker *);
	virtual void reset_talker(c_local_talker *);
	virtual void do_work();
	virtual HRESULT submit_packets(_XUID, void *, DWORD size);
	virtual HRESULT unknown_40(DWORD);    // No caller here. All modes return E_FAIL.
	virtual DWORD unknown_44();   // No caller here. All modes return 0.
	virtual BOOL is_talking(_XUID);
	virtual HRESULT set_mixbin_mapping(_XUID, DWORD port, const _DSMIXBINS *);
	virtual HRESULT set_mixbin_volumes(_XUID, const _DSMIXBINS *);
	virtual HRESULT set_voice_mask(c_local_talker *, const _XHV_VOICE_MASK *);
	virtual HRESULT set_playback_priority(_XUID, DWORD port, DWORD priority);
	virtual HRESULT set_max_streams(DWORD);
	virtual HRESULT record_mail(c_local_talker *, DWORD duration, DWORD size, byte *buffer);
	virtual HRESULT play_mail(c_local_talker *, DWORD size, const byte *data, BOOL speakers);
	virtual HRESULT stop_mail(c_local_talker *, BOOL notify);

	DWORD max_talkers;           // 0x4
	c_local_talker **talkers;    // 0x8
	DWORD talker_count;          // 0xc
};
CHECK_SIZE(c_mode, 0x10);

class c_inactive_mode : public c_mode
{
public:
	virtual HRESULT prepare_talker(c_local_talker *);
	virtual void release_talker(c_local_talker *);
	virtual void process_frame();
	virtual HRESULT check_enabled();
};
CHECK_SIZE(c_inactive_mode, 0x10);

class c_loopback_mode : public c_mode      // 0x18 bytes
{
public:
	virtual DWORD get_id();
	virtual HRESULT prepare_talker(c_local_talker *);
	virtual void shut_down();
	virtual void release_talker(c_local_talker *);
	virtual void process_frame();
	virtual HRESULT check_enabled();
	virtual BOOL uses_headphone();
	virtual HRESULT open();
	virtual void reset_talker(c_local_talker *);
	virtual HRESULT set_voice_mask(c_local_talker *, const _XHV_VOICE_MASK *);
	HRESULT open_sound();

	s_device *device;            // 0x10
	c_remote_talker *remotes;    // 0x14  one for each port
};
CHECK_SIZE(c_loopback_mode, 0x18);

class c_chat_mode : public c_mode     // 0x108 bytes
{
public:
	virtual DWORD get_id();
	virtual HRESULT prepare_talker(c_local_talker *);
	virtual void shut_down();
	virtual void release_talker(c_local_talker *);
	virtual void process_frame();
	virtual HRESULT check_enabled();
	virtual BOOL uses_headphone();
	virtual HRESULT register_remote(_XUID);
	virtual HRESULT unregister_remote(_XUID);
	virtual HRESULT get_remotes(DWORD *count, _XUID *);
	virtual HRESULT open();
	virtual void add_talker(c_local_talker *);
	virtual void remove_talker(c_local_talker *);
	virtual void do_work();
	virtual HRESULT submit_packets(_XUID, void *, DWORD size);
	virtual BOOL is_talking(_XUID);
	virtual HRESULT set_mixbin_mapping(_XUID, DWORD port, const _DSMIXBINS *);
	virtual HRESULT set_mixbin_volumes(_XUID, const _DSMIXBINS *);
	virtual HRESULT set_voice_mask(c_local_talker *, const _XHV_VOICE_MASK *);
	virtual HRESULT set_playback_priority(_XUID, DWORD port, DWORD priority);
	virtual HRESULT set_max_streams(DWORD);

	HRESULT open_sound();
	HRESULT set_headphone_gain(DWORD port, float gain);
	void run_work(BOOL all);
	void mute_port(c_local_talker *);
	void unmute_port(c_local_talker *);
private:
	void schedule_encoding(c_local_talker *);
	void schedule_decoding(c_remote_talker *);
	void unschedule_encoding(c_local_talker *);
	void unschedule_decoding(c_remote_talker *);
	__forceinline void unschedule(void *talker, DWORD time);
	void schedule_local_talkers();
	void schedule_remote_talkers();
	c_remote_talker *find_remote(_XUID);
	DWORD find_remote_index(_XUID);
	c_remote_talker *take_free_remote();
	void sort_remote(DWORD index);
	HRESULT detect_voices();
	HRESULT fetch_packets();
	void move_samples();
	static void __stdcall timer_expired(_KDPC *, void *, void *, void *);
public:
	enum e_work { _work_encode = 1, _work_decode = 2 };
	struct s_work { DWORD type; void *talker; }; // _work_encode a c_local_talker, _work_decode a c_remote_talker

	c_remote_talker *remote_memory; // 0x10
	DWORD remote_count;          // 0x14  how many are registered
	DWORD max_remotes;           // 0x18  size of remote_memory
	DWORD max_streams;           // 0x1c  limit on how many remote voices can play at once
	c_remote_talker **remotes;   // 0x20  those who are registered, the most important ones first, as far as sort_remote keeps that order
	s_device *device;            // 0x24
	KTIMER timer;                // 0x28
	KDPC dpc;                    // 0x50
	s_work work[k_max_chat_work]; // 0x6c
	DWORD work_count;            // 0xfc
	DWORD work_time;             // 0x100  how long the queued work takes: in half milliseconds while process_frame queues it, then in ms
};
CHECK_SIZE(c_chat_mode, 0x108);

class c_mail_mode : public c_mode     // 0x9c bytes
{
public:
	virtual DWORD get_id();
	virtual HRESULT prepare_talker(c_local_talker *);
	virtual void shut_down();
	virtual void release_talker(c_local_talker *);
	virtual void process_frame();
	virtual HRESULT check_enabled();
	virtual BOOL uses_headphone();
	virtual HRESULT open();
	virtual void add_talker(c_local_talker *);
	virtual void remove_talker(c_local_talker *);
	virtual void reset_talker(c_local_talker *);
	virtual void do_work();
	virtual HRESULT record_mail(c_local_talker *, DWORD duration, DWORD size, byte *buffer);
	virtual HRESULT play_mail(c_local_talker *, DWORD size, const byte *data, BOOL speakers);
	virtual HRESULT stop_mail(c_local_talker *, BOOL notify);

	BOOL is_queued(DWORD type, void *value);
	HRESULT open_sound();
	void queue_playback_end(DWORD port);
	void queue_recording_end(c_local_talker *);
	void queue_frame(c_local_talker *);
	void queue_stop(c_local_talker *);

	enum e_mail_work
	{
		_mail_work_frame = 1,        // encode a frame
		_mail_work_stopped = 4,      // the title stopped the recording: tell it so
		_mail_work_played = 5,       // a mail was played to its end or stopped: close the decoder and tell the title
		_mail_work_recorded = 6,     // the recording has ended, by itself or not: finish the data and give the mail to the title
		k_max_mail_work = 8
	};
	struct s_work { DWORD type; void *value; }; // the c_local_talker, for _mail_work_played the port

	s_device *device;            // 0x10
	c_remote_talker *remotes;    // 0x14  one for each port
	s_work work[k_max_mail_work];  // 0x18
	s_work done[k_max_mail_work];  // 0x58  the copy that do_work goes through
	DWORD work_count;            // 0x98
};
CHECK_SIZE(c_mail_mode, 0x9c);

namespace XHVNamespace
{
class CXHVEngine                // 0x80 bytes
{
public:
	XHV_HEAP(k_tag_engine)
	CXHVEngine();
	~CXHVEngine() { ShutdownEngine(); }
	_DSEFFECTMAP *GetEffectMap(DWORD index);
	HRESULT __stdcall EnableProcessingMode(void *mode_object);
	HRESULT __stdcall RegisterLocalTalker(DWORD port);
	HRESULT __stdcall UnregisterLocalTalker(DWORD port);
	HRESULT __stdcall SetProcessingMode(DWORD port, void *mode);
	HRESULT __stdcall SetVoiceMask(DWORD port, const _XHV_VOICE_MASK *);
	HRESULT __stdcall GetLocalTalkerStatus(DWORD port, _XHV_LOCAL_TALKER_STATUS *);
	HRESULT __stdcall RegisterRemoteTalker(_XUID);
	HRESULT __stdcall UnregisterRemoteTalker(_XUID);
	HRESULT __stdcall GetRemoteTalkers(DWORD *count, _XUID *);
	HRESULT __stdcall SubmitIncomingVoicePacket(_XUID, void *, DWORD size);
	BOOL __stdcall IsTalking(_XUID);
	HRESULT __stdcall SetMixBinMapping(_XUID, DWORD port, const _DSMIXBINS *);
	HRESULT __stdcall SetPlaybackPriority(_XUID, DWORD port, DWORD priority);
	HRESULT __stdcall SetMaxPlaybackStreamsCount(DWORD);
	HRESULT __stdcall VoiceMailRecord(DWORD port, DWORD duration, DWORD size, byte *buffer);
	HRESULT __stdcall VoiceMailPlay(DWORD port, DWORD size, const byte *data, BOOL speakers);
	HRESULT __stdcall VoiceMailStop(DWORD port);
	HRESULT __stdcall DoWork();
	ULONG __stdcall Release();
	c_mode *GetProcessingMode(DWORD id);
	void ScheduleWork(DWORD milliseconds);
	HRESULT CheckDeviceChanges();
	HRESULT NotifyDeviceChanges();
	void DisableLocalTalker(DWORD port);
	HRESULT GetSRCInfo(DWORD port, DWORD *size, void **buffer, DWORD *position);
	HRESULT DoDPCWork();
	HRESULT InitEngine(_XHV_RUNTIME_PARAMS *);
protected:
	void ShutdownProcessingModes();
	void ShutdownEngine();
public:
	ITitleXHV *title;            // 0x0
	_XHV_RUNTIME_PARAMS params;  // 0x4
	c_local_talker *talkers[k_port_count]; // 0x28  by port
	c_local_talker *talker_memory; // 0x38
	DWORD talker_count;          // 0x3c
	c_mode *modes[k_mode_count]; // 0x40  by mode id
	DWORD microphones;           // 0x54  bits by port
	DWORD headphones;            // 0x58  bits by port
	DWORD last_microphones;      // 0x5c  these two: what the check before the last one found
	DWORD last_headphones;       // 0x60
	DWORD field_64;              // set to 0, nothing reads it
	LARGE_INTEGER next_time;     // 0x68  absolute system time of the next timer expiration, in 100 ns units
	DWORD unknown_70[2];         // nothing uses them
	LONG references;             // 0x78
};
CHECK_SIZE(CXHVEngine, 0x80);
}

extern KTIMER g_voice_timer;
extern KDPC g_voice_timer_call;
extern XHVNamespace::CXHVEngine *g_voice_engine;
extern ULONGLONG g_first_queue_start;        // when the first packet of the first queue came
extern ULONGLONG g_first_queue_period;        // its packet time
extern s_wave_format g_headset_format;
extern BOOL g_opens_headphones;             // a mode that plays through them was begun, even in vain: they are opened with the microphones
extern void *g_codec_stack;            // top of the stack the codecs run on, null: none
#include "voice_modes.h"

// Fills in for each port the mix bin that its headphone plays, at full volume. Returns false if the title gave no map of its
// effects.
static __forceinline BOOL get_headphone_mixbins(s_mixbin_volume *entries)
{
	for (DWORD i = 0; i < k_port_count; i++)
	{
		_DSEFFECTMAP *map = g_voice_engine->GetEffectMap(i);
		if (map == 0)
			return 0;
		entries[i].mixbin = MIXBIN_AT(map->state->mixbin_offset);
		entries[i].volume = 0;
	}
	return 1;
}

// The bodies of open_sound and shut_down in the loopback and the mail mode, which have a remote talker for each port. `prepare` and
// `shut_down_talker` are the functions of c_remote_talker for the mode.
#define OPEN_SOUND_OF_PORTS(prepare) \
	HRESULT result = 0; \
	_DSMIXBINS mixbins = {0}; \
	s_mixbin_volume entries[k_port_count]; \
\
	DirectSoundCreate(0, &device, 0); \
	if (device == 0) \
		result = E_OUTOFMEMORY; \
	else \
	{ \
		if (!get_headphone_mixbins(entries)) \
			return E_FAIL; \
		mixbins.count = 1; \
		remotes = new c_remote_talker[k_port_count]; \
		if (remotes == 0) \
			result = E_OUTOFMEMORY; \
		else \
			for (DWORD i = 0; i < k_port_count && SUCCEEDED(result); i++) \
			{ \
				mixbins.entries = &entries[i]; \
				result = remotes[i].prepare(&mixbins); \
			} \
	} \
	return result;

#define SHUT_DOWN_SOUND_OF_PORTS(shut_down_talker) \
	c_mode::shut_down(); \
	if (device) \
	{ \
		IDirectSound_Release(device); \
		device = 0; \
	} \
	if (remotes) \
	{ \
		for (DWORD i = 0; i < k_port_count; i++) \
			remotes[i].shut_down_talker(); \
		delete[] remotes; \
		remotes = 0; \
	}

// Destructors, constructors and array helpers, and members of CXHVEngine that take or return a class of ours. Equal functions of
// different classes share one address, because the linker folded them.
// @symbol ??1c_local_talker@@QAE@XZ 0x3361a4
// @symbol ??1c_remote_talker@@QAE@XZ 0x3361a4
// @symbol ??1s_queued_packet@@QAE@XZ 0x3361a4
// @symbol ??1c_microphone_input@@QAE@XZ 0x335161
// @symbol ??0c_microphone_input@@QAE@H@Z 0x3350e8
// @symbol ??0c_packet_buffer@c_microphone_input@@QAE@XZ 0x334ab2
// @symbol ??1c_packet_buffer@c_microphone_input@@QAE@XZ 0x334abf
// @symbol ?allocate@c_packet_buffer@c_microphone_input@@QAEJK@Z 0x3348d4
// @symbol ??0s_encoder_input@@QAE@XZ 0x334606
// @symbol ??0c_chat_encoder@@QAE@XZ 0x334629
// @symbol ??0c_local_talker@@QAE@XZ 0x334ac9
// @symbol ??0c_remote_talker@@QAE@XZ 0x33327c
// @symbol ??0c_packet_queue@@QAE@XZ 0x33568c
// @symbol ??0s_queued_packet@@QAE@XZ 0x336191
// @symbol ??_Ec_local_talker@@QAEPAXI@Z 0x332a9f
// @symbol ??_Ec_remote_talker@@QAEPAXI@Z 0x33340a
// @symbol ??_Es_queued_packet@@QAEPAXI@Z 0x3362da
// @symbol ??_Gc_chat_encoder@@QAEPAXI@Z 0x33493a
// @symbol ??_Gc_mail_encoder@@QAEPAXI@Z 0x33495a
// @symbol ??_Gc_microphone_input@@QAEPAXI@Z 0x3352c2
// @symbol ??_Gc_chat_decoder@@QAEPAXI@Z 0x33578e
// @symbol ??_Gc_packet_queue@@QAEPAXI@Z 0x3357ae
// @symbol ??_Gc_mail_decoder@@QAEPAXI@Z 0x335818
// @symbol ?GetProcessingMode@CXHVEngine@XHVNamespace@@QAEPAVc_mode@@K@Z 0x332b62
// @symbol ?SetProcessingMode@CXHVEngine@XHVNamespace@@QAGJKPAX@Z 0x33286e
// @symbol ?GetLocalTalkerStatus@CXHVEngine@XHVNamespace@@QAGJKPAU_XHV_LOCAL_TALKER_STATUS@@@Z 0x3328cb
// @symbol ?VoiceMailRecord@CXHVEngine@XHVNamespace@@QAGJKKKPAE@Z 0x332ce1
// @symbol ?VoiceMailPlay@CXHVEngine@XHVNamespace@@QAGJKKPBEH@Z 0x332d1e
// @symbol ?VoiceMailStop@CXHVEngine@XHVNamespace@@QAGJK@Z 0x332d5b
// @symbol ??_I@YGXPAXIHP6EX0@Z@Z 0x0318d0
// @symbol ??_H@YGXPAXIHP6EPAX0@Z@Z 0x020670
