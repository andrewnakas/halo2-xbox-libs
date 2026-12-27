// Online library: news about messages and the queue of notices of each player. The servers count for each user what happens; the
// network library keeps the newest counters. c_player_events::get_message_news compares them with those of the last look
// (messages_step asks it) and get_notice hands the title one notice after the other from the ring c_notices. The methods of c_events
// at the end pass a call on to one of the four players.
// @flags /O1 /Oi
#include "xonline_lib.h"

// c_player_events.counters: a counter is followed by what belongs to it, the newest first. The low byte of a counter has its size
// with what follows, less one, in the lowest two bits, and its place above them.
#define COUNTER_WORDS 15                     // dwords of all counters
#define COUNTER_NEWS 0                       // then a bit for each kind of news that waits at the server, NEWS_BIT
#define COUNTER_2 2                          // not read here
#define COUNTER_MESSAGES 3                   // messages that came in, then the numbers of three
#define COUNTER_DETAILS 7                    // then flags and types of the same three
#define COUNTER_REMOVED 11                   // messages that were removed, then the numbers of three
#define COUNTER_VALUE 0xffffff00
#define COUNTER_HEAD(place, size) ((place) << 2 | ((size) - 1))
#define LOOK_INTERVAL 15                     // ms
#define NEWEST 3                             // so many messages have their number behind a counter

// c_player_events.seen
#define SEEN_MESSAGES 1
#define SEEN_DETAILS 2
#define SEEN_REMOVED 3

#define MOST_NOTICES 8

// the flags of a notice, made from those of the message; the bits 16 to 23 of the message stand four places higher
#define MESSAGE_FLAG_10 0x10                 // meaning not known
#define NOTICE_4 4                           // the message has a text
#define NOTICE_8 8                           // flag 0x10 of the message
#define NOTICE_100 0x100                     // flag 0x20 of the message

// what the title learns with a notice
#define NOTICES_MORE 1                       // more are in the queue
#define NOTICES_LOST 2                       // there were more than the queue can hold
#define NOTICES_WAIT 0x80000000              // none yet: the list of messages is still being read

// Moves an index of the ring to the next place.
__forceinline void advance(dword *index)
{
	++*index;
	if (*index >= MOST_NOTICES)
		*index = 0;
}

// How much a counter has grown since the last look, and the numbers of the last three messages that came with it, with their details
// if wanted. `numbers` and `details` are places in the counters. True if it has grown; what was seen is updated then. If not, or if
// `out` is 0, false.
// @retail 0x3bb89b
long c_player_events::get_news(long with_details, dword numbers, dword details, dword *seen, dword *seen_details, s_message_news *out)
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
			dword last = out->count > NEWEST ? NEWEST - 1 : out->count - 1;   // they come the newest first and go out the oldest first
			for (dword i = 0; i < NEWEST; i++)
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

// Reads the counters of the player from the network library, unless that was done in the last 15 ms. A counter that the servers have
// not sent yet has the value 0.
// @retail 0x3bb950
void c_player_events::read_counters()
{
	if (time == 0 || function_3314b0() - time >= LOOK_INTERVAL)
	{
		memset(counters, 0, sizeof(counters));
		counters[COUNTER_NEWS] = COUNTER_HEAD(COUNTER_NEWS, 2);   // the network library fills in those that are named here
		counters[COUNTER_2] = COUNTER_HEAD(COUNTER_2, 1);
		counters[COUNTER_MESSAGES] = COUNTER_HEAD(COUNTER_MESSAGES, 1 + NEWEST);
		counters[COUNTER_DETAILS] = COUNTER_HEAD(COUNTER_DETAILS, 1 + NEWEST);
		counters[COUNTER_REMOVED] = COUNTER_HEAD(COUNTER_REMOVED, 1 + NEWEST);
		client->network_read_notices(player, counters, COUNTER_WORDS);
		time = function_3314b0();
	}
}

// An empty ring: a place is free if its number is 0.
// @symbol ??0c_notices@@QAE@XZ 0x3bb9ab
c_notices::c_notices()
{
	end = 0;
	start = 0;
	lost = 0;
	for (dword i = 0; i < MOST_NOTICES; i++)
		list[i].number = 0;
}

