// Online library: statistics of the players: the changes that a report of the arbitration carries (arbitration_report_start), written as a
// stream of values, each with a byte in front that tells its type. stats_changes_size works out how long the stream gets, then
// stats_put_changes writes it; the two must agree. Statistics that are written without arbitration go another way: stats_tasks.cpp.
// Only for the compiler online_stats_column_size is in another file (stats_results.cpp): its body must not be seen here.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

// kinds of changes with a form of their own. Two kinds share a form; what differs between them the server decides.
#define k_change_user        0x8001
#define k_change_team        0x8002
#define k_change_user_2      0x8003
#define k_change_team_2      0x8004
#define k_change_user_pair   0x8005
#define k_change_team_pair   0x8006
#define k_change_user_test   0x8007
#define k_change_team_test   0x8008

#define TOP_BYTE_IS_FE(x) top_byte_is_fe(*(qword *)&(x))


// The tag in front of a value in the stream of changes; the types of s_stats_value have the same numbers.
enum e_value { _value_empty, _value_byte, _value_word, _value_dword, _value_qword, _value_double, _value_text, _value_user };

#pragma pack(push, 4)
struct s_stats_value              // 0x18 bytes: a parameter of a transaction
{
	long type;                    // 0x0: _value_..
	dword pad_4;
	union
	{
		byte value8;              // 0x8
		word value16;
		dword value;
		qword value64;            // also the id of a user
		double value_double;
		const wchar *text;
	};
	dword unused_10[2];
};
CHECK_SIZE(s_stats_value, 0x18);

struct s_stats_change             // 0x88 bytes: one step of a transaction. The kinds say no more than their contents do.
{
	word kind;                    // 0x0
	dword pad_4;
	union
	{
		struct                    // any other kind: a list of parameters
		{
			dword count;          // 0x8
			s_stats_value *values; // 0xc
		} list;
		struct                    // k_change_user, k_change_user_2: columns of a player
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			dword condition;      // 0x18: the number of a step with a test, counted from 1, on which this one depends; goes out as a word
			dword count;          // 0x1c
			s_stats_column *columns; // 0x20
		} user;
		struct                    // k_change_team, k_change_team_2: columns of a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			dword condition;      // 0x3c, sent as a word like the next two. The game pairs player updates with player tests.
			dword count;          // 0x40
			s_stats_column *columns; // 0x44
		} team;
		struct                    // k_change_user_pair: two players and three numbers, perhaps the result of a match
		{
			xuid_t first;         // 0x8
			xuid_t second;        // 0x14
			dword board;          // 0x20
			dword condition;      // 0x24
			double values[3];     // 0x28
		} pair;
		struct                    // k_change_team_pair: the same for two teams
		{
			xuid_t first[4];      // 0x8
			xuid_t second[4];     // 0x38
			dword board;          // 0x68
			dword condition;      // 0x6c
			double values[3];     // 0x70
		} teams;
		struct                    // k_change_user_test: a test of a column of a player; other steps name it in `condition`
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			byte test;            // 0x18: which test; the game uses 4, 6 and 7. The server makes it, so what each does is not visible here
			dword pad_1c;
			s_stats_column column; // 0x20
		} user_test;
		struct                    // k_change_team_test: the same for a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			byte test;            // 0x3c
			s_stats_column column; // 0x40
		} team_test;
	};
};
CHECK_SIZE(s_stats_change, 0x88);

// One change in the message: this head, then the values with their tags.
struct s_stats_change_head { word kind; word count; }; // count: values that follow
CHECK_SIZE(s_stats_change_head, 0x4);
#pragma pack(pop)

#pragma pack(push, 1)
struct s_stats_changes { dword title_id; word count; byte data[1]; };   // the message; count: of the changes
CHECK_SIZE(s_stats_changes, 0x7);
#pragma pack(pop)

void __stdcall online_stats_put_value(byte **cursor, byte type, const void *data, dword size);

// Returns true if the top byte of an id is 0xfe. What such ids stand for is not visible here: stats_add_change_size notes that there is one,
// but the report of the arbitration, for which the sizes are, does not use the answer.
__forceinline bool top_byte_is_fe(qword id)
{
	return (id & 0xff00000000000000) == 0xfe00000000000000;
}

