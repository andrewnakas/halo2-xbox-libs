// Online library: news about messages and the queue of notices of each player. The servers count for each user what happens; the
// network library keeps the newest counters. c_player_events::get_message_news compares them with those of the last look
// (messages_step asks it) and get_notice hands the title one notice after the other from the ring c_notices. The methods of c_events
// at the end pass a call on to one of the four players.
// @flags /O1 /Oi
#include "xonline_lib.h"

// c_player_events.counters: a counter is followed by what belongs to it, the newest first. The low byte of a counter has its size
// with what follows, less one, in the lowest two bits, and its place above them.
#define k_counter_news 0                       // then a bit for each kind of news that waits at the server, NEWS_BIT
#define k_counter_2 2                          // not read here
#define k_counter_messages 3                   // messages that came in, then the numbers of three
#define k_counter_details 7                    // then flags and types of the same three
#define k_counter_removed 11                   // messages that were removed, then the numbers of three
#define k_counter_value 0xffffff00
#define COUNTER_HEAD(place, size) ((place) << 2 | ((size) - 1))
#define k_look_interval 15                     // ms
#define k_details_type_shift 24                // in what is after k_counter_details: the type of the message in the high byte,
#define k_details_flags 0xffffff               // its flags below

// c_player_events.seen
#define k_seen_messages 1
#define k_seen_details 2
#define k_seen_removed 3

// Flags in the news of the server, besides k_wanted_... The notice for the title has the flags of a message instead (k_message_..), see
// c_notices::add; the names of these two come from the flags that they become there.
#define k_news_has_file 8
#define k_news_has_text 0x10

// what the title learns with a notice
#define k_notices_more 1                       // more are in the queue
#define k_notices_lost 2                       // there were more than the queue can hold
#define k_notices_wait 0x80000000              // notices stay in the queue while the message list loads

// Moves an index of the ring to the next place.
__forceinline void advance(dword *index)
{
	++*index;
	if (*index >= k_most_notices)
		*index = 0;
}

