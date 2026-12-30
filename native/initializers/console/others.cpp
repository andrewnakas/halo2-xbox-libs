// What these functions call of other libraries: only the number of the running thread, for which this asks the test. And what they fill for the game, if it
// holds addresses.
#include "console.h"

extern "C" dword GetCurrentThreadId() { return ask("GetCurrentThreadId"); }

// Variables of the game. All others lie where the original has them, or get plain memory from the linker (others_variables in native/build.py). Of these the
// test has to know that they hold addresses, which are longer with 64 bits: so they have a type here.
#if __SIZEOF_POINTER__ == 8 || defined(k_only_described)
struct s_game_engine;
s_game_engine *g_game_engine_ctf_assault, *g_kill_scoring_mode_engine, *g_ball_possession_mode_engine, *g_game_engine_hill, *g_juggernaut_game_engine,
	*g_territories_mode_engine;
s_game_engine *g_game_engine_table[11];
void *g_inactive_mode, *g_loopback_mode, *g_chat_mode, *g_mail_mode;
void *g_voice_processing_mode_table[4];
#endif
