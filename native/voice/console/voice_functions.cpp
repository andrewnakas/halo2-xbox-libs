// The functions of the voice engine that the test can name: those of its public interface.
#include "console.h"

#define EACH_FUNCTION(X) \
	X(XHVEngineCreate) X(XHVEngine_Release) X(XHVEngine_DoWork) X(XHVEngine_EnableProcessingMode) X(XHVEngine_SetCallbackInterface) \
	X(XHVEngine_RegisterLocalTalker) X(XHVEngine_UnregisterLocalTalker) X(XHVEngine_SetProcessingMode) X(XHVEngine_SetVoiceMask) \
	X(XHVEngine_GetLocalTalkerStatus) X(XHVEngine_RegisterRemoteTalker) X(XHVEngine_UnregisterRemoteTalker) X(XHVEngine_GetRemoteTalkers) \
	X(XHVEngine_SubmitIncomingVoicePacket) X(XHVEngine_IsTalking) X(XHVEngine_SetMixBinMapping) X(XHVEngine_SetPlaybackPriority) \
	X(XHVEngine_SetMaxPlaybackStreamsCount) X(XHVEngine_VoiceMailRecord) X(XHVEngine_VoiceMailPlay) X(XHVEngine_VoiceMailStop)

#define DECLARE(name) void name();
extern "C" { EACH_FUNCTION(DECLARE) }

#define ENTRY(name) FUNCTION(name),
static const s_function k_functions[] = { EACH_FUNCTION(ENTRY) };
KNOWN_FUNCTIONS(k_functions)
