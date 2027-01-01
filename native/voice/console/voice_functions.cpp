// The functions of the voice engine that the test can name: those of its public interface, and the methods of a mode, for a run that asks modes for what they
// cannot do.
#include "xhv_lib.h"
#include "console.h"
using namespace XHVNamespace;

extern "C"
{
	HRESULT __stdcall XHVEngineCreate(_XHV_RUNTIME_PARAMS *params, CXHVEngine **out);
	ULONG __stdcall XHVEngine_Release(CXHVEngine *engine);
	HRESULT __stdcall XHVEngine_DoWork(CXHVEngine *engine);
	HRESULT __stdcall XHVEngine_EnableProcessingMode(CXHVEngine *engine, void *mode);
	HRESULT __stdcall XHVEngine_SetCallbackInterface(CXHVEngine *engine, ITitleXHV *title);
	HRESULT __stdcall XHVEngine_RegisterLocalTalker(CXHVEngine *engine, DWORD port);
	HRESULT __stdcall XHVEngine_UnregisterLocalTalker(CXHVEngine *engine, DWORD port);
	HRESULT __stdcall XHVEngine_SetProcessingMode(CXHVEngine *engine, DWORD port, void *mode);
	HRESULT __stdcall XHVEngine_SetVoiceMask(CXHVEngine *engine, DWORD port, const _XHV_VOICE_MASK *mask);
	HRESULT __stdcall XHVEngine_GetLocalTalkerStatus(CXHVEngine *engine, DWORD port, _XHV_LOCAL_TALKER_STATUS *status);
	HRESULT __stdcall XHVEngine_RegisterRemoteTalker(CXHVEngine *engine, _XUID xuid);
	HRESULT __stdcall XHVEngine_UnregisterRemoteTalker(CXHVEngine *engine, _XUID xuid);
	HRESULT __stdcall XHVEngine_GetRemoteTalkers(CXHVEngine *engine, DWORD *count, _XUID *xuids);
	HRESULT __stdcall XHVEngine_SubmitIncomingVoicePacket(CXHVEngine *engine, _XUID xuid, void *data, DWORD size);
	BOOL __stdcall XHVEngine_IsTalking(CXHVEngine *engine, _XUID xuid);
	HRESULT __stdcall XHVEngine_SetMixBinMapping(CXHVEngine *engine, _XUID xuid, DWORD port, const _DSMIXBINS *mixbins);
	HRESULT __stdcall XHVEngine_SetPlaybackPriority(CXHVEngine *engine, _XUID xuid, DWORD port, DWORD priority);
	HRESULT __stdcall XHVEngine_SetMaxPlaybackStreamsCount(CXHVEngine *engine, DWORD count);
	HRESULT __stdcall XHVEngine_VoiceMailRecord(CXHVEngine *engine, DWORD port, DWORD duration, DWORD size, byte *buffer);
	HRESULT __stdcall XHVEngine_VoiceMailPlay(CXHVEngine *engine, DWORD port, DWORD size, const byte *data, BOOL speakers);
	HRESULT __stdcall XHVEngine_VoiceMailStop(CXHVEngine *engine, DWORD port);

	HRESULT mode_register_remote(c_mode *mode, _XUID xuid) { return mode->register_remote(xuid); }
	HRESULT mode_get_remotes(c_mode *mode, DWORD *count, _XUID *xuids) { return mode->get_remotes(count, xuids); }
	HRESULT mode_submit_packets(c_mode *mode, _XUID xuid, void *data, DWORD size) { return mode->submit_packets(xuid, data, size); }
	BOOL mode_is_talking(c_mode *mode, _XUID xuid) { return mode->is_talking(xuid); }
	HRESULT mode_set_mixbin_volumes(c_mode *mode, _XUID xuid, const _DSMIXBINS *mixbins) { return mode->set_mixbin_volumes(xuid, mixbins); }
	HRESULT mode_unknown_40(c_mode *mode, DWORD number) { return mode->unknown_40(number); }
	HRESULT mode_unregister_remote(c_mode *mode, _XUID xuid) { return mode->unregister_remote(xuid); }
	HRESULT mode_set_mixbin_mapping(c_mode *mode, _XUID xuid, DWORD port, const _DSMIXBINS *mixbins) { return mode->set_mixbin_mapping(xuid, port, mixbins); }
	HRESULT mode_set_playback_priority(c_mode *mode, _XUID xuid, DWORD port, DWORD priority) { return mode->set_playback_priority(xuid, port, priority); }
	HRESULT mode_set_max_streams(c_mode *mode, DWORD count) { return mode->set_max_streams(count); }
	HRESULT mode_set_voice_mask(c_mode *mode, c_local_talker *talker, const _XHV_VOICE_MASK *mask) { return mode->set_voice_mask(talker, mask); }
	HRESULT mode_record_mail(c_mode *mode, c_local_talker *talker, DWORD duration, DWORD size, byte *to) { return mode->record_mail(talker, duration, size, to); }
	HRESULT mode_play_mail(c_mode *mode, c_local_talker *talker, DWORD size, const byte *data, BOOL speakers) { return mode->play_mail(talker, size, data, speakers); }
	HRESULT mode_stop_mail(c_mode *mode, c_local_talker *talker, BOOL at_once) { return mode->stop_mail(talker, at_once); }
	HRESULT inactive_mode_check_enabled(c_inactive_mode *mode) { return mode->c_inactive_mode::check_enabled(); }      // also for other modes
	HRESULT chat_mode_set_mixbin_volumes(c_chat_mode *mode, _XUID xuid, const _DSMIXBINS *mixbins) { return mode->set_mixbin_volumes(xuid, mixbins); }
}

