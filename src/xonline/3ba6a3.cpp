// Online library: statistics of the players. Values with a type tag and their size, the answer of the server copied into the
// caller's columns, transactions written as a stream of tagged values, and the tasks that send them.
// @flags /O1 /Oi
#include "xl.h"
// @symbol _memmove 0x320890

typedef unsigned short wchar;

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memmove(void *, const void *, unsigned int);
	unsigned int __cdecl wcslen(const wchar *);
	int __stdcall lstrlenW(const wchar *);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, wchar *, int);
}

#define CP_UTF8 65001
#define E_FAIL                0x80004005
#define E_OUTOFMEMORY         0x8007000e
#define ONLINE_DONE           0x1500f0     // the task is finished
#define ONLINE_NOT_STARTED    0x80150005   // the library is not started
#define ONLINE_MALFORMED      0x80150007   // an answer that does not fit the question
#define ONLINE_BAD_REPLY      0x8015000a   // an answer that is cut off or of no known form
#define STATS_FILE_WANTED     0x159203     // the statistics are written, a file has to follow

#define COLUMN_ID_NAME 0xfffd              // the name of the player, up to 32 characters
#define COLUMN_ID_TEXT 0xfffb              // up to 0x300 bytes of text

// the type of a column, here and in the messages about columns
enum { COLUMN_EMPTY, COLUMN_DWORD, COLUMN_QWORD, COLUMN_DOUBLE, COLUMN_TEXT, COLUMN_TYPE_COUNT };

// the tag in front of a value in the stream of changes; the types of s_value have the same numbers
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

#define STATS_SERVICE 7                    // number of the statistics servers
#define STATS_COMMIT_METHOD 7              // their method for a file that is in place
#define REQUEST_TIMEOUT 30000              // ms
// kinds of the statistics task, see data_465514
#define STATS_WRITE 0
#define STATS_READ  1
#define STATS_POST  4                      // the only kind that may wait for another task; nothing here starts one

// tags of the memory
#define MEMORY_BODY       0x30
#define MEMORY_REPLY      0x31
#define MEMORY_STATS_TASK 0x802f

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_stats_task;
struct s_commit_task;

struct s_column                   // 0x10 bytes: a value and its column
{
	word id;                      // see COLUMN_ID_NAME
	long type;                    // 0x4: COLUMN_..
	union
	{
		dword value;              // 0x8
		qword value64;
		wchar *text;
	};
};

struct s_row                      // 0x18 bytes: what is asked or written for one player on one board
{
	qword id;                     // 0x0: the player
	dword unknown_8;
	dword board;                  // 0xc
	dword count;                  // 0x10
	s_column *columns;            // 0x14
};

struct s_value                    // 0x18 bytes: a parameter of a transaction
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

struct s_change                   // 0x88 bytes: one step of a transaction. The kinds say no more than their contents do.
{
	word kind;                    // 0x0
	dword unknown_4;
	union
	{
		struct                    // any other kind: a list of parameters
		{
			dword count;          // 0x8
			s_value *values;      // 0xc
		} list;
		struct                    // CHANGE_USER, CHANGE_USER_2: columns of a player
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			dword field_18;       // 0x18: goes out as a word
			dword count;          // 0x1c
			s_column *columns;    // 0x20
		} user;
		struct                    // CHANGE_TEAM, CHANGE_TEAM_2: columns of a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			dword field_3c;       // 0x3c: goes out as a word
			dword count;          // 0x40
			s_column *columns;    // 0x44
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
			s_column column;      // 0x20
		} user_test;
		struct                    // CHANGE_TEAM_TEST: the same for a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			byte field_3c;        // 0x3c
			s_column column;      // 0x40
		} team_test;
	};
};

// the message: a head, then the values with their tags
struct s_change_head { word kind; word count; };           // count: values that follow

#pragma pack(push, 1)
struct s_changes { dword title_id; word count; byte data[1]; };
struct s_packed_row { qword id; dword board; };
struct s_packed_column { word id; byte type; };
struct s_packed_request { dword title_id; qword id; dword board; dword count; };
#pragma pack(pop)

struct s_request { byte unknown_00[0x150]; };

typedef HRESULT (c_client::*stats_callback)(s_stats_task *);
typedef HRESULT (c_client::*commit_callback)(s_commit_task *);

struct s_file_report              // what the server is told when the file is in place; see s_commit_task of 3acd01.cpp
{
	byte unknown_00[0xc];         // title and sizes
	word name_length;             // 0xc
	word count;                   // 0xe: references behind the name, 12 bytes each
	byte name[0x3f0];             // 0x10
};

struct s_stats_task               // 0x758 bytes
{
	stats_callback run;           // 0x0
	void (c_client::*cleanup)(s_stats_task *);// 0x4
	void *event;                  // 0x8
	dword unknown_c;
	s_request request;            // 0x10
	long request_open;            // 0x160
	dword kind;                   // 0x164: STATS_..
	byte *body;                   // 0x168
	byte *reply;                  // 0x16c
	dword body_size;              // 0x170
	dword reply_size;             // 0x174
	long start;                   // 0x178: the request is still to be sent
	union
	{
		void *before;             // 0x17c: STATS_POST waits for this task
		dword row_count;          // STATS_READ
	};
	dword unknown_180;
	HRESULT result;               // 0x184: STATS_FILE_WANTED if a file has to follow
	byte unknown_188[0x18];
	s_file_report report;         // 0x1a0: part of the task that reports the file
	byte file_name[0x1b8];        // 0x5a0: an s_file_name (3acd01.cpp): the name for the file that has to follow
};

