// The package tests on the network console. LZX uses only the caller's window and unpacker, so it needs no online session.
#include "xonline_lib.h"
#include "basics.h"

void packages();
extern const s_program g_more_programs[] = { { "packages", packages }, { 0, 0 } };

c_notices::c_notices() {}
c_player_events::c_player_events() {}   // the unpacker never sends events
static c_client client;
c_client *g_online_client = &client;
void start_client() {}
void stop_client() {}

// As in native/xnet/programs/more_programs.cpp, the console has no disk files.
bool close_file(void *) { return false; }
bool transfer_file(void *, void *, dword, const int64 *, bool, dword *) { return false; }
