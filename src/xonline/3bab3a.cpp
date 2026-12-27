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
	dword function_3bab3a(dword count, const s_column *columns, const s_change *);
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

dword __stdcall function_3ba6ff(const s_column *column);
void __stdcall function_3ba726(byte **cursor, byte type, const void *data, dword size);
void __stdcall function_3ba75c(byte **cursor, const s_column *column, dword room);

dword c_client::function_3bab3a(dword count, const s_column *columns, const s_change *)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
		size += function_3ba6ff(&columns[i]);
	return size;
}

// the top byte 0xfe: not a user; what these numbers stand for is not visible here, and the caller drops the answer
__forceinline bool is_group(qword id)
{
	return (id & 0xff00000000000000) == 0xfe00000000000000;
}
#define IS_GROUP(x) is_group(*(qword *)&(x))

HRESULT c_client::function_3bab61(dword caller, dword count, s_change *changes, dword index, dword *size, dword *group)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*size += 4;
	switch (changes[index].kind)
	{
	case CHANGE_USER:
	case CHANGE_USER_2:
		if (IS_GROUP(changes[index].user.user))
			*group = 1;
		*size += function_3bab3a(changes[index].user.count, changes[index].user.columns, &changes[index]) + 0x11;
		break;
	case CHANGE_TEAM:
	case CHANGE_TEAM_2:
		if (IS_GROUP(changes[index].team.users[0]))
			*group = 1;
		*size += function_3bab3a(changes[index].team.count, changes[index].team.columns, &changes[index]) + 0x2c;
		break;
	case CHANGE_USER_PAIR:
		if (IS_GROUP(changes[index].pair.first))
			*group = 1;
		*size += 0x35;
		break;
	case CHANGE_TEAM_PAIR:
		if (IS_GROUP(changes[index].teams.first[0]))
			*group = 1;
		*size += 0x6b;
		break;
	case CHANGE_USER_TEST:
		if (IS_GROUP(changes[index].user_test.user))
			*group = 1;
		*size += function_3ba6ff(&changes[index].user_test.column) + 0x10;
		break;
	case CHANGE_TEAM_TEST:
		if (IS_GROUP(changes[index].team_test.users[0]))
			*group = 1;
		*size += function_3ba6ff(&changes[index].team_test.column) + 0x2b;
		break;
	default:
		for (dword i = 0; i < changes[index].list.count; i++)
		{
			*size += 1;
			switch (changes[index].list.values[i].type)
			{
			case VALUE_BYTE:
				*size += 1;
				break;
			case VALUE_WORD:
				*size += 2;
				break;
			case VALUE_DWORD:
				*size += 4;
				break;
			case VALUE_QWORD:
				*size += 8;
				break;
			case VALUE_DOUBLE:
				*size += 8;
				break;
			case VALUE_TEXT:
				{
					int length = wcslen(changes[index].list.values[i].text);
					length = WideCharToMultiByte(CP_UTF8, 0, changes[index].list.values[i].text, length, 0, 0, 0, 0);
					*size += length + 2;
				}
				break;
			case VALUE_USER:
				{
					*size += 8;
					qword id = changes[index].list.values[i].value64;
					if (IS_GROUP(id))
						*group = 1;
				}
				break;
			}
		}
		break;
	}
	return 0;
}

HRESULT c_client::function_3bad83(dword caller, dword count, s_change *changes, dword *size, dword *group)
{
	*group = 0;
	*size = 6;
	for (dword i = 0; i < count; i++)
	{
		HRESULT result = function_3bab61(caller, count, changes, i, size, group);
		if (FAILED(result))
			return result;
	}
	return 0;
}

// These two also stand in 3ba6a3.cpp: they do not keep the address of the cursor, as 3badc9 shows.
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

__forceinline void put_word(byte **cursor, word value)
{
	function_3ba726(cursor, VALUE_WORD, &value, 2);
}

