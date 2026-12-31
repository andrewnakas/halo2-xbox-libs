#include "duet.h"
#include "xnet.h"
#include "network_functions.h"
#include "start_parameters.h"

s_own_title g_own_title = { 0x50430002, "Duet" };

const dword k_melodies[2][4] = { { 262, 330, 392, 523 }, { 440, 349, 294, 220 } };         // hertz: what console 1 tells, and console 2
const dword k_steps_for_a_note = 10, k_step = 50;       // milliseconds
const word k_port = 1002;                               // of the consoles, not of the PC

// Starts the network with a fixed address, which nobody lends on this cable: 192.0.2.1 or 192.0.2.2, two that are meant for examples (RFC 5737).
static bool network_start()
{
	s_parameters parameters = k_start_parameters;
	s_settings settings = {};
	s_version version;
	s_console_address own;

	parameters.flags = k_parameters_no_settings;
	if (XNetStartup(&parameters) != 0 || WSAStartup(0x202, &version) != 0)
		return false;
	settings.ways = k_ways_fixed_address | k_ways_fixed_name_servers;
	settings.address = inet_addr(g_console_number == 1 ? "192.0.2.1" : "192.0.2.2");
	settings.mask = inet_addr("255.255.255.0");
	network_configure(&settings, 0);
	while (XNetGetTitleXnAddr(&own) == 0)
		Sleep(10);
	return true;
}

int title_main(int, char **, char **)
{
	s_socket_address own = { AF_INET, htons(k_port), 0 }, everybody = { AF_INET, htons(k_port), k_address_everybody };
	struct { dword from, hertz; } told, heard;
	dword note = 0, at_once = 1;
	const long k_on = 1;

	if (g_console_number == 0)
	{
		printf("it takes two: start one copy with the number 1 behind its folder, and one with 2\n");
		program_ends(2);
	}
	if (!network_start() || !sound_start())
		program_ends(1);
	const dword handle = socket(AF_INET, SOCK_DGRAM, 0);
	setsockopt(handle, SOL_SOCKET, SO_BROADCAST, &k_on, sizeof(k_on));         // to send to everybody on the cable, and to hear that
	ioctlsocket(handle, FIONBIO, &at_once);             // recvfrom does not wait
	bind(handle, &own, sizeof(own));
	for (dword step = 0; step < 4 * k_steps_for_a_note; step++)
	{
		told = { g_console_number, k_melodies[g_console_number - 1][step / k_steps_for_a_note] };
		sendto(handle, (char *)&told, sizeof(told), 0, &everybody, sizeof(everybody));
		while (recvfrom(handle, (char *)&heard, sizeof(heard), 0, 0, 0) == sizeof(heard))
			if (heard.from != g_console_number)         // this console hears itself, too
				note = heard.hertz;
		sound_step(note);
		Sleep(k_step);
	}
	sound_end();
	closesocket(handle);
	WSACleanup();
	XNetCleanup();
	printf("console %u %s\n", (unsigned int)g_console_number, note != 0 ? "has played what the other one told" : "was told nothing");
	program_ends(note == 0);
	return 0;
}
