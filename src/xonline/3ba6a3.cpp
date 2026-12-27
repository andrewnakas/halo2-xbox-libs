// Online library: statistics of the players. Values with a type tag and their size, the answer of the server copied into the
// caller's columns, transactions written as a stream of tagged values, and the tasks that send them.
// @flags /O1 /Oi
#include "xonline_lib.h"
// @symbol _memmove 0x320890

#define CP_UTF8 65001
#define E_FAIL                0x80004005
#define E_OUTOFMEMORY         0x8007000e
#define ONLINE_DONE           0x1500f0     // the task is finished
#define ONLINE_NOT_STARTED    0x80150005   // the library is not started
#define ONLINE_UNEXPECTED      0x80150007   // an answer that does not fit the question
#define ONLINE_BAD_REPLY      0x8015000a   // an answer that is cut off or of no known form
#define STATS_FILE_WANTED     0x159203     // the statistics are written, a file has to follow

#define COLUMN_ID_NAME 0xfffd              // the name of the player, up to 32 characters
#define COLUMN_ID_TEXT 0xfffb              // up to 0x300 bytes of text

// the type of a column, here and in the messages about columns
enum { COLUMN_EMPTY, COLUMN_DWORD, COLUMN_QWORD, COLUMN_DOUBLE, COLUMN_TEXT, COLUMN_TYPE_COUNT };

// the tag in front of a value in the stream of changes; the types of s_stats_value have the same numbers
enum { VALUE_EMPTY, VALUE_BYTE, VALUE_WORD, VALUE_DWORD, VALUE_QWORD, VALUE_DOUBLE, VALUE_TEXT, VALUE_USER };

// kinds of changes with a form of their own. Two kinds share a form; what differs between them the server decides.
#define CHANGE_USER        0x8001
#define CHANGE_TEAM        0x8002
#define CHANGE_USER_2      0x8003
#define CHANGE_TEAM_2      0x8004
#define CHANGE_USER_PAIR   0x8005
#define CHANGE_TEAM_PAIR   0x8006
#define CHANGE_USER_TEST   0x8007
#define CHANGE_TEAM_TEST   0x8008

#define SERVICE_STATS 7                    // number of the statistics servers
#define STATS_COMMIT_METHOD 7              // their method for a file that is in place
#define REQUEST_TIMEOUT 30000              // ms
// kinds of the statistics task, see g_online_stats_page_indices
#define STATS_WRITE 0
#define STATS_READ  1
#define STATS_POST  4                      // the only kind that may wait for another task; nothing here starts one

// tags of the memory
#define MEMORY_BODY       0x30
#define MEMORY_REPLY      0x31
#define MEMORY_STATS_TASK 0x802f

#pragma pack(push, 4)

struct s_stats_value                    // 0x18 bytes: a parameter of a transaction
{
	long type;                    // 0x0: VALUE_..
	dword unknown_4;
	union
	{
		byte value8;              // 0x8
		word value16;
		dword value;
		qword value64;
		const wchar *text;
	};
	dword unknown_10[2];
};

struct s_stats_change                   // 0x88 bytes: one step of a transaction. The kinds say no more than their contents do.
{
	word kind;                    // 0x0
	dword unknown_4;
	union
	{
		struct                    // any other kind: a list of parameters
		{
			dword count;          // 0x8
			s_stats_value *values;      // 0xc
		} list;
		struct                    // CHANGE_USER, CHANGE_USER_2: columns of a player
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			dword field_18;       // 0x18: goes out as a word
			dword count;          // 0x1c
			s_stats_column *columns;    // 0x20
		} user;
		struct                    // CHANGE_TEAM, CHANGE_TEAM_2: columns of a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			dword field_3c;       // 0x3c: goes out as a word
			dword count;          // 0x40
			s_stats_column *columns;    // 0x44
		} team;
		struct                    // CHANGE_USER_PAIR: two players and three numbers, perhaps the result of a match
		{
			xuid_t first;         // 0x8
			xuid_t second;        // 0x14
			dword board;          // 0x20
			dword field_24;       // 0x24: goes out as a word
			double values[3];     // 0x28
		} pair;
		struct                    // CHANGE_TEAM_PAIR: the same for two teams
		{
			xuid_t first[4];      // 0x8
			xuid_t second[4];     // 0x38
			dword board;          // 0x68
			dword field_6c;       // 0x6c: goes out as a word
			double values[3];     // 0x70
		} teams;
		struct                    // CHANGE_USER_TEST: a column of a player, presumably a condition for other steps
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			byte field_18;        // 0x18: perhaps the kind of comparison
			dword unknown_1c;
			s_stats_column column;      // 0x20
		} user_test;
		struct                    // CHANGE_TEAM_TEST: the same for a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			byte field_3c;        // 0x3c
			s_stats_column column;      // 0x40
		} team_test;
	};
};