// Writes a word with its tag and moves the cursor after it.
__forceinline void put_word(byte **cursor, word value)
{
	online_stats_put_value(cursor, _value_word, &value, 2);
}

// Writes one value with its tag, `size` bytes, and moves the cursor after it.
// Only for the compiler this one and the next are in front of their callers: so it sees that they do not keep the address of the cursor.
// @retail 0x3ba726
void __stdcall online_stats_put_value(byte **cursor, byte type, const void *data, dword size)
{
	byte *to = *cursor;
	*to++ = type;
	if (size > 0)
	{
		memcpy(to, data, size);
		to += size;
	}
	*cursor = to;
}

// Writes a column into the stream of changes: its number, then its value. A text cannot be there: of it only the number is written, though
// online_stats_column_size counts 0. The last parameter, the room that is left, is not used.
// @retail 0x3ba75c
void __stdcall online_stats_put_column(byte **cursor, const s_stats_column *column, dword)
{
	online_stats_put_value(cursor, _value_word, &column->id, 2);
	switch (column->type)
	{
	case _column_empty:
		{
			byte *to = *cursor;
			*to++ = _value_empty;
			*cursor = to;
		}
		break;
	case _column_dword:
		online_stats_put_value(cursor, _value_dword, &column->value, 4);
		break;
	case _column_qword:
		online_stats_put_value(cursor, _value_qword, &column->value, 8);
		break;
	case _column_double:
		online_stats_put_value(cursor, _value_double, &column->value, 8);
		break;
	}
}

// Copies up to four user ids in rising order; the first id 0 ends the list, and the rest is filled with 0.
// @retail 0x3baaa7
void c_client::stats_sort_users(const xuid_t *users, qword *ids)
{
	dword count;
	for (count = 0; count < 4; count++)
	{
		if (*(qword *)&users[count] == 0)
		{
			for (; count < 4; count++)
				ids[count] = 0;
			return;
		}
		dword i;
		for (i = 0; i < count; i++)
			if (ids[i] > *(qword *)&users[count])
			{
				memmove(&ids[i + 1], &ids[i], (count - i) * sizeof(*ids));
				break;
			}
		ids[i] = *(qword *)&users[count];
	}
}

// Returns the size of several columns in the stream of changes, in bytes.
// @retail 0x3bab3a
dword c_client::stats_columns_size(dword count, const s_stats_column *columns, const s_stats_change *)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
		size += online_stats_column_size(&columns[i]);
	return size;
}

