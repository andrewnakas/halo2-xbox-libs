// Online library: arbitration of matches: a server collects what each console says about the end of a round. The title makes a number for
// the round (arbitration_create_round_id), registers this console and its users for it (arbitration_register_start), asks for more time if
// the round lasts longer (arbitration_extend_start), and reports the result (arbitration_report_start). Each start returns a task; its
// step waits for the answer. The wish for more time goes by datagram, registration and report by web request; a report goes by datagram, too,
// if the web request cannot be started or fails before there is an answer.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "layout_checks.h"

#define k_arbitration_timed_out    0x8015b101   // no answer to the datagrams
// What the title may want of a registration, and the bits that it sets in the message. Only the meaning of the teams is known: those of the
// users are sent, too
#define k_register_flag_1  1
#define k_register_flag_2  2
#define k_register_flag_4  4
#define k_register_flag_8  8
#define k_register_teams   0x10
#define k_register_flag_20 0x20
#define k_body_flag_1      1                    // from flag 1, and also from flag 2
#define k_body_flag_2      2                    // from flag 4
#define k_body_flag_4      4                    // from flag 8
#define k_body_teams       8
#define k_body_flag_10     0x10                 // from flag 0x20
#define k_body_flag_20     0x20                 // from flag 2
#define k_body_version 1
#define k_most_machines 0xff                    // in the answer to a registration

// What the title may want of a report, each for one flag of the message. What they tell the server is not visible here
#define k_report_wants_4000 1                   // k_report_flag_4000
#define k_report_wants_8000 2                   // k_report_flag_8000

// s_arbitration_task.state
#define k_arbitration_waits 0
#define k_arbitration_over  1                   // the result is in the request

// methods of the service
#define k_method_register 0
#define k_method_extend   1
#define k_method_report   2

#define k_arbitration_ports 120                 // the servers have this many ports, one after the other
#define k_datagram_repetitions 3                // so often one without an answer goes out again
#define k_datagram_timeout  1000                // ms before a datagram is repeated
#define k_users_mask        15                  // a bit for the place of each user
#define k_arbitration_head_room 0x100           // bytes for the head in front of a message
#define k_answer_size       0x3ac8              // bytes, for the answer to a registration or a report
#define k_most_group_text 0x100                 // bytes of group text, see arbitration_group_size
#define k_tag_arbitration   0x9b

// what a report has, in the flags of the message; the highest two come from the title
#define k_report_flag_8000 0x8000
#define k_report_flag_4000 0x4000
#define k_report_flag_2000 0x2000               // these two if consoles are listed; a datagram has only the first
#define k_report_flag_1000 0x1000
#define k_report_group_8 0x800
#define k_report_group_c 0x400
#define k_report_group_10 0x200
#define k_report_changes 0x100
#define k_report_data 0x80

#pragma pack(push, 4)
struct s_arbitration_task         // then the message, then the room for the answer
{
	HRESULT (c_client::*run)(s_arbitration_task *);
	void (c_client::*cleanup)(s_arbitration_task *);
	void *event;                  // 0x8
	long state;                   // 0xc: k_arbitration_..
	union { s_request request; s_datagram datagram; }; // 0x10: a web request, or the task of the datagrams
	long request_open;            // 0x160
	long datagram_open;           // 0x164
	void *teams_task;             // 0x168: asks for the teams of the users
	dword datagram_size;          // 0x16c: bytes that are sent of head and message if it has to go by datagram
	word *body_flags;             // 0x170: the flags in the message
	word datagram_flags;          // 0x174: what they become for that case
	word pad_176;
	byte data[4];                 // 0x178: the message; what may go by datagram has a head of HTTP in front
};
CHECK_SIZE(s_arbitration_task, 0x17c);

struct s_round_id { qword session; qword round; };   // the round: a number that is not 0
CHECK_SIZE(s_round_id, 0x10);

