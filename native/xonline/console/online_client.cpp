// Stands in the place of the file with this name in native/xnet/console: here the object that the network library asks for tickets is that of the online
// library, from start_client on. Before that there is none, and nobody may ask.
#include "console.h"

static dword g_no_client;
c_client *g_client_object = (c_client *)&g_no_client;
