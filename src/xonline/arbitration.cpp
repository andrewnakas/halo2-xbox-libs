// Online library: arbitration of matches: registration, more time, the report, and the messages they are built of.
// @flags /O1 /Oi
#include "xonline_lib.h"

#define ARBITRATION_TIMED_OUT    0x8015b101   // no answer to the datagrams
#define REGISTER_TEAMS 0x10                   // the teams of the users are sent too
#define BODY_TEAMS 8                          // the same, in the message

// what a report has, in the flags of the message
#define REPORT_GROUP_8 0x800
#define REPORT_GROUP_C 0x400
#define REPORT_GROUP_10 0x200
#define REPORT_CHANGES 0x100
#define REPORT_DATA 0x80

#pragma pack(push, 4)
struct s_arbitration_task         // then the message, then the room for the answer
{
	HRESULT (c_client::*run)(s_arbitration_task *);
	void (c_client::*cleanup)(s_arbitration_task *);
	void *event;                  // 0x8
	long state;                   // 0xc: 0 running, 1 finished
	union { s_request request; s_datagram datagram; }; // 0x10: a web request, or the task of the datagrams
	long request_open;            // 0x160
	long datagram_open;           // 0x164
	void *teams_task;             // 0x168: asks for the teams of the users
	dword datagram_size;          // 0x16c: what is sent of the message if it has to go by datagram
	word *body_flags;             // 0x170
	word datagram_flags;          // 0x174: the flags for that case
	word unknown_176;
	byte data[4];                 // 0x178
};

struct s_round_id { qword session; qword round; };

struct s_group                    // machines and users that are reported, with a text
{
	const char *text;             // 0x0
	byte machine_count;           // 0x4
	const s_network_address *machines; // 0x8
	byte user_count;              // 0xc
	const s_user_id *users;       // 0x10
};

struct s_groups                   // what a report says besides the statistics
{
	byte machine_count;           // 0x0
	const s_network_address *machines; // 0x4
	const s_group *group_8;
	const s_group *group_c;
	const s_group *group_10;
};
#pragma pack(pop)

#pragma pack(push, 1)
struct s_arbitration_body
{
	word version;                 // 0x0
	word flags;                   // 0x2
	dword title_id;               // 0x4
	qword session;                // 0x8
	qword round;                  // 0x10
	union
	{
		word seconds;             // 0x18: as the title gave them
		byte data[2];
	};
	byte teams[1];                // 0x1a: the teams of the users
};

// the answer to a registration: a word with the number of machines, then these, each followed by its users
struct s_arbitration_machine { qword id; byte unknown_8; byte user_count; };

struct s_arbitration_user { qword id; dword flags; };
#pragma pack(pop)

extern const char *g_online_arbitration_register_path, *g_online_arbitration_extend_path, *g_online_arbitration_report_path;

long __stdcall network_get_machine_id(const s_network_address *machine, void *id);

// a 64-bit value from its halves
static __forceinline qword large(dword low, dword high)
{
	s_large value;
	value.low = low;
	value.high = high;
	return value.value;
}

// The size of a group in the message; 0 if its text is longer than 256 characters.
// @retail 0x3ad6ed
int c_client::arbitration_group_size(const s_group *group)
{
	int length;
	if (group->text != 0)
	{
		length = strlen(group->text);
		if (length > 0x100)
			return 0;
	}
	else
		length = 0;
	return length + (group->user_count + group->machine_count) * 8 + 3;
}

// The address of the server for a session: the number of the session picks one of 120 ports.
// @retail 0x3ad723
HRESULT c_client::arbitration_get_server(s_request_options *address, qword session)
{
	memset(address, 0, sizeof(*address));
	HRESULT result = service_get_info(16, (s_service_info *)&address->address);
	if (SUCCEEDED(result))
	{
		address->address.port += (word)(session % 120);
		result = 0;
	}
	return result;
}

