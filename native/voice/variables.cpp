// The variables that the engine in src/xvoice only declares, for whoever uses it outside of the console. What it knows of the headsets comes from the input
// library: XDEVICE_TYPE_VOICE_MICROPHONE_TABLE and XDEVICE_TYPE_VOICE_HEADPHONE_TABLE are of that, and only their addresses count here.
#include "xhv_lib.h"
using namespace XHVNamespace;

// ---- what begins empty

CXHVEngine *g_voice_engine;
KTIMER g_voice_timer;
KDPC g_voice_timer_call;
s_wave_format g_headset_format;
BOOL g_opens_headphones;
ULONGLONG g_first_queue_start, g_first_queue_period;
void *g_codec_stack;

// ---- the four modes. There is one object of each, which your program names by the pointer to it

static c_inactive_mode g_inactive_mode_object;
static c_loopback_mode g_loopback_mode_object;
static c_chat_mode g_chat_mode_object;
static c_mail_mode g_mail_mode_object;
extern void *const g_inactive_mode = &g_inactive_mode_object;
extern void *const g_loopback_mode = &g_loopback_mode_object;
extern void *const g_chat_mode = &g_chat_mode_object;
extern void *const g_mail_mode = &g_mail_mode_object;