struct s_group                    // machines and users that are reported, with a text
{
	const char *text;             // 0x0
	byte machine_count;           // 0x4
	const s_console_address *machines; // 0x8
	byte user_count;              // 0xc
	const s_user_id *users;       // 0x10
};
CHECK_SIZE(s_group, 0x14);

struct s_groups                   // what a report says besides the statistics
{
	byte machine_count;           // 0x0
	const s_console_address *machines; // 0x4
	const s_group *group_8;       // the next three may be 0. How they differ is not visible here
	const s_group *group_c;
	const s_group *group_10;
};
CHECK_SIZE(s_groups, 0x14);
#pragma pack(pop)

#pragma pack(push, 1)
struct s_arbitration_body         // the message
{
	word version;                 // 0x0
	word flags;                   // 0x2
	dword title_id;               // 0x4
	qword session;                // 0x8
	qword round;                  // 0x10
	union
	{
		word seconds;             // 0x18: as the title gave them
		byte data[2];             // of a report: consoles, groups, changes, data, as the flags say
	};
	byte teams[1];                // 0x1a: of a registration: the teams of the users
};
CHECK_SIZE(s_arbitration_body, 0x1b);

// The registration reply starts with a count of machines. Each machine record precedes its users.
struct s_arbitration_machine { qword id; byte unused_8; byte user_count; };
CHECK_SIZE(s_arbitration_machine, 0xa);

struct s_arbitration_user { qword id; dword flags; };
CHECK_SIZE(s_arbitration_user, 0xc);
#pragma pack(pop)

// Gives how many bytes of the message are in front of a field.
#define MESSAGE_UP_TO(field) ((dword)offsetof(s_arbitration_body, field))

extern const char *g_online_arbitration_register_path, *g_online_arbitration_extend_path, *g_online_arbitration_report_path;

// Returns a 64-bit value made of its halves.
static __forceinline qword qword_from_halves(dword low, dword high)
{
	s_large value;
	value.low = low;
	value.high = high;
	return value.value;
}

// Returns the size of a group in bytes, or 0 if its text exceeds 256 bytes. arbitration_put_group uses only the low byte of the
// text length. For 256 bytes it writes no text, though the size includes it. For longer texts it writes a group that the size
// leaves out. The game reports no groups.
// @retail 0x3ad6ed
int c_client::arbitration_group_size(const s_group *group)
{
	int length;
	if (group->text != 0)
	{
		length = strlen(group->text);
		if (length > k_most_group_text)
			return 0;
	}
	else
		length = 0;
	return length + (group->user_count + group->machine_count) * sizeof(qword) + 3;     // three numbers of one byte
}

// Finds the address of the server for a session: the number of the session picks the port, so that all consoles of a session come to the same.
// Returns the error of service_get_info if the logon did not ask for the service.
// @retail 0x3ad723
HRESULT c_client::arbitration_get_server(s_request_options *address, qword session)
{
	memset(address, 0, sizeof(*address));
	HRESULT result = service_get_info(k_service_arbitration, (s_service_info *)&address->address);
	if (SUCCEEDED(result))
	{
		address->address.port += (word)(session % k_arbitration_ports);
		result = 0;
	}
	return result;
}

// Closes what a task of the arbitration has open and frees it (cleanup function of the task).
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
	memory_free(task, k_tag_arbitration);
}

