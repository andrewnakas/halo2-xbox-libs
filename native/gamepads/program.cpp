// A PC program that gives the USB library simulated gamepads. For one pad and one report see docs/examples/program.cpp.
// For real gamepads, replace the actions in main with input from your devices
// and send them the speeds from gamepad_motors. console/usb_console.h declares the six functions the program uses to drive the console.
//
// The library belongs to a console on which one thing happens after the other. So a lock lets one thread of the program in at a time: begin with c_in_library.
// The program advances the clock in play_picture and supplies simulated input with gamepad_press. One thing has to be known: the
// library asks a gamepad only every few milliseconds, so what a player does is there a moment later, and a button that was pressed and let go within that
// moment never arrives.
//
// tests/test_gamepads.py checks the ordinary output. native/tests/own_answers.py checks --ports.
#pragma push_macro("long")        // the headers of the system need that of the compiler: see native/port.h
#undef long
#include <pthread.h>
#pragma pop_macro("long")
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xpp_lib.h"
#include "usb_console.h"

// What a program calls of the library
struct s_capabilities;
extern "C"
{
	dword __stdcall XInputGetCapabilities(s_input *input, s_capabilities *capabilities);
	void __stdcall XInitDevices(dword count, s_preallocation *types);
	long __stdcall XGetDeviceChanges(s_device_type *type, dword *insertions, dword *removals);
	s_input *__stdcall XInputOpen(s_device_type *device_type, dword port, dword socket_index, s_polling *polling);
	void __stdcall XInputClose(s_input *input);
	dword __stdcall XInputGetState(s_input *input, s_state *state);
	dword __stdcall XInputSetState(s_input *input, s_feedback *feedback);
	extern s_device_type XDEVICE_TYPE_GAMEPAD_TABLE;       // its address says that gamepads are meant
}

enum
{
	k_players = 4,
	k_picture = 33,                                    // milliseconds from one picture of the game to the next
	k_most_pictures = 100,                             // so long the program waits for a gamepad
};

// ---- one thread at a time

static pthread_mutex_t g_library_lock = PTHREAD_MUTEX_INITIALIZER;

// As long as there is one of these the thread that has made it is the only one in the library.
class c_in_library
{
public:
	c_in_library() { pthread_mutex_lock(&g_library_lock); }
	~c_in_library() { pthread_mutex_unlock(&g_library_lock); }
};

// ---- the game, as far as it has to do with gamepads

struct s_player
{
	s_input *gamepad;
	s_state state;
	s_feedback *motors;                                // the library works on this record until its status is no longer ERROR_IO_PENDING
};
static s_player g_players[k_players];

static byte g_room_for_motors[k_players][sizeof(s_feedback) + k_input_data_most];          // where the chip can read it: usb_console.cpp

struct s_changes { dword came, went; };                 // a bit for each player

// Opens and closes gamepads. Runs on a thread of the console, because both wait for an answer of the gamepad.
static void open_and_close(void *parameter)
{
	const s_changes *changes = (const s_changes *)parameter;

	for (dword i = 0; i < k_players; i++)
	{
		if (changes->went >> i & 1 && g_players[i].gamepad != 0)
		{
			XInputClose(g_players[i].gamepad);
			g_players[i].gamepad = 0;
		}
		if (changes->came >> i & 1)
			g_players[i].gamepad = XInputOpen(&XDEVICE_TYPE_GAMEPAD_TABLE, i, 0, 0);
	}
}

// Asks which gamepads have come and gone. Returns whether there was a change.
static bool look_for_changes()
{
	s_changes changes;

	if (!XGetDeviceChanges(&XDEVICE_TYPE_GAMEPAD_TABLE, &changes.came, &changes.went))
		return false;
	gamepads_wait_for(open_and_close, &changes);
	return true;
}

// One picture of the game. Returns whether a gamepad has come or gone.
static bool play_picture()
{
	c_in_library here;

	gamepads_pass_time(k_picture);
	const bool changed = look_for_changes();
	for (dword i = 0; i < k_players; i++)
		if (g_players[i].gamepad != 0)
			XInputGetState(g_players[i].gamepad, &g_players[i].state);
	return changed;
}

// Plays until a gamepad has come or gone. Returns after how many milliseconds.
static dword play_until_change()
{
	for (dword pictures = 1; pictures <= k_most_pictures; pictures++)
		if (play_picture())
			return pictures * k_picture;
	printf("nothing has changed\n");
	exit(1);
}

// Sets the motors of a player. Returns false while the last order is pending. The program reports the refusal.
static bool set_motors(dword player, word left, word right)
{
	c_in_library here;
	s_feedback *motors = g_players[player].motors;
	const word speeds[2] = { left, right };

	if (motors->status == ERROR_IO_PENDING)
		return false;
	memcpy(motors->data, speeds, sizeof(speeds));
	XInputSetState(g_players[player].gamepad, motors);
	return true;
}