// Closes what a task of the arbitration has open and frees it.
// @retail 0x3ad75c
void c_client::arbitration_close(s_arbitration_task *task)
{
	if (task->request_open)
	{
		web_request_shut_down(&task->request);
		task->request_open = 0;
	}
	if (task->datagram_open)
	{
		datagram_close(&task->datagram, 1);
		task->datagram_open = 0;
	}
	if (task->teams_task != 0)
	{
		task_close(task->teams_task);
		task->teams_task = 0;
	}
	memory_free(task, 0x9b);
}

// Waits for the answer to a registration and checks the list of consoles and users in it.
// @retail 0x3ad7c0
HRESULT c_client::arbitration_register_step(s_arbitration_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = task_continue(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword start, end;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data == 0 || status != 200 || size < 2)
					goto bad;
				word count = *(word *)data;
				if (count == 0 || count > 0xff)
					goto bad;
				byte *next = data + 2;
				dword left = size - 2;
				for (word i = 0; i < count; i++)
				{
					if (left < sizeof(s_arbitration_machine))
						goto bad;
					s_arbitration_machine *entry = (s_arbitration_machine *)next;
					if (entry->id == 0)
						goto bad;
					if (entry->user_count == 0 || entry->user_count > 4)
						goto bad;
					left -= sizeof(s_arbitration_machine);
					next += sizeof(s_arbitration_machine);
					if (left < entry->user_count * sizeof(s_arbitration_user))
						goto bad;
					for (byte j = 0; j < entry->user_count; j++)
					{
						if (((s_arbitration_user *)next)->id == 0)
							goto bad;
						left -= sizeof(s_arbitration_user);
						next += sizeof(s_arbitration_user);
					}
				}
				result = ONLINE_DONE;
				goto finished;
bad:
				result = ONLINE_UNEXPECTED;
			}
		}
finished:
		task->request.result = result;
		task->state = 1;
		break;
	case 1:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Waits for the answer to the request for more time.
// @retail 0x3ad8da
HRESULT c_client::arbitration_extend_step(s_arbitration_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = datagram_run(&task->datagram);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			if (result == E_CONNECTION_TIMED_OUT)
				result = ARBITRATION_TIMED_OUT;
		}
		else
		{
			byte *data;
			dword size;
			datagram_get_result(&task->datagram, (const void **)&data, &size);
			result = ONLINE_DONE;
		}
		datagram_close(&task->datagram, 1);
		task->datagram_open = 0;
		task->request.result = result;
		task->state = 1;
		return result;
	case 1:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Waits for the answer to a report. If the web request fails without an answer, the part of the message that fits is sent by
