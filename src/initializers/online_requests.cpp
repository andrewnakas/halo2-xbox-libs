// Constructs the four requests with which the game loads files from its online service. The constructor only marks a request as
// initialized; the destructor does nothing, but is registered anyway. All pairs of functions are alike. In the original these were
// compiled for size.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, but not the destroy_ ones, see initializers_lib.h.
// @flags /O1
#include "initializers_lib.h"
#include "layout_checks.h"

#define k_request_initialized 1

// The beginning of a request: 8 of its 0x30 bytes.
struct s_pending_request
{
	const void *definition;         // 0x0: the file's name and version, and what to do when it has come
	byte flags;                     // 0x4: k_request_initialized; the game sets others later
};
CHECK_SIZE(s_pending_request, 0x8);
extern s_pending_request g_network_configuration_online_file, g_bungienet_user_settings_request,
	g_online_daily_message_request, g_matchmaking_hopper_request;

// @retail 0x379710
void destroy_network_configuration_online_file()
{
}

// Marks the network configuration request as initialized and registers an empty destructor.
// @retail 0x376a30
void construct_network_configuration_online_file()
{
	g_network_configuration_online_file.flags |= k_request_initialized;
	atexit(destroy_network_configuration_online_file);
}

// Does nothing.
// @retail 0x379730
void destroy_bungienet_user_settings_request()
{
}

// Constructs the request for the settings that the online service keeps for each player who is signed in.
// @retail 0x376a70
void construct_bungienet_user_settings_request()
{
	g_bungienet_user_settings_request.flags |= k_request_initialized;
	atexit(destroy_bungienet_user_settings_request);
}

// @retail 0x379740
void destroy_online_daily_message_request()
{
}

// Marks the daily message request as initialized and registers an empty destructor.
// @retail 0x376a90
void construct_online_daily_message_request()
{
	g_online_daily_message_request.flags |= k_request_initialized;
	atexit(destroy_online_daily_message_request);
}

// @retail 0x3798b0
void destroy_matchmaking_hopper_request()
{
}

// Constructs the request for the list of hoppers: the kinds of games that players can choose for matchmaking.
// @retail 0x3778b0
void construct_matchmaking_hopper_request()
{
	g_matchmaking_hopper_request.flags |= k_request_initialized;
	atexit(destroy_matchmaking_hopper_request);
}
