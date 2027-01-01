// What the title holds: the device, the buffers and the streams, and the numbers of the public functions. Begin with c_device, at
// the end; c_buffer and c_stream come before it, and what these two share is c_voice. Included by dsound_lib.h.
#pragma once
#include "layout_checks.h"

class c_device;

// What the title's buffers and streams have in common.
// @symbol ??_7c_voice@@6B@ 0x417140
// @symbol ??_Gc_voice@@UAEPAXI@Z 0x37be51
// @symbol ??0c_voice@@QAE@PAVc_device@@@Z 0x37be27
// @symbol ??1c_voice@@UAE@XZ 0x37a56e
class c_voice : public c_object                // 0x1c bytes
{
public:
	class c_device *device;       // 0x8: held until the voice is destroyed
	c_hardware_voice *voice;      // 0xc: attach takes separate references to the hardware and settings of the buffer or stream
	c_voice_settings *settings;   // 0x10
	s_list entry;                 // 0x14, among the voices of the device that are placed in space

	c_voice(class c_device *device);
	virtual ~c_voice();
	void __stdcall attach(c_hardware_voice *voice, c_voice_settings *settings);
	HRESULT __stdcall set_pitch(long pitch);
	HRESULT __stdcall set_volume(long volume);
	HRESULT __stdcall set_oscillator(const s_oscillator *oscillator);
	HRESULT __stdcall set_envelope(const s_envelope *envelope);
	HRESULT __stdcall set_filter(const s_filter *filter);
	HRESULT __stdcall set_headroom(dword headroom);
	HRESULT __stdcall set_mixbin_volumes(const s_mixbins *volumes);
	HRESULT __stdcall update_3d();
	HRESULT __stdcall get_levels(s_voice_levels *levels);
	HRESULT __stdcall set_rate(dword rate);
	HRESULT __stdcall set_output(struct s_buffer *output);
	HRESULT __stdcall set_mixbins(const s_mixbins *mixbins);
	HRESULT __stdcall set_cone_outside_volume(long volume, dword deferred);
	HRESULT __stdcall set_max_distance(float distance, dword deferred);
	HRESULT __stdcall set_min_distance(float distance, dword deferred);
	HRESULT __stdcall set_3d_position(float x, float y, float z, dword deferred);
	HRESULT __stdcall set_doppler_factor(float factor, dword deferred);
	HRESULT __stdcall set_rolloff_factor(float factor, dword deferred);
	HRESULT __stdcall set_reverb(const s_voice_reverb_values *reverb, dword deferred);

protected:
	void mark_3d_change(dword bits, dword deferred);
};
CHECK_SIZE(c_voice, 0x1c);

// ---- numbers of the public functions. A time is the kernel's system time in units of 100 ns; a negative one counts from now

// IDirectSoundBuffer_Lock; public ones of DirectSound
#define DSBLOCK_FROMWRITECURSOR 1             // from the place on that may be written now, not from `offset`
#define DSBLOCK_ENTIREBUFFER  2               // the whole buffer, not `size`

// XAudioDownloadEffectsImage
#define k_image_in_section      1               // the name is that of a section of the executable, not of a file

// IDirectSoundBuffer_Play. A buffer that reads a mix bin does not look at these (c_hardware_buffer::play)
#define k_play_looping          1               // repeats the loop
#define k_play_from_start       2               // from the beginning, not from where the buffer has stopped
#define k_play_with_group       4               // waits for IDirectSound_SynchPlayback, unless the buffer was started already

// IDirectSoundBuffer_StopEx
#define k_stop_by_release       1               // begins the release of the envelopes; the buffer stops when that has ended
#define k_stop_leave_loop       2               // with k_stop_by_release: plays on past the end of the loop in the meantime

// IDirectSoundBuffer_Pause and IDirectSoundStream_Pause. _pause_before_start is for streams only: the stream takes packets, but does not start
// until _pause_over. If it plays already, _pause_before_start does the same as _pause_over.
enum e_pause { _pause_over, _pause_now, _pause_for_group, _pause_before_start };

// IDirectSoundBuffer_GetStatus; the first and the last are public ones of DirectSound
#define k_buffer_playing        1
#define k_buffer_paused         2
#define k_buffer_looping        4

// The status of a stream (k_stream_) and the flags of IDirectSoundStream_FlushEx (k_flush_) are in media_objects.h.