// datagram.
// @retail 0x3ad95a
HRESULT c_client::arbitration_report_step(s_arbitration_task *task)
{
	HRESULT result;
	byte *data;
	dword length;
	switch (task->state)
	{
	case 0:
		if (task->request_open)
		{
			dword size;
			qword start, end;
			dword status;
			result = task_continue(&task->request);
			if (result == 0)
				break;
			if (SUCCEEDED(result))
				result = web_request_get_results(&task->request, &data, &size, &start, &end, &status, 0);
			else
				status = task->request.status;
			if (FAILED(result) && status == 0)
			{
				struct { dword flags; dword address[3]; } address;
				address.flags = task->request.flags;
				memcpy(&address.address, &task->request.address, sizeof(address.address));
				web_request_shut_down(&task->request);
				task->request_open = 0;
				memset(&task->request, 0, sizeof(task->request));
				*task->body_flags = task->datagram_flags;
				byte *body = task->data;
				byte *reply = body + task->datagram_size;
				result = datagram_start(2, body, task->datagram_size, reply, 0x3ac8, 3, 1000, task->event, &task->datagram, (s_request_options *)&address, 0);
				if (SUCCEEDED(result))
				{
					task->datagram_open = 1;
					result = 0;
					break;
				}
			}
		}
		else
		{
			result = datagram_run(&task->datagram);
			if (result == 0)
				break;
			if (FAILED(result))
			{
				if (result == E_CONNECTION_TIMED_OUT)
					result = ARBITRATION_TIMED_OUT;
			}
			else
				result = datagram_get_result(&task->datagram, (const void **)&data, &length);
		}
		if (task->datagram_open)
		{
			datagram_close(&task->datagram, 1);
			task->datagram_open = 0;
		}
		task->request.result = result;
		task->state = 1;
		return result;
	case 1:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// A random number that is not 0.
// @retail 0x3adac5
HRESULT c_client::arbitration_create_round_id(qword *round)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	do
		network_random_bytes(round, sizeof(*round));
	while (*round == 0);
	return 0;
}

// Writes the numbers of consoles into a message, from their addresses.
// @retail 0x3adaea
byte *c_client::arbitration_put_machines(byte count, const s_network_address *machines, byte *out)
{
	const s_network_address *machine = machines;
	for (byte i = 0; i < count; i++)
	{
		network_get_machine_id(machine, out);
		out += sizeof(qword);
		machine++;
	}
	return out;
}

// Writes a group into a message: text, consoles, users.
// @retail 0x3adb18
byte *c_client::arbitration_put_group(const s_group *group, byte *out)
{
	byte *length = out++;
	if (group->text != 0)
	{
		*length = (byte)strlen(group->text);
		memcpy(out, group->text, *length);
		out += *length;
	}
	else
		*length = 0;
	*out++ = group->machine_count;
	out = arbitration_put_machines(group->machine_count, group->machines, out);
	*out++ = group->user_count;
	for (byte i = 0; i < group->user_count; i++)
	{
		*(qword *)out = group->users[i].id;
		out += sizeof(qword);
	}
	return out;
}

// Allocates a task with room for the message and the answer.
// @retail 0x3adbb2
HRESULT c_client::arbitration_make_task(dword body_size, dword reply_size, arbitration_callback run, void *event, s_arbitration_task **out, void **body, void **reply)
{
	*out = (s_arbitration_task *)memory_allocate(body_size + reply_size + 0x178, 0x9b);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::arbitration_close;
	(*out)->event = event;
	(*out)->state = 1;
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->datagram_open = 0;
	(*out)->teams_task = 0;
	*body = (*out)->data;
	*reply = (byte *)*body + body_size;
	return 0;
}

// Public entry: a new number for a round.
// @retail 0x3adc4c
HRESULT __stdcall XOnlineArbitrationCreateRoundID(qword *round)
{
	return g_online_client->arbitration_create_round_id(round);
}

// Registers this console and its users for a round, by web request.
// @retail 0x3adc57
HRESULT c_client::arbitration_register_start(const s_round_id *id, word seconds, dword flags, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	s_arbitration_task *task = 0;
	byte *reply;
	dword left;
	s_request_options address;
	s_arbitration_body *body;
	dword size = 0x1a;
	dword with_teams = flags & REGISTER_TEAMS;
	if (with_teams)
		size = 0x170;
	HRESULT result = arbitration_get_server(&address, id->session);
	if (SUCCEEDED(result))
	{
		result = arbitration_make_task(size, 0x3ac8, &c_client::arbitration_register_step, event, &task, (void **)&body, (void **)&reply);
		if (SUCCEEDED(result))
		{
			body->version = 1;
			body->flags = 0;
			if (flags & 1)
				body->flags |= 1;
			if (flags & 2)
				body->flags |= 0x21;
			if (flags & 4)
				body->flags |= 2;
			if (flags & 8)
				body->flags |= 4;
			if (with_teams)
				body->flags |= BODY_TEAMS;
			if (flags & 0x20)
				body->flags |= 0x10;
			body->title_id = title_id;
			body->session = id->session;
			body->round = id->round;
			body->seconds = seconds;
			size = 0x1a;
			if (with_teams)
			{
				left = 0x156;
				result = teams_pack_or_ask(15, event, &task->request, body->teams, &left, (s_teams_task **)&task->teams_task);
				if (FAILED(result))
					goto done;
				size = left + 0x1a;
			}
			result = web_request_init(16, 0, g_online_arbitration_register_path, reply, 0x3ac8, 0, 0, (const byte *)body, size, 30000, task->event, &task->request, &address, (s_task *)task->teams_task);
			if (SUCCEEDED(result))
			{
				task->request_open = 1;
				task->state = 0;
				*out = task;
				task = 0;
			}
		}
done:
		if (task != 0)
			arbitration_close(task);
	}
	return result;
}

// Asks for more time for a round, by datagram.
// @retail 0x3adde5
HRESULT c_client::arbitration_extend_start(const s_round_id *id, word seconds, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_arbitration_task *task = 0;
	byte *start;
	void *reply;
	s_request_options address;
	HRESULT result = arbitration_get_server(&address, id->session);
	if (SUCCEEDED(result))
	{
		dword size = 0x11a;
		result = arbitration_make_task(size, 0x100, &c_client::arbitration_extend_step, event, &task, (void **)&start, &reply);
		if (SUCCEEDED(result))
		{
			result = web_request_print_post(16, g_online_arbitration_extend_path, address.address.address, (char *)start, &size, 0, 0, large(0x1a, 0), address.flags);
			if (SUCCEEDED(result))
			{
				s_arbitration_body *body = (s_arbitration_body *)(start + size);
				body->flags = 0;
				body->version = 1;
				body->title_id = title_id;
				body->session = id->session;
				body->round = id->round;
				body->seconds = seconds;
				size += 0x1a;
				result = datagram_start(1, start, size, reply, 0x100, 3, 1000, task->event, &task->datagram, &address, 0);
				if (SUCCEEDED(result))
				{
					task->datagram_open = 1;
					task->state = 0;
					*out = task;
					task = 0;
				}
			}
		}
		if (task != 0)
			arbitration_close(task);
	}
	return result;
}

// Sends the result of a round: the changes of the statistics and what is reported about consoles and users. By web request, or
// by datagram with as much as fits.
// @retail 0x3adf1f
HRESULT c_client::arbitration_report_start(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups, dword data_size, const void *data, dword flags, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result;
	dword head_size;
	s_arbitration_body *body;
	byte *next;
	s_arbitration_task *task = 0;
	dword limit = network_most_channel_data() - 0x100;
	*out = 0;
	long full = 0;                       // the rest does not fit into a datagram
	dword all_flags = 0;
	dword datagram_flags = 0;
	if (flags & 2)
	{
		all_flags = 0x8000;
		datagram_flags = 0x8000;
	}
	if (flags & 1)
	{
		all_flags |= 0x4000;
		datagram_flags |= 0x4000;
	}
	dword size = 0x18;
	dword datagram_size = 0x18;
	dword part;
	if (groups != 0)
	{
		if (groups->machine_count > 0)
		{
			all_flags |= 0x3000;
			datagram_flags |= 0x2000;
			size += groups->machine_count * 8 + 1;
		}
		if (groups->group_8 != 0)
		{
			part = arbitration_group_size(groups->group_8);
			size += part;
			all_flags |= REPORT_GROUP_8;
			if (!full && part + datagram_size <= limit)
			{
				datagram_flags |= REPORT_GROUP_8;
				datagram_size += part;
			}
			else
				full = 1;
		}
		if (groups->group_c != 0)
		{
			part = arbitration_group_size(groups->group_c);
			size += part;
			all_flags |= REPORT_GROUP_C;
			if (!full && part + datagram_size <= limit)
			{
				datagram_flags |= REPORT_GROUP_C;
				datagram_size += part;
			}
			else
				full = 1;
		}
		if (groups->group_10 != 0)
		{
			part = arbitration_group_size(groups->group_10);
			size += part;
			all_flags |= REPORT_GROUP_10;
			if (!full && part + datagram_size <= limit)
			{
				datagram_flags |= REPORT_GROUP_10;
				datagram_size += part;
			}
			else
				full = 1;
		}
	}
	dword changes_size, unused;
	if (change_count > 0)
	{
		result = stats_changes_size("XOnlineArbitrationReport", change_count, (s_stats_change *)changes, &changes_size, &unused);
		if (FAILED(result))
			goto done;
		all_flags |= REPORT_CHANGES;
		part = changes_size + 4;
		if (data_size > 0)
		{
			all_flags |= REPORT_DATA;
			part += data_size + 4;
		}
		size += part;
		if (!full && part + datagram_size <= limit)
		{
			datagram_flags |= all_flags & (REPORT_CHANGES | REPORT_DATA);
			datagram_size += part;
		}
	}
	else
	{
		changes_size = 0;
		if (data_size > 0)
		{
			part = data_size + 4;
			size += part;
			all_flags |= REPORT_DATA;
			if (!full && part + datagram_size <= limit)
			{
				datagram_flags |= REPORT_DATA;
				datagram_size += part;
			}
		}
	}
	s_request_options address;
	result = arbitration_get_server(&address, id->session);
	if (FAILED(result))
		goto done;
	byte *start;
	byte *reply;
	result = arbitration_make_task(size + 0x100, 0x3ac8, &c_client::arbitration_report_step, event, &task, (void **)&start, (void **)&reply);
	if (FAILED(result))
		goto done;
	task->request.status = 0;
	head_size = 0x100;
	result = web_request_print_post(16, g_online_arbitration_report_path, address.address.address, (char *)start, &head_size, 0, 0, datagram_size, address.flags);
	if (FAILED(result))
		goto done;
	body = (s_arbitration_body *)(start + head_size);
	body->version = 1;
	body->flags = (word)all_flags;
	body->title_id = title_id;
	body->session = id->session;
	body->round = id->round;
	task->datagram_size = head_size + datagram_size;
	task->body_flags = &body->flags;
	task->datagram_flags = (word)datagram_flags;
	next = body->data;
	if (groups != 0)
	{
		if (groups->machine_count > 0)
		{
			*next++ = groups->machine_count;
			next = arbitration_put_machines(groups->machine_count, groups->machines, next);
		}
		if (groups->group_8 != 0)
			next = arbitration_put_group(groups->group_8, next);
		if (groups->group_c != 0)
			next = arbitration_put_group(groups->group_c, next);
		if (groups->group_10 != 0)
			next = arbitration_put_group(groups->group_10, next);
	}
	if (change_count > 0)
	{
		*(dword *)next = changes_size;
		next += 4;
		stats_put_changes(title_id, change_count, (s_stats_change *)changes, (s_stats_changes *)next, changes_size);
		next += changes_size;
	}
	if (data_size > 0)
	{
		*(dword *)next = data_size;
		next += 4;
		memcpy(next, data, data_size);
	}
	result = web_request_init(16, 2, g_online_arbitration_report_path, reply, 0x3ac8, 0, 0, (const byte *)body, size, 30000, task->event, &task->request, &address, 0);
	if (FAILED(result))
	{
		memset(&task->request, 0, sizeof(task->request));
		*task->body_flags = task->datagram_flags;
		result = datagram_start(2, start, task->datagram_size, reply, 0x3ac8, 3, 1000, task->event, &task->datagram, &address, 0);
		if (FAILED(result))
			goto done;
		task->datagram_open = 1;
	}
	else
		task->request_open = 1;
	task->state = 0;
	*out = task;
	task = 0;
done:
	if (task != 0)
		arbitration_close(task);
	return result;
}

// Public entry: registers for a round.
// @retail 0x3ae32b
HRESULT __stdcall XOnlineArbitrationRegister(const s_round_id *id, word seconds, long flags, void *event, s_arbitration_task **out) { return g_online_client->arbitration_register_start(id, seconds, flags, event, out); }

// Public entry: asks for more time.
// @retail 0x3ae33a
HRESULT __stdcall XOnlineArbitrationExtendRound(const s_round_id *id, word seconds, void *event, s_arbitration_task **out) { return g_online_client->arbitration_extend_start(id, seconds, event, out); }

// A report without the block of additional data.
// @retail 0x3ae345
HRESULT c_client::arbitration_report_without_data(long id, long change_count, long changes, long groups, long flags, long event, long out)
{
	return arbitration_report_start((const s_round_id *)id, change_count, (const void *)changes, (const s_groups *)groups, 0, 0, flags, (void *)event, (s_arbitration_task **)out);
}

// Public entry: reports the result of a round.
// @retail 0x3ae36a
HRESULT __stdcall XOnlineArbitrationReport(long id, long change_count, long changes, long groups, long flags, long event, long out)
{
	return g_online_client->arbitration_report_without_data(id, change_count, changes, groups, flags, event, out);
}