// Adds the size of one change in the stream to *size, in bytes. Also sets *has_fe_id if one of its ids has the top byte 0xfe; of a team only the
// first member is looked at, of a pair only the first of the two. `caller` and `count` are not used. The only error is k_online_not_started.
// @retail 0x3bab61
HRESULT c_client::stats_add_change_size(const char *caller, dword count, s_stats_change *changes, dword index, dword *size, dword *has_fe_id)
{
	if (this == 0)
		return k_online_not_started;
	*size += sizeof(s_stats_change_head);
	// the ids, the numbers and the columns or values that follow the head, by the kind of change
	switch (changes[index].kind)
	{
	case k_change_user:
	case k_change_user_2:
		if (TOP_BYTE_IS_FE(changes[index].user.user))
			*has_fe_id = 1;
		*size += stats_columns_size(changes[index].user.count, changes[index].user.columns, &changes[index]) + k_size_user + k_size_dword + k_size_word;
		break;
	case k_change_team:
	case k_change_team_2:
		if (TOP_BYTE_IS_FE(changes[index].team.users[0]))
			*has_fe_id = 1;
		*size += stats_columns_size(changes[index].team.count, changes[index].team.columns, &changes[index]) + k_size_team + k_size_dword + k_size_word;
		break;
	case k_change_user_pair:
		if (TOP_BYTE_IS_FE(changes[index].pair.first))
			*has_fe_id = 1;
		*size += 2 * k_size_user + k_size_dword + k_size_word + 3 * k_size_double;
		break;
	case k_change_team_pair:
		if (TOP_BYTE_IS_FE(changes[index].teams.first[0]))
			*has_fe_id = 1;
		*size += 2 * k_size_team + k_size_dword + k_size_word + 3 * k_size_double;
		break;
	case k_change_user_test:
		if (TOP_BYTE_IS_FE(changes[index].user_test.user))
			*has_fe_id = 1;
		*size += online_stats_column_size(&changes[index].user_test.column) + k_size_user + k_size_dword + k_size_byte;
		break;
	case k_change_team_test:
		if (TOP_BYTE_IS_FE(changes[index].team_test.users[0]))
			*has_fe_id = 1;
		*size += online_stats_column_size(&changes[index].team_test.column) + k_size_team + k_size_dword + k_size_byte;
		break;
	default:
		for (dword i = 0; i < changes[index].list.count; i++)   // Count a tag even for an empty parameter.
		{
			*size += 1;                       // the tag
			switch (changes[index].list.values[i].type)
			{
			case _value_byte:
				*size += 1;
				break;
			case _value_word:
				*size += 2;
				break;
			case _value_dword:
				*size += 4;
				break;
			case _value_qword:
				*size += 8;
				break;
			case _value_double:
				*size += 8;
				break;
			case _value_text:
				{
					int length = wcslen(changes[index].list.values[i].text);   // Include the length field but omit the final zero.
					length = WideCharToMultiByte(CP_UTF8, 0, changes[index].list.values[i].text, length, 0, 0, 0, 0);
					*size += length + sizeof(word);
				}
				break;
			case _value_user:
				{
					*size += 8;
					qword id = changes[index].list.values[i].value64;
					if (TOP_BYTE_IS_FE(id))
						*has_fe_id = 1;
				}
				break;
			}
		}
		break;
	}
	return 0;
}

// Gives the size of the stream for a list of changes, in bytes: the head, then each change. *has_fe_id becomes 1 if one of the ids that
// stats_add_change_size looks at has the top byte 0xfe, else 0.
// @retail 0x3bad83
HRESULT c_client::stats_changes_size(const char *caller, dword count, s_stats_change *changes, dword *size, dword *has_fe_id)
{
	*has_fe_id = 0;
	*size = sizeof(s_stats_changes) - 1;
	for (dword i = 0; i < count; i++)
	{
		HRESULT result = stats_add_change_size(caller, count, changes, i, size, has_fe_id);
		if (FAILED(result))
			return result;
	}
	return 0;
}

// Writes the three numbers of a change for two players or two teams.
#define PUT_PAIR_VALUES(cursor, values) \
	online_stats_put_value(cursor, _value_double, &values[0], 8); \
	online_stats_put_value(cursor, _value_double, &values[1], 8); \
	online_stats_put_value(cursor, _value_double, &values[2], 8);

// Writes the ids of a team, sorted, each with its tag. `ids` has room for the four.
__forceinline void put_team(c_client *client, byte **cursor, const xuid_t *users, qword *ids)
{
	client->stats_sort_users(users, ids);
	for (long k = 0; k < 4; k++)
		online_stats_put_value(cursor, _value_user, &ids[k], 8);
}