void c_client::function_3badc9(dword title_id, dword count, s_change *changes, s_changes *out, dword size)
{
	out->title_id = title_id;
	out->count = (word)count;
	byte *cursor = out->data;
	qword ids[4];
	for (dword i = 0; i < count; i++)
	{
		s_change *change = &changes[i];
		s_change_head *head = (s_change_head *)cursor;
		head->kind = change->kind;
		cursor += sizeof(*head);
		switch (change->kind)
		{
		case CHANGE_USER:
		case CHANGE_USER_2:
			{
				head->count = (word)change->user.count * 2 + 3;
				function_3ba726(&cursor, VALUE_USER, &change->user.user, 8);
				function_3ba726(&cursor, VALUE_DWORD, &change->user.board, 4);
				put_word(&cursor, (word)change->user.field_18);
				for (dword j = 0; j < change->user.count; j++)
					function_3ba75c(&cursor, &change->user.columns[j], (byte *)out - cursor + size);
			}
			break;
		case CHANGE_TEAM:
		case CHANGE_TEAM_2:
			{
				head->count = ((word)change->team.count + 3) * 2;
				function_3baaa7(change->team.users, ids);
				for (long k = 0; k < 4; k++)
					function_3ba726(&cursor, VALUE_USER, &ids[k], 8);
				function_3ba726(&cursor, VALUE_DWORD, &change->team.board, 4);
				put_word(&cursor, (word)change->team.field_3c);
				for (dword j = 0; j < change->team.count; j++)
					function_3ba75c(&cursor, &change->team.columns[j], (byte *)out - cursor + size);
			}
			break;
		case CHANGE_USER_PAIR:
			{
				head->count = 7;
				function_3ba726(&cursor, VALUE_USER, &change->pair.first, 8);
				function_3ba726(&cursor, VALUE_USER, &change->pair.second, 8);
				function_3ba726(&cursor, VALUE_DWORD, &change->pair.board, 4);
				put_word(&cursor, (word)change->pair.field_24);
				function_3ba726(&cursor, VALUE_DOUBLE, &change->pair.values[0], 8);
				function_3ba726(&cursor, VALUE_DOUBLE, &change->pair.values[1], 8);
				function_3ba726(&cursor, VALUE_DOUBLE, &change->pair.values[2], 8);
			}
			break;
		case CHANGE_TEAM_PAIR:
			{
				long k;
				head->count = 13;
				function_3baaa7(change->teams.first, ids);
				for (k = 0; k < 4; k++)
					function_3ba726(&cursor, VALUE_USER, &ids[k], 8);
				function_3baaa7(change->teams.second, ids);
				for (k = 0; k < 4; k++)
					function_3ba726(&cursor, VALUE_USER, &ids[k], 8);
				function_3ba726(&cursor, VALUE_DWORD, &change->teams.board, 4);
				put_word(&cursor, (word)change->teams.field_6c);
				function_3ba726(&cursor, VALUE_DOUBLE, &change->teams.values[0], 8);
				function_3ba726(&cursor, VALUE_DOUBLE, &change->teams.values[1], 8);
				function_3ba726(&cursor, VALUE_DOUBLE, &change->teams.values[2], 8);
			}
			break;
		case CHANGE_USER_TEST:
			head->count = 5;
			function_3ba726(&cursor, VALUE_USER, &change->user_test.user, 8);
			function_3ba726(&cursor, VALUE_DWORD, &change->user_test.board, 4);
			function_3ba726(&cursor, VALUE_BYTE, &change->user_test.field_18, 1);
			function_3ba75c(&cursor, &change->user_test.column, (byte *)out - cursor + size);
			break;
		case CHANGE_TEAM_TEST:
			{
				head->count = 8;
				function_3baaa7(change->team_test.users, ids);
				for (long k = 0; k < 4; k++)
					function_3ba726(&cursor, VALUE_USER, &ids[k], 8);
				function_3ba726(&cursor, VALUE_DWORD, &change->team_test.board, 4);
				function_3ba726(&cursor, VALUE_BYTE, &change->team_test.field_3c, 1);
				function_3ba75c(&cursor, &change->team_test.column, (byte *)out - cursor + size);
			}
			break;
		default:
			head->count = (word)change->list.count;
			for (dword j = 0; j < change->list.count; j++)
			{
				s_value *value = &change->list.values[j];
				switch (value->type)
				{
				case VALUE_EMPTY:
					*cursor++ = VALUE_EMPTY;
					break;
				case VALUE_BYTE:
					function_3ba726(&cursor, VALUE_BYTE, &value->value, 1);
					break;
				case VALUE_WORD:
					function_3ba726(&cursor, VALUE_WORD, &value->value, 2);
					break;
				case VALUE_DWORD:
					function_3ba726(&cursor, VALUE_DWORD, &value->value, 4);
					break;
				case VALUE_QWORD:
					function_3ba726(&cursor, VALUE_QWORD, &value->value, 8);
					break;
				case VALUE_DOUBLE:
					function_3ba726(&cursor, VALUE_DOUBLE, &value->value, 8);
					break;
				case VALUE_TEXT:
					{
						*cursor++ = VALUE_TEXT;
						int length = wcslen(value->text);
						length = WideCharToMultiByte(CP_UTF8, 0, value->text, length, (char *)cursor + 2, (byte *)out - cursor + size, 0, 0);
						byte *to = cursor;
						*(word *)to = (word)length;
						cursor = to + length + 2;
					}
					break;
				case VALUE_USER:
					function_3ba726(&cursor, VALUE_USER, &value->value, 8);
					break;
				}
			}
			break;
		}
	}
}