struct s_commit_task              // tells the statistics server that the file is in place
{
	commit_callback run;          // 0x0
	void (c_client::*cleanup)(s_commit_task *);// 0x4
	void *event;                  // 0x8
	long state;                   // 0xc
	s_request *request;           // 0x10
	dword body_size;              // 0x14
	byte body[4];                 // 0x18: what is sent, from the title id on
	dword packed_size;            // 0x1c
	dword disk_size;              // 0x20
};

struct s_sent_files               // the task that has sent the files, from its 0x1c0 on (s_files_task in 3ab6a6.cpp); it holds the other
{
	byte unknown_00[0x18];
	dword packed_size;            // 0x18
	dword unknown_1c;
	dword disk_size;              // 0x20
	byte unknown_24[0x21d98 - 0x24];
	s_commit_task task;           // 0x21d98
};

struct s_service { long service; const char *path; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4

	HRESULT function_3ba7b3(s_stats_task *task, void **file, void **references, dword *count);
	HRESULT function_3ba817(s_stats_task *task, dword count, s_row *rows, dword texts_size, byte *texts);
	void function_3baaa7(const xuid_t *users, qword *ids);
	HRESULT function_3bab61(dword caller, dword count, s_change *changes, dword index, dword *size, dword *group);
	HRESULT function_3bad83(dword caller, dword count, s_change *changes, dword *size, dword *group);
	void function_3badc9(dword title_id, dword count, s_change *changes, s_changes *out, dword size);
	HRESULT function_3bb26c(s_stats_task *task);
	void function_3bb374(s_stats_task *task);
	HRESULT function_3bb3f8(s_commit_task *task);
	void function_3bb495(s_commit_task *task);
	HRESULT function_3bb4af(dword kind, dword body_size, dword reply_size, void *event, s_stats_task **out);
	HRESULT function_3bb567(dword count, s_row *rows, void *event, s_stats_task **out);
	HRESULT function_3bb741(dword count, s_row *rows, void *event, s_stats_task **out);

	long function_3a389d(qword id);
	HRESULT function_3ad01c(s_stats_task *task, byte *data, dword size);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b9d63(s_request *request, byte **data, dword *size, qword *done, qword *total, dword *status, qword *time);
	HRESULT function_3ba40f(dword service, long method, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, void *options, void *before);
	HRESULT function_3ba54a(dword service, long method, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long pool, s_request **out);
	void function_3c1f83(s_request *request);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
extern const dword data_56b640[5];           // sizes of the types of columns; of a text the most
extern const s_service data_56b658[8];       // the pages of the statistics servers
extern const dword data_465514[6];           // which page a kind of task uses

byte *__stdcall function_3ba6a3(word *length, byte *out, const wchar *text)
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

dword __stdcall function_3ba6ff(const s_column *column)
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

void __stdcall function_3ba726(byte **cursor, byte type, const void *data, dword size)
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

void __stdcall function_3ba75c(byte **cursor, const s_column *column, dword)
{
	function_3ba726(cursor, VALUE_WORD, &column->id, 2);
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
		function_3ba726(cursor, VALUE_DWORD, &column->value, 4);
		break;
	case COLUMN_QWORD:
		function_3ba726(cursor, VALUE_QWORD, &column->value, 8);
		break;
	case COLUMN_DOUBLE:
		function_3ba726(cursor, VALUE_DOUBLE, &column->value, 8);
		break;
	}
}

HRESULT c_client::function_3ba7b3(s_stats_task *task, void **file, void **references, dword *count)
{
	void *name = 0;
	dword reference_count = 0;
	void *users = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (task->result == STATS_FILE_WANTED)
	{
		s_file_report *report = &task->report;
		reference_count = report->count;
		name = task->file_name;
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

__forceinline s_column *find_column(s_row *row, word id)
{
	for (dword i = 0; i < row->count; i++)
		if (row->columns[i].id == id)
			return &row->columns[i];
	return 0;
}

HRESULT c_client::function_3ba817(s_stats_task *task, dword count, s_row *rows, dword texts_size, byte *texts)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword at = 0;
	byte *data = 0;
	dword texts_used = 0;
	dword size, status;
	qword done, total;
	result = function_3b9d63(&task->request, &data, &size, &done, &total, &status, 0);
	if (FAILED(result))
		goto done;
	result = 0;
	size = (dword)done;
	dword i;
	for (i = 0; i < count; i++)
	{
		if (size - at < sizeof(s_packed_row))
		{
			result = ONLINE_BAD_REPLY;
			goto done;
		}
		s_packed_row *row = (s_packed_row *)(data + at);
		at += sizeof(s_packed_row);
		if (rows[i].id != row->id || rows[i].board != row->board)
		{
			result = ONLINE_MALFORMED;
			goto done;
		}
		for (dword j = 0; j < rows[i].count; j++)
		{
			if (size - at < sizeof(s_packed_column))
			{
				result = ONLINE_BAD_REPLY;
				goto done;
			}
			s_packed_column *packed = (s_packed_column *)(data + at);
			at += sizeof(s_packed_column);
			s_column *column = 0;
			for (dword k = 0; k < rows[i].count; k++)
				if (rows[i].columns[k].id == packed->id)
				{
					column = &rows[i].columns[k];
					break;
				}
			if (column == 0)
			{
				result = ONLINE_MALFORMED;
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
				if (size - at < data_56b640[packed->type])
				{
					result = ONLINE_BAD_REPLY;
					goto done;
				}
				memcpy(&column->value, data + at, data_56b640[packed->type]);
				at += data_56b640[packed->type];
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
					result = ONLINE_MALFORMED;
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

void c_client::function_3baaa7(const xuid_t *users, qword *ids)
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
