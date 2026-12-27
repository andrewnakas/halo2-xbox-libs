// The four requests for files that the game loads from its online service. The constructor only marks them as constructed; the destructor
// does nothing, but is registered all the same. These were compiled for size.
// @flags /O1
#include "initializers_lib.h"
#include "layout_checks.h"

#define k_request_initialized 1

struct s_pending_request
{
	long unknown_0;
	byte flags;                     // 0x4: k_request_initialized, and others that are set later
};
CHECK_SIZE(s_pending_request, 0x8);
extern s_pending_request g_network_configuration_online_file, g_bungienet_user_settings_request,
	g_online_daily_message_request, g_matchmaking_hopper_request;

// Does nothing.
// @retail 0x379710
void destroy_network_configuration_online_file()
{
}

// The request for the configuration of the network.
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

// The request for the settings of the users from bungie.net.
// @retail 0x376a70
void construct_bungienet_user_settings_request()
{
	g_bungienet_user_settings_request.flags |= k_request_initialized;
	atexit(destroy_bungienet_user_settings_request);
}

// Does nothing.
// @retail 0x379740
void destroy_online_daily_message_request()
{
}

// The request for the message of the day.
// @retail 0x376a90
void construct_online_daily_message_request()
{
	g_online_daily_message_request.flags |= k_request_initialized;
	atexit(destroy_online_daily_message_request);
}

// Does nothing.
// @retail 0x3798b0
void destroy_matchmaking_hopper_request()
{
}

// The request for the list of matchmaking hoppers.
// @retail 0x3778b0
void construct_matchmaking_hopper_request()
{
	g_matchmaking_hopper_request.flags |= k_request_initialized;
	atexit(destroy_matchmaking_hopper_request);
}
