// Online library: the first state of the notifications of a player (its caller in 3bb89b.cpp was in another source file).
// @flags /O1 /Oi
#include "xl.h"

#define NOTHING_SEEN 0x100

#pragma pack(push, 1)
struct s_notice { byte type; dword number; dword flags; };   // of a message
#pragma pack(pop)

#pragma pack(push, 4)
struct s_user { xuid_t id; byte unknown_0c[0x70 - 0xc]; };

struct s_message { byte unknown_00[0x14]; dword number; dword flags; byte unknown_1c[8]; byte type; };

struct s_message_news             // messages that came in, or that were removed
{
	dword count;                  // 0x0: can be more than 3
	dword numbers[3];             // 0x4: of the newest three, the oldest first
	dword details[3];             // 0x10: flags, and the type in the high byte
};

struct c_client
{
	byte unknown_00[0x157c];
	dword notices_without_lists;  // nothing sets it; if it is set, notices do not wait for the list of messages

	dword get_notices_without_lists() { return notices_without_lists; }
	long function_3a924f(byte type, dword flags);
	void function_3cf934(dword player, dword *counters, dword count);
};

struct c_notices                  // a ring of notifications, 0x54 bytes
{
	dword end;                    // 0x0
	dword start;                  // 0x4
	long lost;                    // 0x8: an old one was overwritten
	s_notice list[8];             // 0xc

	c_notices();
	void function_3bb9e2(byte type, dword number, dword flags);
	long function_3bbb79(s_notice *out, long loading, dword do_not_wait, dword *flags);
};

struct c_player_events            // 0xb0 bytes
{
	c_client *client;             // 0x0
	long loading;                 // 0x4: the list of messages of the user is not complete yet
	dword player;                 // 0x8
	dword time;                   // 0xc: of the last look, in ms
	dword counters[15];           // 0x10: they count in steps of 0x100
	dword seen[4];                // 0x4c: the counters at the last look: not used, messages, their details, removed messages
	c_notices notices;            // 0x5c

	c_player_events();
	long function_3bb89b(long with_details, dword numbers, dword details, dword *seen, dword *seen_details, s_message_news *out);
	void function_3bb950();
	long function_3bba68();
	void function_3bba7b(byte type, dword number, dword flags, long);
	void function_3bbbf4(dword player, c_client *client);
	long function_3bbc15(long make_notices, s_message_news *added, s_message_news *removed);
	long function_3bbcb4(s_notice *out, dword *flags);
};

struct c_events
{
	c_player_events players[4];

	long function_3bba92(long player);
	void function_3bbaa8(long player, const s_message *message);
	void function_3bbacf(const s_user *before, const s_user *after);
	void function_3bbcd3(c_client *client);
	long function_3bbcf6(long player, s_notice *out, dword *flags);
	long function_3bbd14(long player, long make_notices, s_message_news *added, s_message_news *removed);
};
#pragma pack(pop)

void c_player_events::function_3bbbf4(dword place, c_client *owner)
{
	player = place;
	client = owner;
	seen[0] = NOTHING_SEEN;
	seen[1] = NOTHING_SEEN;
	seen[2] = NOTHING_SEEN;
	seen[3] = NOTHING_SEEN;
}