// What the title has a pointer to: s_device and s_buffer hold no data, they are bases of the objects below (c_device, c_buffer)
struct s_device {};
CHECK_SIZE(s_device, 0x1);
extern "C"
{
	HRESULT __stdcall IDirectSoundBuffer_Play(struct s_buffer *buffer, dword unused, dword unused_2, dword flags);
	HRESULT __stdcall IDirectSoundBuffer_GetStatus(struct s_buffer *buffer, dword *status);
	HRESULT __stdcall IDirectSoundBuffer_SetBufferData(struct s_buffer *buffer, void *data, dword size);
}
struct s_buffer
{
	HRESULT play(dword unused, dword unused_2, dword flags) { return IDirectSoundBuffer_Play(this, unused, unused_2, flags); }
	HRESULT get_status(dword *status) { return IDirectSoundBuffer_GetStatus(this, status); }
	HRESULT set_data(void *data, dword size) { return IDirectSoundBuffer_SetBufferData(this, data, size); }
};
CHECK_SIZE(s_buffer, 0x1);

// A buffer: the title fills its memory itself, and it plays from there, once or in a loop. Some buffers play what is in a mix bin instead
// (k_voice_reads_mixbin).
// @symbol ??_7c_buffer@@6B@ 0x417150
// @symbol ??_Gc_buffer@@UAEPAXI@Z 0x37c1ef
// @symbol ??0c_buffer@@QAE@PAVc_device@@@Z 0x37c1d7
// @symbol ?add_reference@c_buffer@@UAGKXZ 0x37a14f
// @symbol ?release@c_buffer@@UAGKXZ 0x37a795
// @symbol ??1c_buffer@@UAE@XZ 0x37a762
class c_buffer : public c_voice, public s_buffer    // 0x24 bytes
{
public:
	c_buffer_settings *buffer_settings;   // 0x1c
	c_hardware_buffer *hardware;  // 0x20

	c_buffer(class c_device *device);
	virtual ~c_buffer();
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	HRESULT __stdcall open(const s_buffer_description *description);
	HRESULT __stdcall play(dword unused, dword unused_2, dword flags);
	HRESULT __stdcall stop();
	HRESULT __stdcall stop_at(qword time, dword flags);
	HRESULT __stdcall pause(dword mode);
	HRESULT __stdcall get_status(dword *status);
	HRESULT __stdcall get_play_position(dword *play, dword *write);
	HRESULT __stdcall lock(dword offset, dword size, void **first, dword *first_size, void **second, dword *second_size, dword flags);
	HRESULT __stdcall set_play_position(dword position);
	HRESULT __stdcall set_volume(long volume);
	HRESULT __stdcall set_filter(const s_filter *filter);
	HRESULT __stdcall set_headroom(dword headroom);
	HRESULT __stdcall set_mixbin_volumes(const s_mixbins *volumes);
	HRESULT __stdcall get_levels(s_voice_levels *levels);
	HRESULT __stdcall set_rate(dword rate);
	HRESULT __stdcall set_mixbins(const s_mixbins *mixbins);
	HRESULT __stdcall set_cone_outside_volume(long volume, dword deferred);
	HRESULT __stdcall set_max_distance(float distance, dword deferred);
	HRESULT __stdcall set_min_distance(float distance, dword deferred);
	HRESULT __stdcall set_3d_position(float x, float y, float z, dword deferred);
	HRESULT __stdcall set_doppler_factor(float factor, dword deferred);
	HRESULT __stdcall set_rolloff_factor(float factor, dword deferred);
	HRESULT __stdcall set_reverb(const s_voice_reverb_values *reverb, dword deferred);
	HRESULT __stdcall set_data(void *data, dword size);
};
CHECK_SIZE(c_buffer, 0x24);

// A stream: the title hands it packets of samples, which it plays one after the other.
// @symbol ??_7c_stream@@6Bc_media_object@@@ 0x417170
// @symbol ??_7c_stream@@6Bc_voice@@@ 0x417160
// @symbol ??_Ec_stream@@W3AEPAXI@Z 0x3321c5
// @symbol ?add_reference@c_stream@@W3AGKXZ 0x37b184
// @symbol ?release@c_stream@@W3AGKXZ 0x37b18e
// @symbol ??_Ec_stream@@UAEPAXI@Z 0x37c20a
// @symbol ??_Gc_stream@@UAEPAXI@Z 0x37c20a
// @symbol ??0c_stream@@QAE@PAVc_device@@@Z 0x37c9e5
// @symbol ?add_reference@c_stream@@UAGKXZ 0x37ab40
// @symbol ?release@c_stream@@UAGKXZ 0x37ab87
// @symbol ??1c_stream@@UAE@XZ 0x37ab02
class c_stream : public c_media_object, public c_voice   // 0x28 bytes
{
public:
	c_stream_settings *stream_settings;   // 0x20
	c_hardware_stream *hardware;  // 0x24