static void tell(const char *when, dword player)
{
	const s_gamepad_data *data = (const s_gamepad_data *)g_players[player].state.data;

	printf("%s: player %u, report %u, buttons %02x %u, sticks %d %d %d %d\n", when, (unsigned int)player, (unsigned int)g_players[player].state.packet_number,
		data->digital, data->analog[0], data->sticks[0], data->sticks[1], data->sticks[2], data->sticks[3]);
}

// ---- the program

// The player's side, which has a thread of its own: moves a stick to and fro, as a real gamepad would be read.
static void *move_a_stick(void *)
{
	for (int i = 0; i < 1999; i++)
	{
		c_in_library here;
		const s_gamepad_data data = { 0, 0, {}, { (short)(i % 2 ? 0 : 1000 + i), 0, 0, 0 } };

		gamepad_press(1, &data);
	}
	return 0;
}

static int check_ports();

int main(int argc, char **argv)
{
	const s_gamepad_data pressed = { 0x10, 0, { 255 }, { 32767, -32768, 100, -100 } }, only_one_button = { 0x10 }, nothing = {};
	s_preallocation wanted[1] = { { &XDEVICE_TYPE_GAMEPAD_TABLE, k_players } };
	word left, right;
	pthread_t thread;

	gamepads_start();
	XInitDevices(1, wanted);
	for (dword i = 0; i < k_players; i++)
		g_players[i].motors = (s_feedback *)g_room_for_motors[i];

	if (argc == 2 && !strcmp(argv[1], "--ports"))
		return check_ports();

	// 1. A gamepad is put in. The game hears of it after a while: the library gives a new device time, resets it and asks what it is
	gamepad_plug(0, true);
	printf("player 0 has a gamepad after %u milliseconds\n", (unsigned int)play_until_change());

	// 2. The player presses a button and moves the sticks
	gamepad_press(0, &pressed);
	play_picture();
	tell("pressed", 0);

	// 3. The motors
	set_motors(0, 40000, 20000);
	printf("a second order at once is %s\n", set_motors(0, 1, 1) ? "taken" : "too early");
	play_picture();
	gamepad_motors(0, &left, &right);
	printf("the motors run with %u and %u\n", left, right);
	gamepad_press(0, &only_one_button);
	play_picture();
	tell("pressed again", 0);

	// 4. A second gamepad, whose stick another thread moves while the game goes on
	gamepad_plug(1, true);
	play_until_change();
	pthread_create(&thread, 0, move_a_stick, 0);
	for (int i = 0; i < 200; i++)
		play_picture();
	pthread_join(thread, 0);
	play_picture();
	printf("a stick that another thread moves ends at %d\n", ((const s_gamepad_data *)g_players[1].state.data)->sticks[0]);

	// 5. The first gamepad is taken out while its button is pressed. Until the game has closed it, it gets an error and the last report once more
	gamepad_plug(0, false);
	gamepads_pass_time(k_picture);
	printf("taken out: error %u\n", (unsigned int)XInputGetState(g_players[0].gamepad, &g_players[0].state));
	tell("the last report", 0);
	play_picture();
	printf("player 0 has %s gamepad\n", g_players[0].gamepad ? "a" : "no");

	// 6. It comes back, with nothing pressed
	gamepad_plug(0, true);
	gamepad_press(0, &nothing);
	play_until_change();
	play_picture();
	tell("back again", 0);
	gamepad_press(0, &pressed);
	play_picture();
	tell("pressed", 0);

	// 7. A light press, one just at the threshold and one above it. The last button is fully pressed.
	const s_gamepad_data light = { 0, 0, { 31, 32, 33, 0, 0, 0, 0, 255 } };
	gamepad_press(0, &light);
	set_motors(0, 0, 65535);
	play_picture();
	const s_gamepad_data *data = (const s_gamepad_data *)g_players[0].state.data;
	gamepad_motors(0, &left, &right);
	printf("pressures %u %u %u %u, motors %u %u\n", data->analog[0], data->analog[1], data->analog[2], data->analog[7], left, right);
	return 0;
}

// ---- Extra checks for --ports

// Four pads and five hubs use nine control endpoints and thirteen interrupt endpoints.
// Setup needs one control endpoint. The spare memory unit needs one control and two bulk endpoints.
static bool pool_for_four()
{
	const s_host_globals &pool = g_host_memory;
	// One tail per control or bulk queue and three descriptors per interrupt queue leave the rest for requests.
	// The 26 endpoints, 52 tails and interrupt slots, 13 control and 32 bulk descriptors fit in two pages.
	size_t descriptors = pool.last_descriptor - pool.first_descriptor + 1;
	size_t bytes = (byte *)(pool.last_descriptor + 1) - pool.areas[0];
	if (descriptors != 52 + pool.control_limit + pool.bulk_limit || bytes > 8192 || 8192 - bytes >= sizeof(s_transfer_descriptor))
		return false;
	// The root took the first node. The free list must still reach every other node once.
	byte index = g_usb_nodes.first_free;
	for (int i = 1; i < g_usb_nodes.count; i++)
	{
		if (index != i)
			return false;
		index = g_usb_nodes.nodes[index].next_free;
	}
	return true;
}

