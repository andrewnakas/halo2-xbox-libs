// Online library: what the presence server reports about each player: new friend requests and messages since the last look, the
// queue of notifications (8 for each player), and moving both to the right player when the players of the console change.
// @flags /O1 /Oi
#include "xl.h"
// @symbol ??0c_notices@@QAE@XZ 0x3bb9ab
// @symbol ??0c_player_events@@QAE@XZ 0x3bb9c8

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
}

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

dword __stdcall function_3314b0();

long c_player_events::function_3bb89b(long typed, dword senders, dword types, dword *seen, dword *seen_type, s_arrivals *out)
{
	if (out != 0)
	{
		out->count = 0;
		dword now = counters[senders] & 0xffffff00;
		dword type_now;
		if (typed)
			type_now = counters[types] & 0xffffff00;
		if (now > *seen)
		{
			out->count = (now - *seen) >> 8;
			*seen = now;
			if (typed)
				*seen_type = type_now;
			dword last = out->count > 3 ? 2 : out->count - 1;
			for (dword i = 0; i < 3; i++)
			{
				if (i < out->count)
				{
					out->senders[last - i] = counters[senders + i + 1];
					out->types[last - i] = typed ? counters[types + i + 1] : 0;
				}
				else
				{
					out->senders[i] = 0;
					out->types[i] = 0;
				}
			}
			return 1;
		}
	}
	return 0;
}

void c_player_events::function_3bb950()
{
	if (time == 0 || function_3314b0() - time >= 15)
	{
		memset(counters, 0, sizeof(counters));
		counters[0] = 1;
		counters[2] = 8;
		counters[3] = 15;
		counters[7] = 0x1f;
		counters[11] = 0x2f;
		client->function_3cf934(user, counters, 15);
		time = function_3314b0();
	}
}

c_notices::c_notices()
{
	end = 0;
	start = 0;
	lost = 0;
	for (dword i = 0; i < 8; i++)
		list[i].sender = 0;
}

c_player_events::c_player_events()
{
	time = 0;
	active = 1;
}

__forceinline void advance(dword *index)
{
	++*index;
	if (*index >= 8)
		*index = 0;
}

void c_notices::function_3bb9e2(byte type, dword sender, dword flags)
{
	dword shown = 0;
	if (end == start && list[end].sender != 0)
	{
		lost = 1;
		advance(&start);
	}
	list[end].sender = sender;
	list[end].type = type;
	if (flags & 8)
		shown = 4;
	if (flags & 0x10)
		shown |= 8;
	if (flags & 0x20)
		shown |= 0x100;
	list[end].flags = (flags & 0xff0000) << 4 | shown;
	advance(&end);
}

long c_player_events::function_3bba68()
{
	function_3bb950();
	return counters[1] >> 6 & 1;
}

void c_player_events::function_3bba7b(byte type, dword sender, dword flags, long)
{
	notices.function_3bb9e2(type, sender, flags);
}

long c_events::function_3bba92(long user)
{
	return players[user].function_3bba68();
}

void c_events::function_3bbaa8(long user, const s_message *message)
{
	players[user].function_3bba7b(message->type, message->sender, message->flags, 0);
}

void c_events::function_3bbacf(const s_user *before, const s_user *after)
{
	c_player_events old[4];
	memcpy(old, players, sizeof(players));
	for (dword i = 0; i < 4; i++)
	{
		dword j;
		for (j = 0; j < 4; j++)
			if (*(qword *)&before[j].id != 0 && *(qword *)&before[j].id == *(qword *)&after[i].id)
				goto found;
		players[i].seen[0] = 0x100;
		players[i].seen[1] = 0x100;
		players[i].seen[2] = 0x100;
		players[i].seen[3] = 0x100;
		continue;
found:
		players[i] = old[j];
	}
}

long c_notices::function_3bbb79(s_notice *out, long active, dword ready, dword *flags)
{
	*flags = 0;
	memset(out, 0, sizeof(*out));
	if (ready == 0 && active != 0)
	{
		*flags |= 0x80000000;
		return 0;
	}
	if (list[start].sender == 0)
		return 0;
	*out = list[start];
	list[start].sender = 0;
	start++;
	if (start >= 8)
		start = 0;
	if (lost != 0)
	{
		lost = 0;
		*flags |= 2;
	}
	if (list[start].sender != 0)
		*flags |= 1;
	return 1;
}

long c_player_events::function_3bbc15(long note, s_arrivals *messages, s_arrivals *requests)
{
	function_3bb950();
	long result = function_3bb89b(1, 3, 7, &seen[1], &seen[2], messages);
	if (result != 0 && note != 0)
	{
		dword count = messages->count > 3 ? 3 : messages->count;
		for (dword i = 0; i < count; i++)
		{
			byte type = (byte)(messages->types[i] >> 24);
			dword flags = messages->types[i] & 0xffffff;
			if (client->function_3a924f(type, flags))
				function_3bba7b(type, messages->senders[i], flags, 1);
		}
	}
	return function_3bb89b(0, 11, 0, &seen[3], 0, requests) | result;
}

long c_player_events::function_3bbcb4(s_notice *out, dword *flags)
{
	return notices.function_3bbb79(out, active, client->get_157c(), flags);
}

void c_events::function_3bbcd3(c_client *client)
{
	for (dword i = 0; i < 4; i++)
		players[i].function_3bbbf4(i, client);
}

long c_events::function_3bbcf6(long user, s_notice *out, dword *flags)
{
	return players[user].function_3bbcb4(out, flags);
}

long c_events::function_3bbd14(long user, long note, s_arrivals *messages, s_arrivals *requests)
{
	return players[user].function_3bbc15(note, messages, requests);
}