	c_stream(class c_device *device);
	virtual ~c_stream();
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	virtual HRESULT __stdcall get_info(s_media_info *info);
	virtual HRESULT __stdcall get_status(dword *status);
	virtual HRESULT __stdcall add_packet(const s_media_packet *packet, const s_media_packet *out);
	virtual HRESULT __stdcall end_after_packets();
	virtual HRESULT __stdcall flush();
	HRESULT __stdcall open(const s_stream_description *description);
	HRESULT __stdcall pause(dword mode);
	HRESULT __stdcall flush_at(qword time, dword flags);
	HRESULT __stdcall set_pitch(long pitch);
	HRESULT __stdcall set_volume(long volume);
	HRESULT __stdcall set_oscillator(const s_oscillator *oscillator);
	HRESULT __stdcall set_envelope(const s_envelope *envelope);
	HRESULT __stdcall set_filter(const s_filter *filter);
	HRESULT __stdcall set_headroom(dword headroom);
	HRESULT __stdcall set_mixbin_volumes(const s_mixbins *volumes);
	HRESULT __stdcall get_levels(s_voice_levels *levels);
	HRESULT __stdcall set_output(s_buffer *output);
	HRESULT __stdcall set_mixbins(const s_mixbins *mixbins);
};
CHECK_SIZE(c_stream, 0x28);

extern c_device *g_sound_device;
HRESULT __stdcall sound_share_device(c_device **out);

// Returns the voice in space to which an entry of c_device::voices belongs.
inline c_voice *space_voice(s_list *entry) { return CONTAINING_RECORD(entry, c_voice, entry); }

struct s_device_caps              // IDirectSound_GetCaps
{
	dword free_voices;            // free processor voices that cannot be placed in space
	dword free_3d_voices;         // and free ones that can
	dword free_pages;             // of 4,096 bytes: memory that the voices could still read
	dword memory;                 // bytes that the library has taken from the pool and contiguous memory
};
CHECK_SIZE(s_device_caps, 0x10);

enum { k_silence_buffers = 4, k_silence_size = 0x40 };      // the size in bytes

// The device: the title makes its buffers and streams with it and sets what applies to all of them.
// @symbol ??_7c_device@@6B@ 0x417120
// @symbol ??_Gc_device@@UAEPAXI@Z 0x37bc6e
// @symbol ??0c_device@@QAE@XZ 0x37a132
// @symbol ?add_reference@c_device@@UAGKXZ 0x37a14f
// @symbol ?release@c_device@@UAGKXZ 0x37c70f
// @symbol ??1c_device@@UAE@XZ 0x37a196
class c_device : public c_object, public s_device   // 0x2c bytes
{
public:
	c_device_settings *settings;  // 0x8
	c_processor *processor;       // 0xc
	s_list voices;                // 0x10, the voices that are placed in space
	s_buffer *silence[k_silence_buffers];   // 0x18, they keep all mix bins but _mixbin_mixing running
	void *silence_data;           // 0x28: one block of zeros shared by all the silence buffers

	c_device();
	virtual ~c_device();
	virtual dword __stdcall add_reference();
	virtual dword __stdcall release();
	HRESULT __stdcall open();
	HRESULT __stdcall get_caps(s_device_caps *caps);
	HRESULT __stdcall get_speaker_configuration(dword *configuration);
	HRESULT __stdcall load_effects_image(void *image, dword size, const s_effect_map *map, void **description);
	HRESULT __stdcall set_effect_data(dword effect, dword offset, const void *data, dword size, dword flags);
	HRESULT __stdcall get_effect_data(dword effect, dword offset, void *data, dword size);
	HRESULT __stdcall commit_effect_data();
	HRESULT __stdcall set_mixbin_headroom(dword mixbin, dword headroom);
	HRESULT __stdcall start_group();
	void __stdcall run_events();
	HRESULT __stdcall commit_deferred_settings();
	HRESULT __stdcall create_buffer(const s_buffer_description *description, s_buffer **out, void *unused);
	HRESULT __stdcall create_stream(const s_stream_description *description, c_media_object **out, void *unused);
	HRESULT __stdcall set_distance_factor(float factor, dword deferred);
	HRESULT __stdcall set_doppler_factor(float factor, dword deferred);
	HRESULT __stdcall set_rolloff_factor(float factor, dword deferred);
	HRESULT __stdcall set_orientation(float front_x, float front_y, float front_z, float top_x, float top_y, float top_z, dword deferred);
	HRESULT __stdcall set_position(float x, float y, float z, dword deferred);
};
CHECK_SIZE(c_device, 0x2c);
