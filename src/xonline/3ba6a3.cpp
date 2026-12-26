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

#pragma pack(push, 4)
struct __single_inheritance c_client;
struct s_stats_task;
struct s_commit_task;

struct s_column                   // 0x10 bytes: a value and its column
{
	word id;                      // 0xfffd: the name of the player
	long type;                    // 0x4
	union
	{
		dword value;              // 0x8
		qword value64;
		wchar *text;
	};
};

struct s_row                      // 0x18 bytes: what is asked for one player on one board
{
	qword id;                     // 0x0
	dword unknown_8;
	dword board;                  // 0xc
	dword count;                  // 0x10
	s_column *columns;            // 0x14
};

struct s_value                    // 0x18 bytes: a parameter of a transaction
{
	long type;                    // 0x0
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

struct s_change                   // 0x88 bytes: one step of a transaction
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
		struct                    // 0x8001, 0x8003: columns of a player
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			dword order;          // 0x18
			dword count;          // 0x1c
			s_column *columns;    // 0x20
		} user;
		struct                    // 0x8002, 0x8004: columns of a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			dword order;          // 0x3c
			dword count;          // 0x40
			s_column *columns;    // 0x44
		} team;
		struct                    // 0x8005: result of a match of two players
		{
			xuid_t first;         // 0x8
			xuid_t second;        // 0x14
			dword board;          // 0x20
			dword order;          // 0x24
			double values[3];     // 0x28
		} pair;
		struct                    // 0x8006: result of a match of two teams
		{
			xuid_t first[4];      // 0x8
			xuid_t second[4];     // 0x38
			dword board;          // 0x68
			dword order;          // 0x6c
			double values[3];     // 0x70
		} teams;
		struct                    // 0x8007: a condition on a column of a player
		{
			xuid_t user;          // 0x8
			dword board;          // 0x14
			byte compare;         // 0x18
			dword unknown_1c;
			s_column column;      // 0x20
		} user_test;
		struct                    // 0x8008: the same for a team
		{
			xuid_t users[4];      // 0x8
			dword board;          // 0x38
			byte compare;         // 0x3c
			s_column column;      // 0x40
		} team_test;
	};
};

struct s_change_head { word kind; word count; };

#pragma pack(push, 1)
struct s_changes { dword title_id; word count; byte data[1]; };
struct s_packed_row { qword id; dword board; };
struct s_packed_column { word id; byte type; };
struct s_packed_request { dword title_id; qword id; dword board; dword count; };
#pragma pack(pop)

struct s_request { byte unknown_00[0x150]; };

typedef HRESULT (c_client::*stats_step)(s_stats_task *);
typedef HRESULT (c_client::*commit_step)(s_commit_task *);

struct s_unit_answer { byte unknown_00[0xc]; word size; word count; byte data[0x3f0]; };

struct s_stats_task               // 0x758 bytes
{
	stats_step run;               // 0x0
	void (c_client::*cleanup)(s_stats_task *);// 0x4
	void *event;                  // 0x8
	dword unknown_c;
	s_request request;            // 0x10
	long running;                 // 0x160
	dword kind;                   // 0x164
	byte *body;                   // 0x168
	byte *reply;                  // 0x16c
	dword body_size;              // 0x170
	dword reply_size;             // 0x174
	long start;                   // 0x178
	union
	{
		void *before;             // 0x17c: kind 4 waits for this task
		dword rows;
	};
	dword unknown_180;
	HRESULT result;               // 0x184
	byte unknown_188[0x18];
	s_unit_answer answer;         // 0x1a0
	byte units[0x1b8];            // 0x5a0
};

struct s_commit_task              // the files of a transaction are in place
{
	commit_step run;              // 0x0
	void (c_client::*cleanup)(s_commit_task *);// 0x4
	void *event;                  // 0x8
	long state;                   // 0xc
	s_request *request;           // 0x10
	dword body_size;              // 0x14
	byte body[4];                 // 0x18
	dword field_1c;
	dword field_20;
};

struct s_commit                   // the task that holds it
{
	byte unknown_00[0x18];
	dword field_18;
	dword unknown_1c;
	dword field_20;
	byte unknown_24[0x21d98 - 0x24];
	s_commit_task task;           // 0x21d98
};

struct s_service { long service; const char *path; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4

	HRESULT function_3ba7b3(s_stats_task *task, void **units, void **head, dword *count);
	HRESULT function_3ba817(s_stats_task *task, dword count, s_row *rows, dword room, byte *out);
	void function_3baaa7(const xuid_t *users, qword *ids);
	HRESULT function_3bab61(dword, dword count, s_change *changes, dword index, dword *size, dword *group);
	HRESULT function_3bad83(dword, dword count, s_change *changes, dword *size, dword *group);
	void function_3badc9(dword title_id, dword count, s_change *changes, s_changes *out, dword room);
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
	HRESULT function_3ba40f(dword service, long, const char *path, byte *reply, dword reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, s_request *request, void *options, void *before);
	HRESULT function_3ba54a(dword service, long, const char *path, byte *reply, dword *reply_size, const char *headers, dword headers_size, const byte *body, dword body_size, dword timeout, void *event, long pool, s_request **out);
	void function_3c1f83(s_request *request);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
};
#pragma pack(pop)