// Waits for the answer to a registration and checks the list of consoles and users in it; no function here hands the list out (run function
// of the task). Returns 0 while it waits, then the error of the request, or if it has none k_online_unexpected if the list is damaged or the
// status is not 200, else k_online_done; each further call the same.
// @retail 0x3ad7c0
HRESULT c_client::arbitration_register_step(s_arbitration_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_arbitration_waits:
		result = task_continue(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword received, total;
			dword status;
			result = web_request_get_results(&task->request, &data, &size, &received, &total, &status, 0);
			if (SUCCEEDED(result))
			{
				if (data == 0 || status != k_http_ok || size < sizeof(word))
					goto bad;
				// goes through the consoles, each with its users after it, as far as the bytes reach
				word count;
				count = *(word *)data;
				if (count == 0 || count > k_most_machines)
					goto bad;
				byte *next;
				dword left;
				next = data + sizeof(word);
				left = size - sizeof(word);
				for (word i = 0; i < count; i++)
				{
					if (left < sizeof(s_arbitration_machine))
						goto bad;
					s_arbitration_machine *entry = (s_arbitration_machine *)next;
					if (entry->id == 0)
						goto bad;
					if (entry->user_count == 0 || entry->user_count > k_most_users)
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
				result = k_online_done;
				goto finished;
bad:
				result = k_online_unexpected;
			}
		}
finished:
		task->request.result = result;
		task->state = k_arbitration_over;
		break;
	case k_arbitration_over:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Waits for the answer to the request for more time (run function of the task). Returns 0 while it waits, then k_online_done: datagram_run has
// checked the head of the answer, and nothing looks at its body. Returns k_arbitration_timed_out if none comes, else the error of the server or
// of the network.
// @retail 0x3ad8da
HRESULT c_client::arbitration_extend_step(s_arbitration_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case k_arbitration_waits:
		result = datagram_run(&task->datagram);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			if (result == k_e_connection_timed_out)
				result = k_arbitration_timed_out;
		}
		else
		{
			byte *data;
			dword size;
			datagram_get_result(&task->datagram, (const void **)&data, &size);
			result = k_online_done;
		}
		datagram_close(&task->datagram, 1);
		task->datagram_open = 0;
		task->request.result = result;
		task->state = k_arbitration_over;
		return result;
	case k_arbitration_over:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Waits for the answer to a report and returns the result of the web request or datagram. This is the task's run function.
// If the web request fails without an answer, it sends the start of the report by datagram to the same address.
// Returns 0 while it waits. A successful web request returns the server's result or k_online_done. A datagram that gets
// no answer returns k_arbitration_timed_out. Other errors pass through unchanged.
// @retail 0x3ad95a
HRESULT c_client::arbitration_report_step(s_arbitration_task *task)
{
	HRESULT result;
	byte *data;
	dword length;
	switch (task->state)
	{
	case k_arbitration_waits:
		if (task->request_open)
		{
			// the web request; status 0: no answer has come
			dword size;
			qword received, total;
			dword status;
			result = task_continue(&task->request);
			if (result == 0)
				break;
			if (SUCCEEDED(result))
				result = web_request_get_results(&task->request, &data, &size, &received, &total, &status, 0);
			else
				status = task->request.status;
			// Retry by datagram only when the web request failed before any status came back.
			if (FAILED(result) && status == 0)
			{
				// switch to the flags and length calculated for the datagram
				s_request_options address;
				address.flags = task->request.flags;
				address.address = task->request.address;
				web_request_shut_down(&task->request);
				task->request_open = 0;
				memset(&task->request, 0, sizeof(task->request));
				*task->body_flags = task->datagram_flags;
				byte *body = task->data;
				byte *reply = body + task->datagram_size;
				result = datagram_start(k_method_report, body, task->datagram_size, reply, k_answer_size, k_datagram_repetitions,
					k_datagram_timeout, task->event, &task->datagram, &address, 0);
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
			// the datagram
			result = datagram_run(&task->datagram);
			if (result == 0)
				break;
			if (FAILED(result))
			{
				if (result == k_e_connection_timed_out)
					result = k_arbitration_timed_out;
			}
			else
				result = datagram_get_result(&task->datagram, (const void **)&data, &length);
		}
		// Save the final result for later calls once either transport finishes.
		if (task->datagram_open)
		{
			datagram_close(&task->datagram, 1);
			task->datagram_open = 0;
		}
		task->request.result = result;
		task->state = k_arbitration_over;
		return result;
	case k_arbitration_over:
		result = task->request.result;
		break;
	default:
		result = E_FAIL;
		break;
	}
	return result;
}

// Makes the number of a round: random, but not 0. Returns k_online_not_started without a client.
// @retail 0x3adac5
HRESULT c_client::arbitration_create_round_id(qword *round)
{
	if (this == 0)
		return k_online_not_started;
	do
		XNetRandom(round, sizeof(*round));
	while (*round == 0);
	return 0;
}

// Writes the numbers of consoles into a message, from their addresses; the number is 0 for an address that is not complete. Returns the
// place after them.
// @retail 0x3adaea
byte *c_client::arbitration_put_machines(byte count, const s_console_address *machines, byte *out)
{
	const s_console_address *machine = machines;
	for (byte i = 0; i < count; i++)
	{
		network_get_machine_id(machine, out);
		out += sizeof(qword);
		machine++;
	}
	return out;
}

// Writes a group into a message: text, consoles, users, each with its number in front. Returns the place after it.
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

// Allocates a task with room for the message and the answer, both in bytes. Clears the request and sets up the task, leaving the message
// and answer untouched. It counts as over until something is under way. Returns E_OUTOFMEMORY without memory.
// @retail 0x3adbb2
HRESULT c_client::arbitration_make_task(dword body_size, dword reply_size, arbitration_callback run, void *event, s_arbitration_task **out,
	void **body, void **reply)
{
	*out = (s_arbitration_task *)memory_allocate(body_size + reply_size + sizeof(s_arbitration_task) - sizeof((*out)->data), k_tag_arbitration);
	if (*out == 0)
		return E_OUTOFMEMORY;
	task_init(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::arbitration_close;
	(*out)->event = event;
	(*out)->state = k_arbitration_over;
	memset(&(*out)->request, 0, sizeof(s_request));
	(*out)->request_open = 0;
	(*out)->datagram_open = 0;
	(*out)->teams_task = 0;
	*body = (*out)->data;
	*reply = (byte *)*body + body_size;
	return 0;
}

// Generates a nonzero random round ID or returns k_online_not_started if there is no client.
// @retail 0x3adc4c
extern "C" HRESULT __stdcall XOnlineArbitrationCreateRoundID(qword *round)
{
	return g_online_client->arbitration_create_round_id(round);
}

// Registers this console and its users for a round, by web request. `seconds` goes to the server. The teams of the users go along if
// k_register_teams is set; if they are not known the request waits for the task that asks for them. Returns the error of a step if it cannot
// start.
// @retail 0x3adc57
HRESULT c_client::arbitration_register_start(const s_round_id *id, word seconds, dword flags, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return k_online_not_started;
	*out = 0;
	s_arbitration_task *task = 0;
	byte *reply;
	dword teams_size;
	s_request_options address;
	s_arbitration_body *body;
	// the room for the message
	dword size = MESSAGE_UP_TO(teams);
	dword with_teams = flags & k_register_teams;
	if (with_teams)
		size = MESSAGE_UP_TO(teams) + k_teams_of_all_size;
	HRESULT result = arbitration_get_server(&address, id->session);
	if (SUCCEEDED(result))
	{
		result = arbitration_make_task(size, k_answer_size, &c_client::arbitration_register_step, event, &task, (void **)&body, (void **)&reply);
		if (SUCCEEDED(result))
		{
			// the message, then the teams after it, then the request
			body->version = k_body_version;
			body->flags = 0;
			if (flags & k_register_flag_1)
				body->flags |= k_body_flag_1;
			if (flags & k_register_flag_2)
				body->flags |= k_body_flag_1 | k_body_flag_20;
			if (flags & k_register_flag_4)
				body->flags |= k_body_flag_2;
			if (flags & k_register_flag_8)
				body->flags |= k_body_flag_4;
			if (with_teams)
				body->flags |= k_body_teams;
			if (flags & k_register_flag_20)
				body->flags |= k_body_flag_10;
			body->title_id = title_id;
			body->session = id->session;
			body->round = id->round;
			body->seconds = seconds;
			size = MESSAGE_UP_TO(teams);
			if (with_teams)
			{
				teams_size = k_teams_of_all_size;      // the room; then what is used of it, 0 if the teams are asked for first
				result = teams_pack_or_ask(k_users_mask, event, &task->request, body->teams, &teams_size, (s_teams_task **)&task->teams_task);
				if (FAILED(result))
					goto done;
				size = teams_size + MESSAGE_UP_TO(teams);
			}
			result = web_request_init(k_service_arbitration, k_method_register, g_online_arbitration_register_path, reply, k_answer_size, 0, 0,
				(const byte *)body, size, k_request_timeout, task->event, &task->request, &address, (s_task *)task->teams_task);
			if (SUCCEEDED(result))
			{
				task->request_open = 1;
				task->state = k_arbitration_waits;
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

// Asks for more time for a round, by datagram: the head of a web request and the message in one packet. `seconds` goes to the server. Returns
// the error of a step if it cannot start; `*out` stays as it was then, while the other two starts set it to 0 first.
// @retail 0x3adde5
HRESULT c_client::arbitration_extend_start(const s_round_id *id, word seconds, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return k_online_not_started;
	s_arbitration_task *task = 0;
	byte *start;
	void *reply;
	s_request_options address;
	HRESULT result = arbitration_get_server(&address, id->session);
	if (SUCCEEDED(result))
	{
		dword size = k_arbitration_head_room + MESSAGE_UP_TO(teams);
		result = arbitration_make_task(size, k_answer_room, &c_client::arbitration_extend_step, event, &task, (void **)&start, &reply);
		if (SUCCEEDED(result))
		{
			result = web_request_print_post(k_service_arbitration, g_online_arbitration_extend_path, address.address.address, (char *)start,
				&size, 0, 0, qword_from_halves(MESSAGE_UP_TO(teams), 0), address.flags);
			if (SUCCEEDED(result))
			{
				s_arbitration_body *body = (s_arbitration_body *)(start + size);
				body->flags = 0;
				body->version = k_body_version;
				body->title_id = title_id;
				body->session = id->session;
				body->round = id->round;
				body->seconds = seconds;
				size += MESSAGE_UP_TO(teams);
				result = datagram_start(k_method_extend, start, size, reply, k_answer_room, k_datagram_repetitions, k_datagram_timeout,
					task->event, &task->datagram, &address, 0);
				if (SUCCEEDED(result))
				{
					task->datagram_open = 1;
					task->state = k_arbitration_waits;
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

// ---- the steps of arbitration_report_start. A report is counted twice, whole and as a datagram of at most `limit` bytes: `size` and `all_flags`
// belong to the whole message, `datagram_size` and `datagram_flags` to the datagram. `full` is 1 once a part did not fit into it

// Counts a part of `part` bytes for the message, and for the datagram if it still fits there: only then the datagram gets the part's flags.
static __forceinline void count_part(dword part, dword flags, dword limit, long &full, dword &size, dword &datagram_flags,
	dword &datagram_size)
{
	size += part;
	if (!full && part + datagram_size <= limit)
	{
		datagram_flags |= flags;
		datagram_size += part;
	}
	else
		full = 1;
}

// Counts the list of consoles and the three groups of users.
static __forceinline void count_groups(c_client *client, const s_groups *groups, dword limit, long &full, dword &all_flags,
	dword &datagram_flags, dword &size, dword &datagram_size)
{
	if (groups->machine_count > 0)
	{
		// As in the original the list of consoles, which is in front of the groups, is not counted for the datagram, though that has the
		// list, too: a report that goes out as a datagram lacks as many bytes at its end, and can even end inside of that list or in front
		// of it (the game reports no consoles).
		all_flags |= k_report_flag_2000 | k_report_flag_1000;
		datagram_flags |= k_report_flag_2000;
		size += groups->machine_count * sizeof(qword) + 1;
	}
	if (groups->group_8 != 0)
	{
		dword part = client->arbitration_group_size(groups->group_8);
		all_flags |= k_report_group_8;
		count_part(part, k_report_group_8, limit, full, size, datagram_flags, datagram_size);
	}
	if (groups->group_c != 0)
	{
		dword part = client->arbitration_group_size(groups->group_c);
		all_flags |= k_report_group_c;
		count_part(part, k_report_group_c, limit, full, size, datagram_flags, datagram_size);
	}
	if (groups->group_10 != 0)
	{
		dword part = client->arbitration_group_size(groups->group_10);
		all_flags |= k_report_group_10;
		count_part(part, k_report_group_10, limit, full, size, datagram_flags, datagram_size);
	}
}

// Sets the two flags that the title can ask for, in the message and in the datagram.
static __forceinline void choose_flags(dword flags, dword &all_flags, dword &datagram_flags)
{
	if (flags & k_report_wants_8000)
	{
		all_flags = k_report_flag_8000;
		datagram_flags = k_report_flag_8000;
	}
	if (flags & k_report_wants_4000)
	{
		all_flags |= k_report_flag_4000;
		datagram_flags |= k_report_flag_4000;
	}
}

// Writes the parts of the message at `next`, in the order in which they were counted: the consoles, the groups, the changes of the statistics and
// the data of the title.
static __forceinline void put_parts(c_client *client, const s_groups *groups, dword change_count, const void *changes,
	const dword &changes_size, dword data_size, const void *data, byte *next)
{
	if (groups != 0)
	{
		if (groups->machine_count > 0)
		{
			*next++ = groups->machine_count;
			next = client->arbitration_put_machines(groups->machine_count, groups->machines, next);
		}
		if (groups->group_8 != 0)
			next = client->arbitration_put_group(groups->group_8, next);
		if (groups->group_c != 0)
			next = client->arbitration_put_group(groups->group_c, next);
		if (groups->group_10 != 0)
			next = client->arbitration_put_group(groups->group_10, next);
	}
	if (change_count > 0)
	{
		*(dword *)next = changes_size;
		next += sizeof(dword);
		client->stats_put_changes(client->title_id, change_count, (s_stats_change *)changes, (s_stats_changes *)next, changes_size);
		next += changes_size;
	}
	if (data_size > 0)
	{
		*(dword *)next = data_size;
		next += sizeof(dword);
		memcpy(next, data, data_size);
	}
}

// Starts to send the result of a round: what is reported about consoles and users (`groups`, or 0), the changes of the statistics, and a block
// of data of the title; the only caller here, arbitration_report_without_data, has no such block. It goes by web request, or by datagram if
// that cannot start. The message is built once for both. The datagram has its own head and can carry the whole message or just the
// first parts that fit. See count_groups for the exception when consoles are listed. Changes and title data count as one part.
// Returns the error of a step if it cannot start.
// @retail 0x3adf1f
HRESULT c_client::arbitration_report_start(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups,
	dword data_size, const void *data, dword flags, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return k_online_not_started;
	HRESULT result;
	dword head_size;
	s_arbitration_body *body;
	byte *next;
	s_arbitration_task *task = 0;
	dword limit = network_most_channel_data() - k_arbitration_head_room;
	*out = 0;
	long full = 0;                       // the rest does not fit into a datagram
	dword all_flags = 0;
	dword datagram_flags = 0;
	choose_flags(flags, all_flags, datagram_flags);

	// The sizes of the whole report and of the part of it that fits into a datagram. The changes and the data of the title count as one part
	dword size = MESSAGE_UP_TO(data);
	dword datagram_size = MESSAGE_UP_TO(data);
	if (groups != 0)
		count_groups(this, groups, limit, full, all_flags, datagram_flags, size, datagram_size);
	dword changes_size, has_fe_id;                // the second is not needed here
	if (change_count > 0)
	{
		result = stats_changes_size("XOnlineArbitrationReport", change_count, (s_stats_change *)changes, &changes_size, &has_fe_id);
		if (FAILED(result))
			goto done;
		all_flags |= k_report_changes;
		dword part = changes_size + sizeof(dword);
		if (data_size > 0)
		{
			all_flags |= k_report_data;
			part += data_size + sizeof(dword);
		}
		count_part(part, all_flags & (k_report_changes | k_report_data), limit, full, size, datagram_flags, datagram_size);
	}
	else
	{
		changes_size = 0;
		if (data_size > 0)
		{
			all_flags |= k_report_data;
			count_part(data_size + sizeof(dword), k_report_data, limit, full, size, datagram_flags, datagram_size);
		}
	}

	// The server; a task with room for the whole report and the answer; then the head of a web request for the datagram, in front of the message.
	// The length of the content in it is that of the datagram
	s_request_options address;
	result = arbitration_get_server(&address, id->session);
	if (FAILED(result))
		goto done;
	byte *start;
	byte *reply;
	result = arbitration_make_task(size + k_arbitration_head_room, k_answer_size, &c_client::arbitration_report_step, event, &task, (void **)&start, (void **)&reply);
	if (FAILED(result))
		goto done;
	task->request.status = 0;
	head_size = k_arbitration_head_room;
	result = web_request_print_post(k_service_arbitration, g_online_arbitration_report_path, address.address.address, (char *)start, &head_size,
		0, 0, datagram_size, address.flags);
	if (FAILED(result))
		goto done;

	// The message. It gets the flags of the whole report; the task keeps their place and those of the datagram, in case that is needed
	body = (s_arbitration_body *)(start + head_size);
	body->version = k_body_version;
	body->flags = (word)all_flags;
	body->title_id = title_id;
	body->session = id->session;
	body->round = id->round;
	task->datagram_size = head_size + datagram_size;
	task->body_flags = &body->flags;
	task->datagram_flags = (word)datagram_flags;

	next = body->data;
	put_parts(this, groups, change_count, changes, changes_size, data_size, data, next);

	// The whole report goes by web request. If that cannot start, its beginning goes by datagram, with the head and with the other flags
	result = web_request_init(k_service_arbitration, k_method_report, g_online_arbitration_report_path, reply, k_answer_size, 0, 0,
		(const byte *)body, size, k_request_timeout, task->event, &task->request, &address, 0);
	if (FAILED(result))
	{
		memset(&task->request, 0, sizeof(task->request));
		*task->body_flags = task->datagram_flags;
		result = datagram_start(k_method_report, start, task->datagram_size, reply, k_answer_size, k_datagram_repetitions, k_datagram_timeout,
			task->event, &task->datagram, &address, 0);
		if (FAILED(result))
			goto done;
		task->datagram_open = 1;
	}
	else
		task->request_open = 1;
	task->state = k_arbitration_waits;
	*out = task;
	task = 0;
done:               // On failure close any task still waiting to be handed to the caller.
	if (task != 0)
		arbitration_close(task);
	return result;
}

// Starts a web request to register this console and its users for an arbitration round.
// @retail 0x3ae32b
extern "C" HRESULT __stdcall XOnlineArbitrationRegister(const s_round_id *id, word seconds, long flags, void *event, s_arbitration_task **out)
{
	return g_online_client->arbitration_register_start(id, seconds, flags, event, out);
}

// Requests more time for an arbitration round by datagram and returns a task that waits for the reply.
// @retail 0x3ae33a
extern "C" HRESULT __stdcall XOnlineArbitrationExtendRound(const s_round_id *id, word seconds, void *event, s_arbitration_task **out)
{
	return g_online_client->arbitration_extend_start(id, seconds, event, out);
}

// Reports a round without the block of data of the title, see arbitration_report_start.
// @retail 0x3ae345
HRESULT c_client::arbitration_report_without_data(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups,
	dword flags, void *event, s_arbitration_task **out)
{
	return arbitration_report_start(id, change_count, changes, groups, 0, 0, flags, event, out);
}

// Starts reporting round results and statistics changes without a separate block of title data.
// @retail 0x3ae36a
extern "C" HRESULT __stdcall XOnlineArbitrationReport(const s_round_id *id, dword change_count, const void *changes,
	const s_groups *groups, dword flags,
	void *event, s_arbitration_task **out)
{
	return g_online_client->arbitration_report_without_data(id, change_count, changes, groups, flags, event, out);
}