HRESULT c_client::function_3bb26c(s_stats_task *task)
{
	byte *data = 0;
	HRESULT result;
	if (task->start != 0)
	{
		dword index = data_465514[task->kind];
		result = function_3ba40f(data_56b658[index].service, index, data_56b658[index].path, task->reply, task->reply_size, 0, 0, task->body, task->body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, task->kind == STATS_POST ? task->before : 0);
		task->start = 0;
		if (SUCCEEDED(result))
			task->request_open = 1;
		return result;
	}
	if (task->request_open == 0)
		return ONLINE_DONE;
	result = function_3b065b(&task->request);
	if (result != 0)
	{
		task->result = result;
		if (SUCCEEDED(result))
		{
			dword size, status;
			qword done, total;
			result = function_3b9d63(&task->request, &data, &size, &done, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200)
				{
					if (result == STATS_FILE_WANTED)
						result = function_3ad01c(task, data, size);
				}
				else
					result = ONLINE_BAD_REPLY;
			}
		}
	}
	return result;
}

void c_client::function_3bb374(s_stats_task *task)
{
	if (task->request_open != 0)
	{
		function_3c1f83(&task->request);
		task->request_open = 0;
	}
	if (task->kind == STATS_POST && task->before != 0)
	{
		function_3b0670(task->before);
		task->before = 0;
	}
	if (task->body != 0)
	{
		function_3c20d2(task->body, MEMORY_BODY);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		function_3c20d2(task->reply, MEMORY_REPLY);
		task->reply = 0;
	}
	function_3c20d2(task, MEMORY_STATS_TASK);
}