void __stdcall function_2d61cb(void *event);
extern const dword data_56b640[5];           // sizes of the types
extern const s_service data_56b658[8];
extern const dword data_465514[6];

byte *__stdcall function_3ba6a3(word *length, byte *out, const wchar *text)
{
	int size = lstrlenW(text);
	if (*text == 0)
		size = 0;
	else
	{
		int most = size * 3;
		if (most <= 0xffff)
			most = 0xffff;
		size = WideCharToMultiByte(65001, 0, text, size, (char *)out, most, 0, 0);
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
	case 0:
		return 4;
	case 1:
		return 8;
	case 2:
		return 12;
	case 3:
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

void __stdcall function_3ba75c(byte **cursor, const s_column *column, dword room)
{
	function_3ba726(cursor, 2, &column->id, 2);
	switch (column->type)
	{
	case 0:
		{
			byte *to = *cursor;
			*to++ = 0;
			*cursor = to;
		}
		break;
	case 1:
		function_3ba726(cursor, 3, &column->value, 4);
		break;
	case 2:
		function_3ba726(cursor, 4, &column->value, 8);
		break;
	case 3:
		function_3ba726(cursor, 5, &column->value, 8);
		break;
	}
}

HRESULT c_client::function_3ba7b3(s_stats_task *task, void **units, void **head, dword *count)
{
	void *a = 0;
	dword b = 0;
	void *c = 0;
	if (this == 0)
		return 0x80150005;
	if (task->result == 0x159203)
	{
		s_unit_answer *answer = &task->answer;
		b = answer->count;
		a = task->units;
		c = answer->data + answer->size;
	}
	if (units != 0)
		*units = a;
	if (count != 0)
		*count = b;
	if (head != 0)
		*head = c;
	return task->result;
}

__forceinline s_column *find_column(s_row *row, word id)
{
	for (dword i = 0; i < row->count; i++)
		if (row->columns[i].id == id)
			return &row->columns[i];
	return 0;
}

HRESULT c_client::function_3ba817(s_stats_task *task, dword count, s_row *rows, dword room, byte *out)
{
	HRESULT result;
	if (this == 0)
		return 0x80150005;
	dword at = 0;
	byte *data = 0;
	dword used = 0;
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
			result = 0x8015000a;
			goto done;
		}
		s_packed_row *row = (s_packed_row *)(data + at);
		at += sizeof(s_packed_row);
		if (rows[i].id != row->id || rows[i].board != row->board)
		{
			result = 0x80150007;
			goto done;
		}
		for (dword j = 0; j < rows[i].count; j++)
		{
			if (size - at < sizeof(s_packed_column))
			{
				result = 0x8015000a;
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
				result = 0x80150007;
				goto done;
			}
			if (packed->type >= 5)
			{
				result = 0x8015000a;
				goto done;
			}
			column->type = packed->type;
			if (column->type != 4)
			{
				if (size - at < data_56b640[packed->type])
				{
					result = 0x8015000a;
					goto done;
				}
				memcpy(&column->value, data + at, data_56b640[packed->type]);
				at += data_56b640[packed->type];
			}
			else if (column->id == 0xfffd)
			{
				if (size - at < 1)
				{
					result = 0x8015000a;
					goto done;
				}
				dword length = data[at];
				at++;
				if (size - at < length)
				{
					result = 0x8015000a;
					goto done;
				}
				if (room - used < length + 2)
				{
					result = 0x8015000a;
					goto done;
				}
				column->text = (wchar *)(out + used);
				memcpy(out + used, data + at, length);
				*(wchar *)(out + used + length) = 0;
				used += length + 2;
				at += length;
			}
			else
			{
				if (size - at < 2)
				{
					result = 0x8015000a;
					goto done;
				}
				dword length = *(word *)(data + at);
				at += 2;
				if (size - at < length)
				{
					result = 0x8015000a;
					goto done;
				}
				int wide = MultiByteToWideChar(65001, 0, (char *)data + at, length, 0, 0);
				dword bytes = wide * 2;
				if (room - used < bytes + 2)
				{
					result = 0x80004005;
					goto done;
				}
				column->text = (wchar *)(out + used);
				if (MultiByteToWideChar(65001, 0, (char *)data + at, length, (wchar *)(out + used), wide) != wide)
				{
					result = 0x80150007;
					goto done;
				}
				*(wchar *)(out + used + bytes) = 0;
				used += length * 2 + 2;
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