// the message: a head, then the values with their tags
struct s_stats_change_head { word kind; word count; };           // count: values that follow

#pragma pack(push, 1)
struct s_stats_changes { dword title_id; word count; byte data[1]; };
struct s_stats_packed_row { qword id; dword board; };
struct s_stats_packed_column { word id; byte type; };
struct s_stats_packed_request { dword title_id; qword id; dword board; dword count; };
#pragma pack(pop)

typedef HRESULT (c_client::*commit_callback)(s_commit_task *);

struct s_sent_files               // the task that has sent the files, from its 0x1c0 on (s_files_task in 3ab6a6.cpp); it holds the other
{
	byte unknown_00[0x18];
	dword packed_size;            // 0x18
	dword unknown_1c;
	dword disk_size;              // 0x20
	byte unknown_24[0x21d98 - 0x24];
	s_commit_task task;           // 0x21d98
};

struct s_stats_page { long service; const char *path; };

#pragma pack(pop)

extern const dword g_online_stats_type_sizes[5];           // sizes of the types of columns; of a text the most
extern const s_stats_page g_online_stats_pages[8];       // the pages of the statistics servers
extern const dword g_online_stats_page_indices[6];           // which page a kind of task uses

// Writes a text as UTF-8 without a zero at the end, gives its length and returns the place behind it. An empty text, or one
// that cannot be converted, has length 0.
// @retail 0x3ba6a3
byte *c_client::text_to_utf8(word *length, byte *out, const wchar *text)
{
	int size = lstrlenW(text);
	if (*text == 0)
		size = 0;
	else
	{
		int most = size * 3;
		if (most <= 0xffff)
			most = 0xffff;            // at least, not at most: the room behind out is not checked
		size = WideCharToMultiByte(CP_UTF8, 0, text, size, (char *)out, most, 0, 0);
		if (size == 0 || size > 0xffff)
			size = 0;
	}
	if (length != 0)
		*length = (word)size;
	return out + (word)size;
}

// How many bytes a column takes in the stream of changes, with its number and the two tags. 0 for a text, which cannot stand
// there.
// @retail 0x3ba6ff
dword __stdcall online_stats_column_size(const s_stats_column *column)
{
	switch (column->type)
	{
	case COLUMN_EMPTY:
		return 4;
	case COLUMN_DWORD:
		return 8;
	case COLUMN_QWORD:
		return 12;
	case COLUMN_DOUBLE:
		return 12;
	}
	return 0;
}

// Writes a tag and the bytes of a value, and moves the cursor behind them.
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

// Writes a column into the stream of changes: its number, then its value. The last parameter, the room that is left, is not
// used.
// @retail 0x3ba75c
void __stdcall online_stats_put_column(byte **cursor, const s_stats_column *column, dword)
{
	online_stats_put_value(cursor, VALUE_WORD, &column->id, 2);
	switch (column->type)
	{
	case COLUMN_EMPTY:
		{
			byte *to = *cursor;
			*to++ = VALUE_EMPTY;
			*cursor = to;
		}
		break;
	case COLUMN_DWORD:
		online_stats_put_value(cursor, VALUE_DWORD, &column->value, 4);
		break;
	case COLUMN_QWORD:
		online_stats_put_value(cursor, VALUE_QWORD, &column->value, 8);
		break;
	case COLUMN_DOUBLE:
		online_stats_put_value(cursor, VALUE_DOUBLE, &column->value, 8);
		break;
	}
}