// The list of messages is still to be read, and the counters too. The rest follows in init.
// @symbol ??0c_player_events@@QAE@XZ 0x3bb9c8
c_player_events::c_player_events()
{
	time = 0;
	loading = 1;
}

// Puts a notice about a message into the ring. If it is full the oldest one is lost.
// @retail 0x3bb9e2
void c_notices::add(byte type, dword number, dword flags)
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
	if (flags & MESSAGE_FLAG_10)
		notice_flags |= NOTICE_8;
	if (flags & WANTED_BY_LISTED_TITLES)
		notice_flags |= NOTICE_100;
	list[end].flags = (flags & 0xff0000) << 4 | notice_flags;
	advance(&end);
}

// True if news about the watched players wait at the server.
// @retail 0x3bba68
long c_player_events::peer_news_wait()
{
	read_counters();
	return counters[COUNTER_NEWS + 1] >> NEWS_OF_PEERS & 1;
}

// Puts a notice about a message into the queue of the player. The last parameter is not used.
// @retail 0x3bba7b
void c_player_events::add_notice(byte type, dword number, dword flags, long)
{
	notices.add(type, number, flags);
}

// True if news about the players that this player watches wait at the server.
// @retail 0x3bba92
long c_events::events_peer_news_wait(long player)
{
	return players[player].peer_news_wait();
}

// Puts a notice about a message into the queue of a player.
// @retail 0x3bbaa8
void c_events::events_add_notice(long player, const s_message *message)
{
	players[player].add_notice(message->type, message->number, message->flags, 0);
}

// After a change of the users: moves counters and notices to the new places. A new player, or an empty place, starts as if nothing
// had been seen; the notices of the one before stay in the ring, as in the original.
// @retail 0x3bbacf
void c_events::events_change_players(const s_user *before, const s_user *after)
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

// Takes the oldest notice out of the ring: 1 if there was one, else 0 and `out` is all zero. The flags (NOTICES_..) say whether more
// are there, whether some were lost, or that the messages are still being read; then no notice is given, unless `do_not_wait` is set.
// @retail 0x3bbb79
long c_notices::take(s_notice *out, long loading, dword do_not_wait, dword *flags)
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

// The messages that came in and those that were removed since the last look. True if there are any. If `make_notices` is set, the
// newest three that came in become notices, as far as the title wants to know of them.
// @retail 0x3bbc15
long c_player_events::get_message_news(long make_notices, s_message_news *added, s_message_news *removed)
{
	read_counters();
	long result = get_news(1, COUNTER_MESSAGES, COUNTER_DETAILS, &seen[SEEN_MESSAGES], &seen[SEEN_DETAILS], added);
	if (result != 0 && make_notices != 0)
	{
		dword count = added->count > NEWEST ? NEWEST : added->count;
		for (dword i = 0; i < count; i++)
		{
			byte type = (byte)(added->details[i] >> 24);
			dword flags = added->details[i] & 0xffffff;
			if (client->messages_is_wanted(type, flags))
				add_notice(type, added->numbers[i], flags, 1);
		}
	}
	return get_news(0, COUNTER_REMOVED, 0, &seen[SEEN_REMOVED], 0, removed) | result;
}

// The next notice for the player: 1 if there was one, else 0. See c_notices::take.
// @retail 0x3bbcb4
long c_player_events::get_notice(s_notice *out, dword *flags)
{
	return notices.take(out, loading, client->get_notices_without_lists(), flags);
}

// Sets places and client of the four players; all counts as new.
// @retail 0x3bbcd3
void c_events::events_init(c_client *client)
{
	for (dword i = 0; i < 4; i++)
		players[i].init(i, client);
}

// The next notice for a player: 1 if there was one, else 0.
// @retail 0x3bbcf6
long c_events::events_get_notice(long player, s_notice *out, dword *flags)
{
	return players[player].get_notice(out, flags);
}

// The messages of a player that came in and those that were removed since the last look. True if there are any.
// @retail 0x3bbd14
long c_events::events_get_message_news(long player, long make_notices, s_message_news *added, s_message_news *removed)
{
	return players[player].get_message_news(make_notices, added, removed);
}
