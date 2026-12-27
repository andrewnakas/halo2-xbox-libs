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

// The size of several columns in the stream of changes.
// @retail 0x3bab3a
dword c_client::stats_columns_size(dword count, const s_stats_column *columns, const s_stats_change *)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
		size += online_stats_column_size(&columns[i]);
	return size;
}

// the top byte 0xfe: not a user; what these numbers stand for is not visible here, and the caller drops the answer
__forceinline bool is_group(qword id)
{
	return (id & 0xff00000000000000) == 0xfe00000000000000;
}
#define IS_GROUP(x) is_group(*(qword *)&(x))

// Adds the size of one change in the stream. Also notes whether one of its ids has the top byte 0xfe; of a team only the first
// member is looked at.
// @retail 0x3bab61
HRESULT c_client::stats_add_change_size(dword caller, dword count, s_stats_change *changes, dword index, dword *size, dword *group)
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
		*size += stats_columns_size(changes[index].user.count, changes[index].user.columns, &changes[index]) + 0x11;
		break;
	case CHANGE_TEAM:
	case CHANGE_TEAM_2:
		if (IS_GROUP(changes[index].team.users[0]))
			*group = 1;
		*size += stats_columns_size(changes[index].team.count, changes[index].team.columns, &changes[index]) + 0x2c;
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
		*size += online_stats_column_size(&changes[index].user_test.column) + 0x10;
		break;
	case CHANGE_TEAM_TEST:
		if (IS_GROUP(changes[index].team_test.users[0]))
			*group = 1;
		*size += online_stats_column_size(&changes[index].team_test.column) + 0x2b;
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

// The size of the stream for a list of changes: 6 bytes of head, then each change.
// @retail 0x3bad83
HRESULT c_client::stats_changes_size(const char *caller, dword count, s_stats_change *changes, dword *size, dword *group)
{
	*group = 0;
	*size = 6;
	for (dword i = 0; i < count; i++)
	{
		HRESULT result = stats_add_change_size((dword)caller, count, changes, i, size, group);
		if (FAILED(result))
			return result;
	}
	return 0;
}

// These two also stand in 3ba6a3.cpp: they do not keep the address of the cursor, as 3badc9 shows.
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

__forceinline void put_word(byte **cursor, word value)
{
	online_stats_put_value(cursor, VALUE_WORD, &value, 2);
}