HRESULT c_client::function_3bb3f8(s_commit_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		{
			s_sent_files *files = (s_sent_files *)((byte *)task - 0x21d98);
			task->packed_size = files->packed_size;
			task->disk_size = files->disk_size;
			dword reply_size = task->body_size + 0x100;
			result = function_3ba54a(STATS_SERVICE, STATS_COMMIT_METHOD, "/xstats/xstatscommitatt.ashx", 0, &reply_size, 0, 0, task->body, task->body_size, REQUEST_TIMEOUT, task->event, 1, &task->request);
			if (SUCCEEDED(result))
				task->state = 1;
		}
		break;
	case 1:
		result = function_3b065b(task->request);
		if (result != 0 && SUCCEEDED(result))
		{
			task->state = 2;
			result = 0;
		}
		break;
	case 2:                          // told; one step more to say so
		task->state = 3;
		result = ONLINE_DONE;
		break;
	case 3:
		result = E_FAIL;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

void c_client::function_3bb495(s_commit_task *task)
{
	if (task->request != 0)
	{
		function_3b0670(task->request);
		task->request = 0;
	}
}

HRESULT c_client::function_3bb4af(dword kind, dword body_size, dword reply_size, void *event, s_stats_task **out)
{
	HRESULT result = 0;
	s_stats_task *task = (s_stats_task *)function_3c20a0(sizeof(s_stats_task), MEMORY_STATS_TASK);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->kind = kind;
	function_3b064a(task);
	task->run = &c_client::function_3bb26c;
	task->cleanup = &c_client::function_3bb374;
	task->event = event;
	task->body = (byte *)function_3c20a0(body_size, MEMORY_BODY);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->reply = (byte *)function_3c20a0(reply_size, MEMORY_REPLY);
	if (task->reply == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->start = 1;
	if (event != 0)
		function_2d61cb(event);
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3bb374(task);
	return result;
}

HRESULT c_client::function_3bb567(dword count, s_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	s_stats_task *task = 0;
	dword i, j;
	s_row *row;
	for (dword k = 0; k < count; k++)
	{
		size += sizeof(s_packed_request);
		for (dword l = 0; l < rows[k].count; l++)
			size += data_56b640[rows[k].columns[l].type] + 3;
	}
	result = function_3bb4af(STATS_WRITE, size, 0x388, event, &task);
	if (FAILED(result))
		goto done;
	dword at = 0;
	row = rows;
	for (i = 0; i < count; i++, row++)
	{
		s_packed_request *request = (s_packed_request *)(task->body + at);
		request->title_id = title_id;
		request->id = row->id;
		function_3a389d(request->id);        // the answer is not used
		request->board = row->board;
		request->count = row->count;
		at += sizeof(s_packed_request);
		for (j = 0; j < row->count; j++)
		{
			s_packed_column *packed = (s_packed_column *)(task->body + at);
			packed->id = row->columns[j].id;
			packed->type = (byte)row->columns[j].type;
			at += sizeof(s_packed_column);
			s_column *column = &row->columns[j];
			if (column->id == COLUMN_ID_NAME)
			{
				if (column->type == COLUMN_TEXT)
				{
					dword length = wcslen(column->text) * 2;
					task->body[at++] = (byte)length;
					memcpy(task->body + at, column->text, length);
					at += length;
				}
			}
			else
			{
				// right for numbers only: of a text it would send the pointer and what is behind it
				memcpy(task->body + at, &column->value, data_56b640[column->type]);
				at += data_56b640[column->type];
			}
		}
	}
	task->reply_size = 0x388;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3b0670(task);
	return result;
}

HRESULT c_client::function_3bb741(dword count, s_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_stats_task *task = 0;
	dword columns = 0;
	dword i, j;
	for (i = 0; i < count; i++)
		columns += rows[i].count;
	dword size = (columns + count * 10) * 2;
	dword reply_size = 0x100;
	for (i = 0; i < count; i++)
	{
		reply_size += sizeof(s_packed_row);
		for (j = 0; j < rows[i].count; j++)
		{
			word id = rows[i].columns[j].id;
			if (id == COLUMN_ID_NAME)
				reply_size += 0x44;       // head, length, 32 wide characters
			else if (id == COLUMN_ID_TEXT)
				reply_size += 0x305;      // head, length as a word, text
			else
				reply_size += 11;         // head, 8 bytes at most
		}
	}
	result = function_3bb4af(STATS_READ, size, reply_size, event, &task);
	if (FAILED(result))
		goto done;
	task->row_count = count;
	dword at = 0;
	for (i = 0; i < count; i++)
	{
		s_packed_request *request = (s_packed_request *)(task->body + at);
		request->title_id = title_id;
		request->id = rows[i].id;
		request->board = rows[i].board;
		request->count = rows[i].count;
		at += sizeof(s_packed_request);
		for (j = 0; j < rows[i].count; j++)
		{
			*(word *)(task->body + at) = rows[i].columns[j].id;
			at += 2;
		}
	}
	task->reply_size = reply_size;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)
		function_3b0670(task);
	return result;
}