// The result of writing statistics. If the server wants a file, also its name on the server, and the users or teams that refer
// to it.
// @retail 0x3ba7b3
HRESULT c_client::stats_write_get_result(s_stats_task *task, void **file, void **references, dword *count)
{
	void *name = 0;
	dword reference_count = 0;
	void *users = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (task->result == STATS_FILE_WANTED)
	{
		s_file_report *report = &task->commit.report;
		reference_count = report->count;
		name = &task->file_name;
		users = report->name + report->name_length;
	}
	if (file != 0)
		*file = name;
	if (count != 0)
		*count = reference_count;
	if (references != 0)
		*references = users;
	return task->result;
}

__forceinline s_stats_column *find_column(s_stats_row *row, word id)
{
	for (dword i = 0; i < row->count; i++)
		if (row->columns[i].id == id)
			return &row->columns[i];
	return 0;
}

// Copies the values from the answer of the server into the title's columns, the texts into its buffer. Every row must be for
// the player and board that were asked for.
// @retail 0x3ba817
HRESULT c_client::stats_read_get_result(s_stats_task *task, dword count, s_stats_row *rows, dword texts_size, byte *texts)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword at = 0;
	byte *data = 0;
	dword texts_used = 0;
	dword size, status;
	qword done, total;
	result = web_request_get_results(&task->request, &data, &size, &done, &total, &status, 0);
	if (FAILED(result))
		goto done;
	result = 0;
	size = (dword)done;
	dword i;
	for (i = 0; i < count; i++)
	{
		if (size - at < sizeof(s_stats_packed_row))
		{
			result = ONLINE_BAD_REPLY;
			goto done;
		}
		s_stats_packed_row *row = (s_stats_packed_row *)(data + at);
		at += sizeof(s_stats_packed_row);
		if (rows[i].id != row->id || rows[i].board != row->board)
		{
			result = ONLINE_UNEXPECTED;
			goto done;
		}
		for (dword j = 0; j < rows[i].count; j++)
		{
			if (size - at < sizeof(s_stats_packed_column))
			{
				result = ONLINE_BAD_REPLY;
				goto done;
			}
			s_stats_packed_column *packed = (s_stats_packed_column *)(data + at);
			at += sizeof(s_stats_packed_column);
			s_stats_column *column = 0;
			for (dword k = 0; k < rows[i].count; k++)
				if (rows[i].columns[k].id == packed->id)
				{
					column = &rows[i].columns[k];
					break;
				}
			if (column == 0)
			{
				result = ONLINE_UNEXPECTED;
				goto done;
			}
			if (packed->type >= COLUMN_TYPE_COUNT)
			{
				result = ONLINE_BAD_REPLY;
				goto done;
			}
			column->type = packed->type;
			if (column->type != COLUMN_TEXT)
			{
				if (size - at < g_online_stats_type_sizes[packed->type])
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				memcpy(&column->value, data + at, g_online_stats_type_sizes[packed->type]);
				at += g_online_stats_type_sizes[packed->type];
			}
			else if (column->id == COLUMN_ID_NAME)
			{
				if (size - at < 1)
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				dword length = data[at];
				at++;
				if (size - at < length)
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				if (texts_size - texts_used < length + 2)
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				column->text = (wchar *)(texts + texts_used);
				memcpy(texts + texts_used, data + at, length);
				*(wchar *)(texts + texts_used + length) = 0;
				texts_used += length + 2;
				at += length;
			}
			else
			{
				if (size - at < 2)
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				dword length = *(word *)(data + at);
				at += 2;
				if (size - at < length)
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				int wide = MultiByteToWideChar(CP_UTF8, 0, (char *)data + at, length, 0, 0);
				dword bytes = wide * 2;
				if (texts_size - texts_used < bytes + 2)
				{
					result = E_FAIL;
					goto done;
				}
				column->text = (wchar *)(texts + texts_used);
				if (MultiByteToWideChar(CP_UTF8, 0, (char *)data + at, length, (wchar *)(texts + texts_used), wide) != wide)
				{
					result = ONLINE_UNEXPECTED;
					goto done;
				}
				*(wchar *)(texts + texts_used + bytes) = 0;
				texts_used += length * 2 + 2;        // by the bytes in the answer, not by the characters: may come out larger than texts_size
				at += length;
			}
		}
	}
done:
	return result;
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