// Writes a list of changes as a stream: title and number, then for each change its kind, the number of its values, and the values with their
// tags. The members of a team are sorted. `size` is what stats_changes_size has given; the room is not checked.
// @retail 0x3badc9
void c_client::stats_put_changes(dword title_id, dword count, s_stats_change *changes, s_stats_changes *out, dword size)
{
	out->title_id = title_id;
	out->count = (word)count;
	byte *cursor = out->data;
	qword ids[4];
	for (dword i = 0; i < count; i++)
	{
		// the head; how many values follow it is known in each case below
		s_stats_change *change = &changes[i];
		s_stats_change_head *head = (s_stats_change_head *)cursor;
		head->kind = change->kind;
		cursor += sizeof(*head);
		switch (change->kind)
		{
		case k_change_user:
		case k_change_user_2:
			{
				head->count = (word)change->user.count * 2 + 3;       // two for each column: its number and its value
				online_stats_put_value(&cursor, _value_user, &change->user.user, 8);
				online_stats_put_value(&cursor, _value_dword, &change->user.board, 4);
				put_word(&cursor, (word)change->user.condition);
				for (dword j = 0; j < change->user.count; j++)
					online_stats_put_column(&cursor, &change->user.columns[j], (byte *)out - cursor + size);
			}
			break;
		case k_change_team:
		case k_change_team_2:
			{
				head->count = ((word)change->team.count + 3) * 2;     // the same with four users
				put_team(this, &cursor, change->team.users, ids);
				online_stats_put_value(&cursor, _value_dword, &change->team.board, 4);
				put_word(&cursor, (word)change->team.condition);
				for (dword j = 0; j < change->team.count; j++)
					online_stats_put_column(&cursor, &change->team.columns[j], (byte *)out - cursor + size);
			}
			break;
		case k_change_user_pair:
			{
				head->count = 7;                                      // two users, board, condition, three numbers
				online_stats_put_value(&cursor, _value_user, &change->pair.first, 8);
				online_stats_put_value(&cursor, _value_user, &change->pair.second, 8);
				online_stats_put_value(&cursor, _value_dword, &change->pair.board, 4);
				put_word(&cursor, (word)change->pair.condition);
				PUT_PAIR_VALUES(&cursor, change->pair.values)
			}
			break;
		case k_change_team_pair:
			{
				head->count = 13;                                     // the same with eight users
				put_team(this, &cursor, change->teams.first, ids);
				put_team(this, &cursor, change->teams.second, ids);
				online_stats_put_value(&cursor, _value_dword, &change->teams.board, 4);
				put_word(&cursor, (word)change->teams.condition);
				PUT_PAIR_VALUES(&cursor, change->teams.values)
			}
			break;
		case k_change_user_test:
			head->count = 5;                                          // user, board, test, number and value of the column
			online_stats_put_value(&cursor, _value_user, &change->user_test.user, 8);
			online_stats_put_value(&cursor, _value_dword, &change->user_test.board, 4);
			online_stats_put_value(&cursor, _value_byte, &change->user_test.test, 1);
			online_stats_put_column(&cursor, &change->user_test.column, (byte *)out - cursor + size);
			break;
		case k_change_team_test:
			{
				head->count = 8;                                      // the same with four users
				put_team(this, &cursor, change->team_test.users, ids);
				online_stats_put_value(&cursor, _value_dword, &change->team_test.board, 4);
				online_stats_put_value(&cursor, _value_byte, &change->team_test.test, 1);
				online_stats_put_column(&cursor, &change->team_test.column, (byte *)out - cursor + size);
			}
			break;
		default:
			// a list of parameters, each written by its type
			head->count = (word)change->list.count;
			for (dword j = 0; j < change->list.count; j++)
			{
				s_stats_value *value = &change->list.values[j];
				switch (value->type)
				{
				case _value_empty:
					*cursor++ = _value_empty;
					break;
				case _value_byte:
					online_stats_put_value(&cursor, _value_byte, &value->value8, sizeof(value->value8));
					break;
				case _value_word:
					online_stats_put_value(&cursor, _value_word, &value->value16, sizeof(value->value16));
					break;
				case _value_dword:
					online_stats_put_value(&cursor, _value_dword, &value->value, sizeof(value->value));
					break;
				case _value_qword:
					online_stats_put_value(&cursor, _value_qword, &value->value64, sizeof(value->value64));
					break;
				case _value_double:
					online_stats_put_value(&cursor, _value_double, &value->value_double, sizeof(value->value_double));
					break;
				case _value_text:
					{
						// UTF-8 without a 0 at its end; the length in bytes is in front of it, and is known only afterward
						*cursor++ = _value_text;
						int length = wcslen(value->text);
						length = WideCharToMultiByte(CP_UTF8, 0, value->text, length, (char *)cursor + 2, (byte *)out - cursor + size, 0, 0);
						byte *to = cursor;
						*(word *)to = (word)length;
						cursor = to + length + 2;
					}
					break;
				case _value_user:
					online_stats_put_value(&cursor, _value_user, &value->value64, sizeof(value->value64));
					break;
				}
			}
			break;
		}
	}
}
