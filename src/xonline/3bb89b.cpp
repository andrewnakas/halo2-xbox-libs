// Online library: what the presence server reports about each player: messages that came in or were removed since the last look, the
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

// c_player_events.counters: a counter is followed by what belongs to it, the newest first
#define COUNTER_WORDS 15
#define COUNTER_NEWS 0                       // then a bit for each kind of news that waits at the server
#define COUNTER_2 2                          // not read here
#define COUNTER_MESSAGES 3                   // messages that came in, then the numbers of three
#define COUNTER_DETAILS 7                    // then flags and types of the same three
#define COUNTER_REMOVED 11                   // messages that were removed, then the numbers of three
#define COUNTER_VALUE 0xffffff00             // the low byte has place and size of the counter
#define NEWS_OF_PEERS 6                      // the kind of news about watched players
#define NOTHING_SEEN 0x100
#define LOOK_INTERVAL 15                     // ms

#define MOST_NOTICES 8

// the flags of a notice, made from those of the message
#define NOTICE_4 4                           // the message has a text
#define NOTICE_8 8                           // flag 0x10 of the message
#define NOTICE_100 0x100                     // flag 0x20 of the message
#define MESSAGE_HAS_TEXT 8
#define WANTED_BY_LISTED_TITLES 0x20

// what the title learns with a notice
#define NOTICES_MORE 1
#define NOTICES_LOST 2                       // there were more than the queue can hold
#define NOTICES_WAIT 0x80000000              // none yet: the list of messages is still being read

#pragma pack(push, 1)
struct s_notice { byte type; dword number; dword flags; };   // of a message; flags: NOTICE_..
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
	s_notice list[MOST_NOTICES];  // 0xc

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
	dword counters[COUNTER_WORDS]; // 0x10: COUNTER_..; they count in steps of 0x100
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

dword __stdcall function_3314b0();

long c_player_events::function_3bb89b(long with_details, dword numbers, dword details, dword *seen, dword *seen_details, s_message_news *out)
{
	if (out != 0)
	{
		out->count = 0;
		dword now = counters[numbers] & COUNTER_VALUE;
		dword details_now;
		if (with_details)
			details_now = counters[details] & COUNTER_VALUE;
		if (now > *seen)
		{
			out->count = (now - *seen) >> 8;
			*seen = now;
			if (with_details)
				*seen_details = details_now;
			dword last = out->count > 3 ? 2 : out->count - 1;
			for (dword i = 0; i < 3; i++)
			{
				if (i < out->count)
				{
					out->numbers[last - i] = counters[numbers + i + 1];
					out->details[last - i] = with_details ? counters[details + i + 1] : 0;
				}
				else
				{
					out->numbers[i] = 0;
					out->details[i] = 0;
				}
			}
			return 1;
		}
	}
	return 0;
}

void c_player_events::function_3bb950()
{
	if (time == 0 || function_3314b0() - time >= LOOK_INTERVAL)
	{
		memset(counters, 0, sizeof(counters));
		counters[COUNTER_NEWS] = 1;             // place and size of each one, as the network library wants them
		counters[COUNTER_2] = 8;
		counters[COUNTER_MESSAGES] = 15;
		counters[COUNTER_DETAILS] = 0x1f;
		counters[COUNTER_REMOVED] = 0x2f;
		client->function_3cf934(player, counters, COUNTER_WORDS);
		time = function_3314b0();
	}
}

c_notices::c_notices()
{
	end = 0;
	start = 0;
	lost = 0;
	for (dword i = 0; i < MOST_NOTICES; i++)
		list[i].number = 0;
}

c_player_events::c_player_events()
{
	time = 0;
	loading = 1;
}

__forceinline void advance(dword *index)
{
	++*index;
	if (*index >= MOST_NOTICES)
		*index = 0;
}

void c_notices::function_3bb9e2(byte type, dword number, dword flags)
{
	dword notice_flags = 0;
	if (end == start && list[end].number != 0)
	{
		lost = 1;
		advance(&start);
	}
	list[end].number = number;
	list[end].type = type;
	if (flags & MESSAGE_HAS_TEXT)
		notice_flags = NOTICE_4;
	if (flags & 0x10)
		notice_flags |= NOTICE_8;
	if (flags & WANTED_BY_LISTED_TITLES)
		notice_flags |= NOTICE_100;
	list[end].flags = (flags & 0xff0000) << 4 | notice_flags;
	advance(&end);
}

long c_player_events::function_3bba68()
{
	function_3bb950();
	return counters[COUNTER_NEWS + 1] >> NEWS_OF_PEERS & 1;
}

void c_player_events::function_3bba7b(byte type, dword number, dword flags, long)
{
	notices.function_3bb9e2(type, number, flags);
}

long c_events::function_3bba92(long player)
{
	return players[player].function_3bba68();
}

void c_events::function_3bbaa8(long player, const s_message *message)
{
	players[player].function_3bba7b(message->type, message->number, message->flags, 0);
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
		players[i].seen[0] = NOTHING_SEEN;
		players[i].seen[1] = NOTHING_SEEN;
		players[i].seen[2] = NOTHING_SEEN;
		players[i].seen[3] = NOTHING_SEEN;
		continue;
found:
		players[i] = old[j];
	}
}

long c_notices::function_3bbb79(s_notice *out, long loading, dword do_not_wait, dword *flags)
{
	*flags = 0;
	memset(out, 0, sizeof(*out));
	if (do_not_wait == 0 && loading != 0)
	{
		*flags |= NOTICES_WAIT;
		return 0;
	}
	if (list[start].number == 0)
		return 0;
	*out = list[start];
	list[start].number = 0;
	start++;
	if (start >= MOST_NOTICES)
		start = 0;
	if (lost != 0)
	{
		lost = 0;
		*flags |= NOTICES_LOST;
	}
	if (list[start].number != 0)
		*flags |= NOTICES_MORE;
	return 1;
}

long c_player_events::function_3bbc15(long make_notices, s_message_news *added, s_message_news *removed)
{
	function_3bb950();
	long result = function_3bb89b(1, COUNTER_MESSAGES, COUNTER_DETAILS, &seen[1], &seen[2], added);
	if (result != 0 && make_notices != 0)
	{
		dword count = added->count > 3 ? 3 : added->count;
		for (dword i = 0; i < count; i++)
		{
			byte type = (byte)(added->details[i] >> 24);
			dword flags = added->details[i] & 0xffffff;
			if (client->function_3a924f(type, flags))
				function_3bba7b(type, added->numbers[i], flags, 1);
		}
	}
	return function_3bb89b(0, COUNTER_REMOVED, 0, &seen[3], 0, removed) | result;
}

long c_player_events::function_3bbcb4(s_notice *out, dword *flags)
{
	return notices.function_3bbb79(out, loading, client->get_notices_without_lists(), flags);
}

void c_events::function_3bbcd3(c_client *client)
{
	for (dword i = 0; i < 4; i++)
		players[i].function_3bbbf4(i, client);
}

long c_events::function_3bbcf6(long player, s_notice *out, dword *flags)
{
	return players[player].function_3bbcb4(out, flags);
}

long c_events::function_3bbd14(long player, long make_notices, s_message_news *added, s_message_news *removed)
{
	return players[player].function_3bbc15(make_notices, added, removed);
}