// Writes a list of changes as a stream: title and number, then for each change its kind, the number of its values, and the
// values with their tags. The members of a team are sorted.
// @retail 0x3badc9
void c_client::stats_put_changes(dword title_id, dword count, s_stats_change *changes, s_stats_changes *out, dword size)
{
	out->title_id = title_id;
	out->count = (word)count;
	byte *cursor = out->data;
	qword ids[4];
	for (dword i = 0; i < count; i++)
	{
		s_stats_change *change = &changes[i];
		s_stats_change_head *head = (s_stats_change_head *)cursor;
		head->kind = change->kind;
		cursor += sizeof(*head);
		switch (change->kind)
		{
		case CHANGE_USER:
		case CHANGE_USER_2:
			{
				head->count = (word)change->user.count * 2 + 3;
				online_stats_put_value(&cursor, VALUE_USER, &change->user.user, 8);
				online_stats_put_value(&cursor, VALUE_DWORD, &change->user.board, 4);
				put_word(&cursor, (word)change->user.field_18);
				for (dword j = 0; j < change->user.count; j++)
					online_stats_put_column(&cursor, &change->user.columns[j], (byte *)out - cursor + size);
			}
			break;
		case CHANGE_TEAM:
		case CHANGE_TEAM_2:
			{
				head->count = ((word)change->team.count + 3) * 2;
				stats_sort_users(change->team.users, ids);
				for (long k = 0; k < 4; k++)
					online_stats_put_value(&cursor, VALUE_USER, &ids[k], 8);
				online_stats_put_value(&cursor, VALUE_DWORD, &change->team.board, 4);
				put_word(&cursor, (word)change->team.field_3c);
				for (dword j = 0; j < change->team.count; j++)
					online_stats_put_column(&cursor, &change->team.columns[j], (byte *)out - cursor + size);
			}
			break;
		case CHANGE_USER_PAIR:
			{
				head->count = 7;
				online_stats_put_value(&cursor, VALUE_USER, &change->pair.first, 8);
				online_stats_put_value(&cursor, VALUE_USER, &change->pair.second, 8);
				online_stats_put_value(&cursor, VALUE_DWORD, &change->pair.board, 4);
				put_word(&cursor, (word)change->pair.field_24);
				online_stats_put_value(&cursor, VALUE_DOUBLE, &change->pair.values[0], 8);
				online_stats_put_value(&cursor, VALUE_DOUBLE, &change->pair.values[1], 8);
				online_stats_put_value(&cursor, VALUE_DOUBLE, &change->pair.values[2], 8);
			}
			break;
		case CHANGE_TEAM_PAIR:
			{
				long k;
				head->count = 13;
				stats_sort_users(change->teams.first, ids);
				for (k = 0; k < 4; k++)
					online_stats_put_value(&cursor, VALUE_USER, &ids[k], 8);
				stats_sort_users(change->teams.second, ids);
				for (k = 0; k < 4; k++)
					online_stats_put_value(&cursor, VALUE_USER, &ids[k], 8);
				online_stats_put_value(&cursor, VALUE_DWORD, &change->teams.board, 4);
				put_word(&cursor, (word)change->teams.field_6c);
				online_stats_put_value(&cursor, VALUE_DOUBLE, &change->teams.values[0], 8);
				online_stats_put_value(&cursor, VALUE_DOUBLE, &change->teams.values[1], 8);
				online_stats_put_value(&cursor, VALUE_DOUBLE, &change->teams.values[2], 8);
			}
			break;
		case CHANGE_USER_TEST:
			head->count = 5;
			online_stats_put_value(&cursor, VALUE_USER, &change->user_test.user, 8);
			online_stats_put_value(&cursor, VALUE_DWORD, &change->user_test.board, 4);
			online_stats_put_value(&cursor, VALUE_BYTE, &change->user_test.field_18, 1);
			online_stats_put_column(&cursor, &change->user_test.column, (byte *)out - cursor + size);
			break;
		case CHANGE_TEAM_TEST:
			{
				head->count = 8;
				stats_sort_users(change->team_test.users, ids);
				for (long k = 0; k < 4; k++)
					online_stats_put_value(&cursor, VALUE_USER, &ids[k], 8);
				online_stats_put_value(&cursor, VALUE_DWORD, &change->team_test.board, 4);
				online_stats_put_value(&cursor, VALUE_BYTE, &change->team_test.field_3c, 1);
				online_stats_put_column(&cursor, &change->team_test.column, (byte *)out - cursor + size);
			}
			break;
		default:
			head->count = (word)change->list.count;
			for (dword j = 0; j < change->list.count; j++)
			{
				s_stats_value *value = &change->list.values[j];
				switch (value->type)
				{
				case VALUE_EMPTY:
					*cursor++ = VALUE_EMPTY;
					break;
				case VALUE_BYTE:
					online_stats_put_value(&cursor, VALUE_BYTE, &value->value, 1);
					break;
				case VALUE_WORD:
					online_stats_put_value(&cursor, VALUE_WORD, &value->value, 2);
					break;
				case VALUE_DWORD:
					online_stats_put_value(&cursor, VALUE_DWORD, &value->value, 4);
					break;
				case VALUE_QWORD:
					online_stats_put_value(&cursor, VALUE_QWORD, &value->value, 8);
					break;
				case VALUE_DOUBLE:
					online_stats_put_value(&cursor, VALUE_DOUBLE, &value->value, 8);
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
					online_stats_put_value(&cursor, VALUE_USER, &value->value, 8);
					break;
				}
			}
			break;
		}
	}
}

// Step of a statistics task: sends the request the first time, then waits for the answer. If the server wants a file, the task
// that reports the file is prepared.
// @retail 0x3bb26c
HRESULT c_client::stats_step(s_stats_task *task)
{
	byte *data = 0;
	HRESULT result;
	if (task->start != 0)
	{
		dword index = g_online_stats_page_indices[task->kind];
		result = web_request_init(g_online_stats_pages[index].service, index, g_online_stats_pages[index].path, task->reply, task->reply_size, 0, 0, task->body, task->body_size, REQUEST_TIMEOUT, task->event, &task->request, 0, (s_task *)(task->kind == STATS_POST ? task->before : 0));
		task->start = 0;
		if (SUCCEEDED(result))
			task->request_open = 1;
		return result;
	}
	if (task->request_open == 0)
		return ONLINE_DONE;
	result = task_continue(&task->request);
	if (result != 0)
	{
		task->result = result;
		if (SUCCEEDED(result))
		{
			dword size, status;
			qword done, total;
			result = web_request_get_results(&task->request, &data, &size, &done, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data != 0 && status == 200)
				{
					if (result == STATS_FILE_WANTED)
						result = stats_prepare_file(task, data, size);
				}
				else
					result = ONLINE_BAD_REPLY;
			}
		}
	}
	return result;
}

