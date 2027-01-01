// The public functions of the sound library, as the program that plays sounds calls them. src/dsound/public_entries.cpp and device.cpp have a
// sentence for each. A stream is a c_media_object (include/media_objects.h): its packets go to its method add_packet.
#pragma once
#include "dsound_lib.h"

struct s_effect_description;                      // of an effect whose values are given in hertz and decibels: src/dsound/effect_parameters.cpp
struct s_effect_result;

extern "C"
{
// The library itself
void __stdcall DirectSoundUseLightHRTF4Channel();                     // chooses the 3-D functions: before the first sound in space
void __stdcall DirectSoundDoWork();                                   // again and again
HRESULT __stdcall DirectSoundCreate(void *unused, s_device **out, void *unused_2);
HRESULT __stdcall DirectSoundCreateBuffer(const s_buffer_description *description, s_buffer **out);
HRESULT __stdcall sound_create_stream(const s_stream_description *description, c_media_object **out);
HRESULT __stdcall XAudioDownloadEffectsImage(const char *name, const s_effect_map *map, dword flags, void **description);
HRESULT __stdcall XAudioSetEffectData(dword effect, const s_effect_description *description, s_effect_result *out);

// The device
dword __stdcall IDirectSound_Release(s_device *device);
HRESULT __stdcall IDirectSound_GetCaps(s_device *device, s_device_caps *caps);
HRESULT __stdcall IDirectSound_GetSpeakerConfig(s_device *device, dword *configuration);
HRESULT __stdcall IDirectSound_GetEffectData(s_device *device, dword effect, dword offset, void *data, dword size);
HRESULT __stdcall IDirectSound_SetEffectData(s_device *device, dword effect, dword offset, const void *data, dword size, dword flags);
HRESULT __stdcall IDirectSound_SetMixBinHeadroom(s_device *device, dword mixbin, dword headroom);
HRESULT __stdcall IDirectSound_SynchPlayback(s_device *device);
HRESULT __stdcall IDirectSound_CreateSoundBuffer(s_device *device, const s_buffer_description *description, s_buffer **out, void *unused);
HRESULT __stdcall IDirectSound_CreateSoundStream(s_device *device, const s_stream_description *description, c_media_object **out, void *unused);
HRESULT __stdcall IDirectSound_CommitDeferredSettings(s_device *device);
HRESULT __stdcall IDirectSound_SetDistanceFactor(s_device *device, float factor, dword deferred);
HRESULT __stdcall IDirectSound_SetDopplerFactor(s_device *device, float factor, dword deferred);
HRESULT __stdcall IDirectSound_SetRolloffFactor(s_device *device, float factor, dword deferred);
HRESULT __stdcall IDirectSound_SetOrientation(s_device *device, float front_x, float front_y, float front_z, float top_x, float top_y, float top_z,
	dword deferred);
HRESULT __stdcall IDirectSound_SetPosition(s_device *device, float x, float y, float z, dword deferred);

// A buffer; dsound_device.h declares IDirectSoundBuffer_Play, _GetStatus and _SetBufferData
dword __stdcall IDirectSoundBuffer_Release(s_buffer *buffer);
HRESULT __stdcall sound_buffer_stop(s_buffer *buffer);
HRESULT __stdcall IDirectSoundBuffer_StopEx(s_buffer *buffer, qword time, dword flags);
HRESULT __stdcall IDirectSoundBuffer_Pause(s_buffer *buffer, dword mode);
HRESULT __stdcall sound_buffer_get_play_position(s_buffer *buffer, dword *play, dword *write);
HRESULT __stdcall IDirectSoundBuffer_SetCurrentPosition(s_buffer *buffer, dword position);
HRESULT __stdcall IDirectSoundBuffer_Lock(s_buffer *buffer, dword offset, dword size, void **first, dword *first_size, void **second,
	dword *second_size, dword flags);
HRESULT __stdcall IDirectSoundBuffer_SetVolume(s_buffer *buffer, long volume);
HRESULT __stdcall sound_buffer_set_rate(s_buffer *buffer, dword rate);
HRESULT __stdcall IDirectSoundBuffer_SetFilter(s_buffer *buffer, const s_filter *filter);
HRESULT __stdcall IDirectSoundBuffer_SetHeadroom(s_buffer *buffer, dword headroom);
HRESULT __stdcall IDirectSoundBuffer_SetMixBins(s_buffer *buffer, const s_mixbins *mixbins);
HRESULT __stdcall IDirectSoundBuffer_SetMixBinVolumes(s_buffer *buffer, const s_mixbins *volumes);
HRESULT __stdcall IDirectSoundBuffer_GetVoiceProperties(s_buffer *buffer, s_voice_levels *levels);
HRESULT __stdcall IDirectSoundBuffer_SetPosition(s_buffer *buffer, float x, float y, float z, dword deferred);
HRESULT __stdcall IDirectSoundBuffer_SetConeOutsideVolume(s_buffer *buffer, long volume, dword deferred);
HRESULT __stdcall IDirectSoundBuffer_SetMaxDistance(s_buffer *buffer, float distance, dword deferred);
HRESULT __stdcall IDirectSoundBuffer_SetMinDistance(s_buffer *buffer, float distance, dword deferred);
HRESULT __stdcall IDirectSoundBuffer_SetDopplerFactor(s_buffer *buffer, float factor, dword deferred);
HRESULT __stdcall IDirectSoundBuffer_SetRolloffFactor(s_buffer *buffer, float factor, dword deferred);
HRESULT __stdcall IDirectSoundBuffer_SetI3DL2Source(s_buffer *buffer, const s_voice_reverb_values *reverb, dword deferred);

// A stream
HRESULT __stdcall IDirectSoundStream_SetVolume(c_media_object *stream, long volume);
HRESULT __stdcall IDirectSoundStream_SetPitch(c_media_object *stream, long pitch);
HRESULT __stdcall IDirectSoundStream_SetLFO(c_media_object *stream, const s_oscillator *oscillator);
HRESULT __stdcall IDirectSoundStream_SetEG(c_media_object *stream, const s_envelope *envelope);
HRESULT __stdcall IDirectSoundStream_SetFilter(c_media_object *stream, const s_filter *filter);
HRESULT __stdcall IDirectSoundStream_SetHeadroom(c_media_object *stream, dword headroom);
HRESULT __stdcall IDirectSoundStream_SetMixBins(c_media_object *stream, const s_mixbins *mixbins);
HRESULT __stdcall IDirectSoundStream_SetMixBinVolumes(c_media_object *stream, const s_mixbins *volumes);
HRESULT __stdcall IDirectSoundStream_SetOutputBuffer(c_media_object *stream, s_buffer *output);
HRESULT __stdcall IDirectSoundStream_Pause(c_media_object *stream, dword mode);
HRESULT __stdcall IDirectSoundStream_FlushEx(c_media_object *stream, qword time, dword flags);
HRESULT __stdcall IDirectSoundStream_GetVoiceProperties(c_media_object *stream, s_voice_levels *levels);
}
