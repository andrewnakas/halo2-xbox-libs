// Online library: the first state of the notifications of a player (its caller in 3bb89b.cpp was in another source file).
// @flags /O1 /Oi
#include "xl.h"

#pragma pack(push, 1)
struct s_notice { byte type; dword sender; dword flags; };
#pragma pack(pop)

#pragma pack(push, 4)
struct s_user { xuid_t id; byte unknown_0c[0x70 - 0xc]; };

struct s_message { byte unknown_00[0x14]; dword sender; dword flags; byte unknown_1c[8]; byte type; };

struct s_arrivals                 // the newest three of what came in
{
	dword count;                  // 0x0
	dword senders[3];             // 0x4
	dword types[3];               // 0x10
};

struct c_client
{
	byte unknown_00[0x157c];
	dword field_157c;

	dword get_157c() { return field_157c; }
	long function_3a924f(byte type, dword flags);
	void function_3cf934(dword user, dword *counters, dword count);
};

struct c_notices                  // a ring of notifications, 0x54 bytes
{
	dword end;                    // 0x0
	dword start;                  // 0x4
	long lost;                    // 0x8: an old one was overwritten
	s_notice list[8];             // 0xc

	c_notices();
	void function_3bb9e2(byte type, dword sender, dword flags);
	long function_3bbb79(s_notice *out, long active, dword, dword *flags);
};

struct c_player_events            // 0xb0 bytes
{
	c_client *client;             // 0x0
	long active;                  // 0x4
	dword user;                   // 0x8
	dword time;                   // 0xc: of the last look, in seconds
	dword counters[15];           // 0x10
	dword seen[4];                // 0x4c
	c_notices notices;            // 0x5c

	c_player_events();
	long function_3bb89b(long typed, dword senders, dword types, dword *seen, dword *seen_type, s_arrivals *out);
	void function_3bb950();
	long function_3bba68();
	void function_3bba7b(byte type, dword sender, dword flags, long);
	void function_3bbbf4(dword user, c_client *client);
	long function_3bbc15(long note, s_arrivals *messages, s_arrivals *requests);
	long function_3bbcb4(s_notice *out, dword *flags);
};

struct c_events
{
	c_player_events players[4];

	long function_3bba92(long user);
	void function_3bbaa8(long user, const s_message *message);
	void function_3bbacf(const s_user *before, const s_user *after);
	void function_3bbcd3(c_client *client);
	long function_3bbcf6(long user, s_notice *out, dword *flags);
	long function_3bbd14(long user, long note, s_arrivals *messages, s_arrivals *requests);
};
#pragma pack(pop)

void c_player_events::function_3bbbf4(dword index, c_client *owner)
{
	user = index;
	client = owner;
	seen[0] = 0x100;
	seen[1] = 0x100;
	seen[2] = 0x100;
	seen[3] = 0x100;
}
