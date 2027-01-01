// A PC program that gives the USB library simulated gamepads. For real gamepads, replace the actions in main with input from your devices
// and send them the speeds from gamepad_motors. console/usb_console.h declares the six functions the program uses to drive the console.
//
// The library belongs to a console on which one thing happens after the other. So a lock lets one thread of the program in at a time: begin with c_in_library.
// The clock of the console follows that of the program, which has gamepads of the PC and says what they do (gamepad_press). One thing has to be known: the
// library asks a gamepad only every few milliseconds, so what a player does is there a moment later, and a button that was pressed and let go within that
// moment never arrives.
//
// The program says in words what a game sees, and tests/test_gamepads.py has the same words.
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
extern "C"
{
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

// Sets the motors of a player. Returns false if the last order for them is not over yet: then the game tries again in the next picture.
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

int main()
{
	const s_gamepad_data pressed = { 0x10, 0, { 255 }, { 32767, -32768, 100, -100 } }, only_one_button = { 0x10 }, nothing = {};
	s_preallocation wanted[1] = { { &XDEVICE_TYPE_GAMEPAD_TABLE, k_players } };
	word left, right;
	pthread_t thread;

	gamepads_start();
	XInitDevices(1, wanted);
	for (dword i = 0; i < k_players; i++)
		g_players[i].motors = (s_feedback *)g_room_for_motors[i];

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