// Closing an attached pad releases its handle. The same port can open again with a separate endpoint for motors.
static void reopen(void *)
{
	s_polling polling = { k_polling_automatic | k_polling_out_endpoint, 4, 4, 0 };
	XInputClose(g_players[3].gamepad);
	g_players[3].gamepad = XInputOpen(&XDEVICE_TYPE_GAMEPAD_TABLE, 3, 0, &polling);
}

// The simulated pad uses every bit of its 18 input and four motor bytes. The report header is cleared.
static void capabilities(void *parameter)
{
	byte *bytes = (byte *)parameter;
	if (XInputGetCapabilities(g_players[3].gamepad, (s_capabilities *)bytes))
		bytes[0] = 0;
}

static int failed(const char *rule)
{
	printf("failed: %s\n", rule);
	return 1;
}

// A change belongs to one port. Replacing a pad between reads sets both bits for that port.
static int check_ports()
{
	// One check on memory unit block sizes requires a power of two greater than one.
	if (memory_unit_is_power_of_two_above_one(1) || !memory_unit_is_power_of_two_above_one(2)
		|| memory_unit_is_power_of_two_above_one(511) || !memory_unit_is_power_of_two_above_one(512)
		|| memory_unit_is_power_of_two_above_one(513) || memory_unit_lowest_bit(512) != 9)
		return failed("memory unit block sizes");
	if (!pool_for_four())
		return failed("pool for four");
	for (dword i = 0; i < k_players; i++)
		gamepad_plug(i, true);
	gamepads_pass_time(2000);
	s_changes changes;
	if (!XGetDeviceChanges(&XDEVICE_TYPE_GAMEPAD_TABLE, &changes.came, &changes.went) || changes.came != 15 || changes.went)
		return failed("four insertions");
	gamepads_wait_for(open_and_close, &changes);
	for (dword i = 0; i < k_players; i++)
		if (!g_players[i].gamepad)
			return failed("open all four");

	gamepads_wait_for(reopen, 0);
	s_input *pad = g_players[3].gamepad;
	if (!pad || !pad->out_endpoint)
		return failed("open motor endpoint");
	static byte bits[25];
	gamepads_wait_for(capabilities, bits);
	if (bits[0] != 2 || bits[1] || bits[2])
		return failed("subtype and report header");
	for (unsigned i = 3; i < sizeof(bits); i++)
		if (bits[i] != 255)
			return failed("capability mask");

	// With bit stuffing, 32 data bytes and 13 overhead bytes take 420 bit times.
	// The low speed threshold allows 8 data bytes at one eighth the speed, or 1568 bit times.
	s_host *host = HOST(pad->device->node->controller);
	if (((s_endpoint *)pad->in_endpoint)->bandwidth != 420 || host->registers->low_speed_threshold != 1568)
		return failed("USB timing");
	for (dword i = 0; i < k_players; i++)
	{
		s_gamepad_data data = {};
		data.analog[i + 4] = 32 + i;
		gamepad_press(i, &data);
		if (!set_motors(i, i + 1, 65535 - i) || g_players[i].motors->status != ERROR_IO_PENDING)
			return failed("pending motor order");
	}
	play_picture();
	for (dword i = 0; i < k_players; i++)
	{
		word left, right;
		gamepad_motors(i, &left, &right);
		const s_gamepad_data *data = (const s_gamepad_data *)g_players[i].state.data;
		printf("port %u: %u %u %u %u\n", (unsigned)i, data->analog[i + 4], left, right, (unsigned)g_players[i].motors->status);
	}
	gamepad_plug(3, false);
	gamepads_pass_time(100);
	if (XInputSetState(pad, g_players[3].motors) != ERROR_DEVICE_NOT_CONNECTED)
		return failed("motors after removal");
	gamepad_plug(3, true);
	gamepads_pass_time(500);
	if (!XGetDeviceChanges(&XDEVICE_TYPE_GAMEPAD_TABLE, &changes.came, &changes.went) || changes.came != 8 || changes.went != 8)
		return failed("replacement");
	gamepads_wait_for(open_and_close, &changes);
	if (g_input_devices_used != 4 || !g_players[3].gamepad || play_picture())
		return failed("one notification per replacement");

	// An insertion followed by removal between reads cancels out.
	gamepad_plug(2, false);
	play_until_change();
	gamepad_plug(2, true);
	gamepads_pass_time(500);
	gamepad_plug(2, false);
	gamepads_pass_time(100);
	if (XGetDeviceChanges(&XDEVICE_TYPE_GAMEPAD_TABLE, &changes.came, &changes.went) || changes.came || changes.went)
		return failed("brief insertion");
	if (g_input_devices_used != 3)
		return failed("removed pad still holds a slot");
	return 0;
}