// Looks how much a counter has grown since the last look: `out->count`, which can be more than three. Gives the numbers of the last three
// messages that came with it, the oldest first, with their details if wanted. `numbers` and `details` are places in the counters. True if it has
// grown, and then it counts as seen. If not, false, with `out->count` 0 and the rest of `out` as it was. Also false if `out` is 0.
// @retail 0x3bb89b
long c_player_events::get_news(long with_details, dword numbers, dword details, dword *seen, dword *seen_details, s_message_news *out)
{
	if (out != 0)
	{
		out->count = 0;
		dword now = counters[numbers] & k_counter_value;
		dword details_now;
		if (with_details)
			details_now = counters[details] & k_counter_value;
		if (now > *seen)
		{
			out->count = (now - *seen) >> 8;
			*seen = now;
			if (with_details)
				*seen_details = details_now;
			dword last = out->count > k_newest ? k_newest - 1 : out->count - 1;   // they come the newest first and go out the oldest first
			for (dword i = 0; i < k_newest; i++)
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
	if (time == 0 || GetTickCount() - time >= k_look_interval)
	{
		memset(counters, 0, sizeof(counters));
		counters[k_counter_news] = COUNTER_HEAD(k_counter_news, 2);   // the network library fills in those that are named here
		counters[k_counter_2] = COUNTER_HEAD(k_counter_2, 1);
		counters[k_counter_messages] = COUNTER_HEAD(k_counter_messages, 1 + k_newest);
		counters[k_counter_details] = COUNTER_HEAD(k_counter_details, 1 + k_newest);
		counters[k_counter_removed] = COUNTER_HEAD(k_counter_removed, 1 + k_newest);
		client->network_read_notices(player, counters, k_counter_words);
		time = GetTickCount();
	}
}

// Makes an empty ring: a place is free if its number is 0.
// @symbol ??0c_notices@@QAE@XZ 0x3bb9ab
c_notices::c_notices()
{
	end = 0;
	start = 0;
	lost = 0;
	for (dword i = 0; i < k_most_notices; i++)
		list[i].number = 0;
}

// Notes that the list of messages is still to be read, and the counters too. The rest follows in init.
// @symbol ??0c_player_events@@QAE@XZ 0x3bb9c8
c_player_events::c_player_events()
{
	time = 0;
	loading = 1;
}

// Puts a notice about a message into the ring. If it is full the oldest one is lost. `flags` are those in the news of the server: they get
// the places that they have in a message, and the bits 16 to 23 come four places higher. As in the original events_add_notice gives the
// flags of a message here, which have their places already: the notice of a message with a text then says that it has a file, and that a
// message has a file is not told.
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
	if (flags & k_news_has_file)
		notice_flags = k_message_has_file;
	if (flags & k_news_has_text)
		notice_flags |= k_message_has_text;
	if (flags & k_wanted_by_listed_titles)
		notice_flags |= k_message_of_listed_title;
	list[end].flags = (flags & 0xff0000) << 4 | notice_flags;
	advance(&end);
}

// Returns true if news about the watched players waits at the server.
// @retail 0x3bba68
long c_player_events::peer_news_wait()
{
	read_counters();
	return counters[k_counter_news + 1] >> k_news_of_peers & 1;
}

// Puts a notice about a message into the queue of the player. The last parameter is not used.
// @retail 0x3bba7b
void c_player_events::add_notice(byte type, dword number, dword flags, long)
{
	notices.add(type, number, flags);
}

// Returns true if news about the players that this player watches waits at the server.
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

// After a change of the users: moves counters and notices to the new places. A new player, or an empty place, starts as if nothing had been
// seen. As in the original two things stay with the old place: a player who has moved gets the counters of whoever is there now, because
// the copy keeps the number by which read_counters asks the network library; and a new player finds the notices of the one before in the
// ring.
// @retail 0x3bbacf
void c_events::events_change_players(const s_user *before, const s_user *after)
{
	c_player_events old[k_most_users];
	memcpy(old, players, sizeof(players));
	for (dword i = 0; i < k_most_users; i++)
	{
		dword j;
		for (j = 0; j < k_most_users; j++)
			if (before[j].id != 0 && before[j].id == after[i].id)
				goto found;
		FORGET_SEEN(players[i]);
		continue;
found:
		players[i] = old[j];
	}
}

// Takes the oldest notice out of the ring and returns 1. The flags (k_notices_..) say whether more notices remain or any were lost.
// While the message list loads, a clear `do_not_wait` leaves the ring untouched and sets k_notices_wait.
// Returns 0 with `out` all zero when waiting or when the ring is empty.
// @retail 0x3bbb79
long c_notices::take(s_notice *out, long loading, dword do_not_wait, dword *flags)
{
	*flags = 0;
	memset(out, 0, sizeof(*out));
	if (do_not_wait == 0 && loading != 0)
	{
		*flags |= k_notices_wait;
		return 0;
	}
	if (list[start].number == 0)
		return 0;
	*out = list[start];
	list[start].number = 0;
	advance(&start);
	if (lost != 0)
	{
		lost = 0;
		*flags |= k_notices_lost;
	}
	if (list[start].number != 0)
		*flags |= k_notices_more;
	return 1;
}

// Tells how many messages came in and how many were removed since the last look, and the numbers of the newest three of each, the oldest of them
// first. True if there are any. If `make_notices` is set, the newest three that came in become notices, as far as the title wants to know of them.
// @retail 0x3bbc15
long c_player_events::get_message_news(long make_notices, s_message_news *added, s_message_news *removed)
{
	read_counters();
	long result = get_news(1, k_counter_messages, k_counter_details, &seen[k_seen_messages], &seen[k_seen_details], added);
	if (result != 0 && make_notices != 0)
	{
		dword count = added->count > k_newest ? k_newest : added->count;
		for (dword i = 0; i < count; i++)
		{
			byte type = (byte)(added->details[i] >> k_details_type_shift);
			dword flags = added->details[i] & k_details_flags;
			if (client->messages_is_wanted(type, flags))
				add_notice(type, added->numbers[i], flags, 1);
		}
	}
	return get_news(0, k_counter_removed, 0, &seen[k_seen_removed], 0, removed) | result;
}

// Returns 1 and takes the next notice for the player, or 0 if the queue is empty or delivery waits for the message list.
// See c_notices::take for the flags.
// @retail 0x3bbcb4
long c_player_events::get_notice(s_notice *out, dword *flags)
{
	return notices.take(out, loading, client->get_notices_without_lists(), flags);
}

// Sets places and client of the four players; all counts as new.
// @retail 0x3bbcd3
void c_events::events_init(c_client *client)
{
	for (dword i = 0; i < k_most_users; i++)
		players[i].init(i, client);
}

// Returns 1 and takes the next notice for a player, or 0 if the queue is empty or delivery waits for the message list.
// @retail 0x3bbcf6
long c_events::events_get_notice(long player, s_notice *out, dword *flags)
{
	return players[player].get_notice(out, flags);
}

// Does the same for a player as c_player_events::get_message_news: how many messages came in and were removed, and the numbers of the newest.
// True if there are any.
// @retail 0x3bbd14
long c_events::events_get_message_news(long player, long make_notices, s_message_news *added, s_message_news *removed)
{
	return players[player].get_message_news(make_notices, added, removed);
}