// Ends a statistics task and frees its memory, with the task it was to wait for.
// @retail 0x3bb374
void c_client::stats_close(s_stats_task *task)
{
	if (task->request_open != 0)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	if (task->kind == STATS_POST && task->before != 0)
	{
		task_close(task->before);
		task->before = 0;
	}
	if (task->body != 0)
	{
		memory_free(task->body, MEMORY_BODY);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		memory_free(task->reply, MEMORY_REPLY);
		task->reply = 0;
	}
	memory_free(task, MEMORY_STATS_TASK);
}

// Runs after a file of the statistics is sent: tells the statistics server the sizes of the file and waits for the answer.
// @retail 0x3bb3f8
HRESULT c_client::stats_commit_step(s_commit_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		{
			s_sent_files *files = (s_sent_files *)((byte *)task - 0x21d98);
			task->report.packed_size = files->packed_size;
			task->report.disk_size = files->disk_size;
			dword reply_size = task->size + 0x100;
			result = web_request_send(SERVICE_STATS, STATS_COMMIT_METHOD, "/xstats/xstatscommitatt.ashx", 0, &reply_size, 0, 0, (const byte *)&task->report, task->size, REQUEST_TIMEOUT, task->event, 1, &task->request);
			if (SUCCEEDED(result))
				task->state = 1;
		}
		break;
	case 1:
		result = task_continue(task->request);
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

// Ends the request that reports a file.
// @retail 0x3bb495
void c_client::stats_commit_close(s_commit_task *task)
{
	if (task->request != 0)
	{
		task_close(task->request);
		task->request = 0;
	}
}

// Makes a statistics task with memory for the request and the answer. The request is sent with its first step.
// @retail 0x3bb4af
HRESULT c_client::stats_create_task(dword kind, dword body_size, dword reply_size, void *event, s_stats_task **out)
{
	HRESULT result = 0;
	s_stats_task *task = (s_stats_task *)memory_allocate_cleared(sizeof(s_stats_task), MEMORY_STATS_TASK);
	if (task == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->kind = kind;
	task_init(task);
	task->run = &c_client::stats_step;
	task->cleanup = &c_client::stats_close;
	task->event = event;
	task->body = (byte *)memory_allocate_cleared(body_size, MEMORY_BODY);
	if (task->body == 0)
	{
		result = E_OUTOFMEMORY;
		goto done;
	}
	task->reply = (byte *)memory_allocate_cleared(reply_size, MEMORY_REPLY);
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
		stats_close(task);
	return result;
}

// Starts to write columns: packs title, player, board and columns of each row into the request.
// @retail 0x3bb567
HRESULT c_client::stats_write_start(dword count, s_stats_row *rows, void *event, s_stats_task **out)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	s_stats_task *task = 0;
	dword i, j;
	s_stats_row *row;
	for (dword k = 0; k < count; k++)
	{
		size += sizeof(s_stats_packed_request);
		for (dword l = 0; l < rows[k].count; l++)
			size += g_online_stats_type_sizes[rows[k].columns[l].type] + 3;
	}
	result = stats_create_task(STATS_WRITE, size, 0x388, event, &task);
	if (FAILED(result))
		goto done;
	dword at = 0;
	row = rows;
	for (i = 0; i < count; i++, row++)
	{
		s_stats_packed_request *request = (s_stats_packed_request *)(task->body + at);
		request->title_id = title_id;
		request->id = row->id;
		logon_has_user(request->id);        // the answer is not used
		request->board = row->board;
		request->count = row->count;
		at += sizeof(s_stats_packed_request);
		for (j = 0; j < row->count; j++)
		{
			s_stats_packed_column *packed = (s_stats_packed_column *)(task->body + at);
			packed->id = row->columns[j].id;
			packed->type = (byte)row->columns[j].type;
			at += sizeof(s_stats_packed_column);
			s_stats_column *column = &row->columns[j];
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
				memcpy(task->body + at, &column->value, g_online_stats_type_sizes[column->type]);
				at += g_online_stats_type_sizes[column->type];
			}
		}
	}
	task->reply_size = 0x388;
	task->body_size = at;
	*out = task;
	task = 0;
done:
	if (task != 0)
		task_close(task);
	return result;
}

// Starts to read columns: packs what is asked for, and works out how large the answer can become.
// @retail 0x3bb741
HRESULT c_client::stats_read_start(dword count, s_stats_row *rows, void *event, s_stats_task **out)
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
		reply_size += sizeof(s_stats_packed_row);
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
	result = stats_create_task(STATS_READ, size, reply_size, event, &task);
	if (FAILED(result))
		goto done;
	task->row_count = count;
	dword at = 0;
	for (i = 0; i < count; i++)
	{
		s_stats_packed_request *request = (s_stats_packed_request *)(task->body + at);
		request->title_id = title_id;
		request->id = rows[i].id;
		request->board = rows[i].board;
		request->count = rows[i].count;
		at += sizeof(s_stats_packed_request);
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
		task_close(task);
	return result;
}