static const s_function k_functions[] = {
	FUNCTION(XHVEngineCreate), FUNCTION(XHVEngine_Release), FUNCTION(XHVEngine_DoWork), FUNCTION(XHVEngine_EnableProcessingMode),
	FUNCTION(XHVEngine_SetCallbackInterface), FUNCTION(XHVEngine_RegisterLocalTalker), FUNCTION(XHVEngine_UnregisterLocalTalker),
	FUNCTION(XHVEngine_SetProcessingMode), FUNCTION(XHVEngine_SetVoiceMask), FUNCTION(XHVEngine_GetLocalTalkerStatus),
	FUNCTION(XHVEngine_RegisterRemoteTalker), FUNCTION(XHVEngine_UnregisterRemoteTalker), FUNCTION(XHVEngine_GetRemoteTalkers),
	FUNCTION(XHVEngine_SubmitIncomingVoicePacket), FUNCTION(XHVEngine_IsTalking), FUNCTION(XHVEngine_SetMixBinMapping),
	FUNCTION(XHVEngine_SetPlaybackPriority), FUNCTION(XHVEngine_SetMaxPlaybackStreamsCount), FUNCTION(XHVEngine_VoiceMailRecord),
	FUNCTION(XHVEngine_VoiceMailPlay), FUNCTION(XHVEngine_VoiceMailStop), FUNCTION(mode_register_remote), FUNCTION(mode_get_remotes),
	FUNCTION(mode_submit_packets), FUNCTION(mode_is_talking), FUNCTION(mode_set_mixbin_volumes), FUNCTION(mode_unknown_40),
	FUNCTION(mode_unregister_remote), FUNCTION(mode_set_mixbin_mapping), FUNCTION(mode_set_playback_priority), FUNCTION(mode_set_max_streams),
	FUNCTION(mode_set_voice_mask), FUNCTION(mode_record_mail), FUNCTION(mode_play_mail), FUNCTION(mode_stop_mail), FUNCTION(inactive_mode_check_enabled),
	FUNCTION(chat_mode_set_mixbin_volumes),
};
KNOWN_FUNCTIONS(k_functions)
