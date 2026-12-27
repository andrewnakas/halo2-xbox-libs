// Online library: the second half of the teams (a member by id, asking for the teams of the users and adding them to a request),
// the exported forwarders, searches at the query server (attributes packed, results unpacked), and starting another title or the
// online dashboard.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include <xboxkrnl/xboxkrnl.h>

typedef const unsigned short *text_t;

extern "C"
{
	int __stdcall XLaunchNewImageA(const char *path, void *data);
	long __stdcall XWriteTitleInfoNoReboot(const char *path, const char *d_drive, long with_d_drive, dword type, dword title_id, void *data);
	dword __stdcall XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, dword type, dword title_id, void *data);
	HRESULT __stdcall XapipUpdateDetectAndVerify(const char *name, dword title_id, dword version, dword);
	void __stdcall XapipUpdateDashIfNecessary(void *data);
	void __stdcall XapipUpdateGetCurrentDDriveMapping(char *d_drive, dword size);
	void __stdcall XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path);
}

// ---- the running executable, always mapped at 0x10000, and the processor block behind fs

#define EXECUTABLE ((s_executable *)0x10000)

__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

__forceinline void tell_monitor_reboot()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(2, 0);
}

#pragma pack(push, 4)

#pragma pack(push, 1)

struct s_teams_answer             // the teams of a user
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	dword user;                   // 0x8
	byte unknown_0c[0x20 - 0xc];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	word data_size;               // 0x2e; then the numbers of the teams and the data
};
#pragma pack(pop)

extern const byte g_memory_unit_type[];
extern const char g_online_partition2_path[];  // "\\Device\\Harddisk0\\Partition2\\"
extern const char g_online_update_path_format[];  // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
extern const qword g_online_user_cipher_start;
extern const byte g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_memory_unit_cipher_key[16], g_online_memory_unit_digest_key[16];
extern s_service_name g_online_query_service;

dword __stdcall input_get_devices(const void *type, long, long);
HRESULT __stdcall memory_unit_read_header(dword port, dword slot, void *data, dword first, dword size);

#define ONLINE_DONE              0x1500f0     // the task is finished
#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define ONLINE_UNEXPECTED         0x80150007   // an answer or a head that cannot be read
#define ONLINE_BAD_REPLY         0x8015000a   // the answer of the server is not what was asked for
#define ONLINE_TEAMS_UNKNOWN     0x80152102   // the teams of the users have to be asked for first
#define E_FAIL                   0x80004005
#define E_OUTOFMEMORY            0x8007000e
#define E_BUFFER_TOO_SMALL       0x8007007a   // ERROR_INSUFFICIENT_BUFFER
#define TEAMS_FOR_REQUEST 0x411                // the types of the request for the teams and of its answer
#define TEAMS_FOR_REQUEST_REPLY 0x45c
#define QUERY_TYPE 0xf00000                   // in the number of a column or attribute
#define QUERY_NUMBER 0                        // 8 bytes
#define QUERY_TEXT 0x100000                   // UTF-16 here, UTF-8 on the way
#define QUERY_BYTES 0x200000
#define QUERY_NULL 0xf00000                   // is not sent
#define CP_UTF8 65001
#define ERROR_BAD_PARAMETER 87                // ERROR_INVALID_PARAMETER
#define DOMAIN_GSRV 'VRSG'                     // the text "GSRV" in memory
#define LAUNCH_WITH_LOGON 8                   // a type of launch data: the online dashboard gets the logon record
#define LOGON_RECORD_OFFSET 0x9fc             // where it is in the launch data
#define LAUNCH_UPDATE_DASHBOARD 1             // flags of online_launch_image
#define LAUNCH_ALLOW_Y 2                      // paths on drive Y are allowed

// One member of a list.
// @retail 0x3af799
HRESULT c_client::teams_get_member_details(s_member_list *list, s_user_id id, s_team_member *member)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword count = list->reply_data.count;
		result = E_FAIL;
		for (dword i = 0; i < count; i++)
		{
			if (list->index[i].id == id.id)
			{
				result = teams_unpack_member(list->index[i].entry, member);
				member->flags = list->index[i].flags;
				if (list->index[i].entry->field_9 == 0)
					member->flags |= 4;
				break;
			}
		}
	}
	return result;
}

// Asks for the teams of one user after the other. Then it adds them to the request that waits for them, and writes the head of
// that request again for the new length.
// @retail 0x3af833
HRESULT c_client::teams_ask_step(s_teams_task *task)
{
	HRESULT result;
	dword size;
	byte *data;
	dword status;
	if (task->request_open)
	{
		result = task_continue(&task->request);
		if (result == 0 || FAILED(result))
			return result;
		result = web_request_get_results(&task->request, &data, &size, 0, 0, &status, 0);
		if (FAILED(result))
			return result;
		s_teams_answer *reply = (s_teams_answer *)data;
		if (data == 0 || status != 200 || size < sizeof(s_teams_answer))
			return ONLINE_BAD_REPLY;
		size -= sizeof(s_teams_answer);
		if (reply->type != TEAMS_FOR_REQUEST_REPLY || reply->user > 4)
			return ONLINE_BAD_REPLY;
		result = reply->result;
		if (FAILED(result))
			return result;
		if (reply->count > 8 || reply->count * 8u > size)
			return ONLINE_BAD_REPLY;
		size -= reply->count * 8;
		if (reply->data_size > 8 || reply->data_size > size)
			return ONLINE_BAD_REPLY;
		size -= reply->data_size;
		data += sizeof(s_teams_answer);
		s_team_info *info = players[reply->user].team;
		info->count = reply->count;
		memcpy(info->teams, data, reply->count * 8);
		data += reply->count * 8;
		info->size = reply->data_size;
		memcpy(info->data, data, reply->data_size);
		data += reply->data_size;
		info->valid = 1;
		web_request_shut_down(&task->request);
		memset(&task->request, 0, sizeof(task->request));
		task->request_open = 0;
	}
	for (dword i = 0; i < 4; i++)
	{
		if (online_users[i].id != 0 && !(online_users[i].flags & 3) && (task->mask & (1 << i)) && !players[i].team->valid)
		{
			task->body.type = TEAMS_FOR_REQUEST;
			task->body.size = 0xc;
			task->body.user = i;
			function_3cfd65(task->body.online_id, 0);
			task->body.id = online_users[i].id;
			task->body.title_id = team_title.get(title_id);
			result = web_request_init(0x13, 4, "/xpnfront/xteams.srf", task->reply, sizeof(task->reply), 0, 0, (const byte *)&task->body, sizeof(task->body), 30000, task->event, &task->request, 0, 0);
			if (FAILED(result))
				return result;
			task->request_open = 1;
			return 0;
		}
	}
	s_request *target = task->target;
	if (target == 0)
		return ONLINE_DONE;
	else
	{
		char url[0x100];
		dword size = 0x156;
		dword body_size = target->transfer.size;
		byte *body = (byte *)target->transfer.data;
		result = teams_pack_info(task->mask, body + body_size, &size);
		if (FAILED(result))
			return result;
		body_size += size;
		target->transfer.size = body_size;
		target->size = body_size;
		target->data.size = target->buffer_size;
		char *to = url;
		const char *from = (const char *)target->buffer;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = ONLINE_UNEXPECTED;
				goto done;
			}
			from++;
		}
		from++;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = ONLINE_UNEXPECTED;
				goto done;
			}
			*to = *from;
			from++;
			to++;
		}
		*to = 0;
		web_request_print_post(target->address.service, url, target->address.address, (char *)target->buffer, &target->data.size, 0, 0, target->size, target->flags);
	}
	result = ONLINE_DONE;
done:
	return result;
}

// Public entry: makes a team.
// @retail 0x3afb80
HRESULT __stdcall XOnlineTeamCreate(long user, s_team_properties *team, s_member_properties *properties, long member_limit, void *event, s_team_create **out) { return g_online_client->teams_create_start(user, team, properties, member_limit, event, out); }
// Public entry: deletes a team.
// @retail 0x3afb8f
HRESULT __stdcall XOnlineTeamDelete(long user, s_user_id team, void *event, s_service_task **out) { return g_online_client->teams_delete_start(user, team, event, out); }
// Public entry: changes a member.
// @retail 0x3afbb9
HRESULT __stdcall XOnlineTeamMemberSetProperties(long user, s_user_id team, s_user_id member, s_member_properties *properties, void *event, s_service_task **out) { return g_online_client->teams_set_member_start(user, team, member, properties, event, out); }
// Public entry: removes a member.
// @retail 0x3afbf1
HRESULT __stdcall XOnlineTeamMemberRemove(long user, s_user_id team, s_user_id member, void *event, s_service_task **out) { return g_online_client->teams_remove_member_start(user, team, member, event, out); }
// Public entry: lists the teams of a user.
// @retail 0x3afc26
HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(long user, s_user_id owner, void *event, s_service_task **out) { return g_online_client->teams_list_start(user, owner, event, out); }
// Public entry: one team of a list.
// @retail 0x3afc50
HRESULT __stdcall XOnlineTeamGetDetails(s_team_list *list, s_user_id id, s_team *team) { return g_online_client->teams_get_details(list, id, team); }
// Public entry: lists the members of a team.
// @retail 0x3afc76
HRESULT __stdcall XOnlineTeamMembersEnumerate(long user, s_user_id team, dword flags, void *event, s_service_task **out) { return g_online_client->teams_list_members_start(user, team, flags, event, out); }
// Public entry: one member of a list.
// @retail 0x3afca3
HRESULT __stdcall XOnlineTeamMemberGetDetails(s_member_list *list, s_user_id id, s_team_member *member) { return g_online_client->teams_get_member_details(list, id, member); }

// Makes the task that asks for the teams of the users in the mask; a request may wait for it.
// @retail 0x3afcc9
HRESULT c_client::teams_ask_start(dword mask, void *event, s_request *target, byte *, dword, s_teams_task **out)
{
	HRESULT result = 0;
	s_teams_task *task = (s_teams_task *)memory_allocate(sizeof(s_teams_task), 0xa5);
	if (task == 0)
		result = E_OUTOFMEMORY;
	else
	{
		task_init(task);
		task->event = event;
		task->mask = mask;
		task->run = &c_client::teams_ask_step;
		task->cleanup = &c_client::teams_ask_close;
		memset(&task->request, 0, sizeof(task->request));
		task->target = target;
		task->request_open = 0;
		*out = task;
	}
	return result;
}

// Packs the teams of the users for a request, or makes the task that asks for them first.
// @retail 0x3afd37
HRESULT c_client::teams_pack_or_ask(dword mask, void *event, s_request *target, byte *out, dword *size, s_teams_task **task)
{
	dword capacity = *size;
	HRESULT result = teams_pack_info(mask, out, size);
	if (FAILED(result) && result == ONLINE_TEAMS_UNKNOWN)
	{
		*size = 0;
		result = teams_ask_start(mask, event, target, out, capacity, task);
	}
	return result;
}

// Frees the message and the answer of a search.
// @retail 0x3afd7c
void c_client::query_free(s_service_task *task)
{
	if (task->body != 0)
	{
		memory_free(task->body, 0x56);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		memory_free(task->reply, 0x57);
		task->reply = 0;
	}
}

// The size of the results in memory, for a number of rows with these columns.
// @retail 0x3afdbb
dword c_client::query_results_size(dword rows, dword count, const s_query_column *columns)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		switch (columns[i].id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			size += 8;
			break;
		case QUERY_TEXT:
			size += columns[i].size * 2;
			break;
		case QUERY_BYTES:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows;
}

// Writes the values to search for into the message: number, length, bytes; texts as UTF-8.
// @retail 0x3afe14
dword c_client::query_pack_attributes(byte *out, dword count, const s_query_attribute *attributes, dword *written)
{
	byte *start = out;
	*written = count;
	for (dword i = 0; i < count; i++)
	{
		dword id = attributes[i].id;
		switch (id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			*(dword *)out = id;
			out += 4;
			*(dword *)out = 8;
			out += 4;
			*(qword *)out = attributes[i].value;
			out += 8;
			break;
		case QUERY_TEXT:
		{
			dword size = WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			*(dword *)out = attributes[i].id;
			out += 4;
			*(dword *)out = size;
			out += 4;
			WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case QUERY_BYTES:
			*(dword *)out = id;
			out += 4;
			*(dword *)out = attributes[i].size;
			out += 4;
			if (attributes[i].data != 0)
			{
				memcpy(out, attributes[i].data, attributes[i].size);
				out += attributes[i].size;
			}
			break;
		case QUERY_NULL:
			(*written)--;
			break;
		}
	}
	return out - start;
}

// The size of these values in the message.
// @retail 0x3aff20
dword c_client::query_attributes_size(dword count, const s_query_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (attributes[i].id & QUERY_TYPE)
		{
		case QUERY_NUMBER:
			size += 8;
			break;
		case QUERY_TEXT:
			size += WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			break;
		case QUERY_BYTES:
			size += attributes[i].size;
			break;
		}
	}
	return size;
}

// Starts a search.
// @retail 0x3aff8b
HRESULT c_client::query_start(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns, dword count, const s_query_attribute *attributes, void *event, s_search_task **out)
{
	HRESULT result = 0;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_search_task *task = (s_search_task *)memory_allocate_cleared(sizeof(s_search_task), 0x8055);
	if (task == 0)
		result = E_OUTOFMEMORY;
	else
	{
		task->tag = 0x8055;
		dword columns_size = column_count * sizeof(s_query_column);
		task->body_size = query_attributes_size(count, attributes) + columns_size + 0x1c;
		s_search_body *body = (s_search_body *)memory_allocate_cleared(task->body_size, 0x56);
		body->title_id = title_id;
		body->field_4 = field_4;
		body->field_8 = field_8;
		body->field_c = field_c;
		body->rows = rows;
		body->column_count = column_count;
		memcpy(body->columns, columns, columns_size);
		query_pack_attributes((byte *)&body->columns[column_count], count, attributes, &body->attribute_count);
		task->reply_size = query_results_size(rows, column_count, columns) + rows * column_count * 8 + 12;
		task->reply_size = (task->reply_size > 0x200 ? task->reply_size : 0x200) + 300;
		s_search_reply *reply = (s_search_reply *)memory_allocate_cleared(task->reply_size, 0x57);
		service_task_init(task, &g_online_query_service, event);
		task->reply = reply;
		task->body = body;
		task->close = &c_client::query_free;
		*out = task;
	}
	return result;
}

// Unpacks the rows of the answer into the buffer of the title. Too small a buffer only gives the size that is needed.
// @retail 0x3b00d5
HRESULT c_client::query_get_results(s_search_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_search_body *body = (s_search_body *)task->body;
	dword needed = query_results_size(body->rows, body->column_count, body->columns);
	if (*size < needed)
	{
		*size = needed;
		return E_BUFFER_TOO_SMALL;
	}
	*size = needed;
	memset(out, 0, needed);
	if (FAILED(task->result))
		*rows = 0;
	else
	{
		s_search_reply *reply = (s_search_reply *)task->reply;
		*total = reply->total;
		*rows = reply->rows;
		const byte *data = ((s_search_reply *)task->reply)->data;
		byte *to = out;
		for (dword i = 0; i < reply->rows; i++)
		{
			for (dword j = 0; j < body->column_count; j++)
			{
				data += 4;
				dword length = *(dword *)data;
				data += 4;
				switch (body->columns[j].id & QUERY_TYPE)
				{
				case QUERY_NUMBER:
					*(qword *)to = *(qword *)data;
					data += 8;
					to += 8;
					break;
				case QUERY_TEXT:
					MultiByteToWideChar(CP_UTF8, 0, (const char *)data, length, (wchar *)to, body->columns[j].size);
					data += length;
					to += body->columns[j].size * 2;
					break;
				case QUERY_BYTES:
					*(word *)to = (word)length;
					to += 2;
					memcpy(to, data, length < body->columns[j].size ? length : body->columns[j].size);
					to += body->columns[j].size;
					data += length;
					break;
				}
			}
		}
	}
	return task->result;
}

// Public entry: starts a search.
// @retail 0x3b0254
HRESULT __stdcall XOnlineQuerySearch(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_query_column *columns, dword count, const s_query_attribute *attributes, void *event, s_search_task **out)
{
	return g_online_client->query_start(field_4, field_8, field_c, rows, column_count, columns, count, attributes, event, out);
}

// Public entry: the rows that were found.
// @retail 0x3b0263
HRESULT __stdcall XOnlineQuerySearchGetResults(s_search_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	return g_online_client->query_get_results(task, total, rows, size, out);
}

// Restarts the console with another executable, from the disc, the update folder of the title or drive Y; without a path the
// dashboard, or the online dashboard if the launch data ask for it. Returns only after an error.
// @retail 0x3b0272
dword __stdcall online_launch_image(const char *path, s_launch_data *data, dword flags, dword type)
{
	char d_drive[360];
	char full_path[360];
	const char *drive;
	if (path == 0)
	{
		drive = 0;
		if (data != 0)
		{
			if (data->type <= 5 || (data->type >= 0x100 && data->type < 0x10000))
			{
				if (EXECUTABLE->certificate->domain == DOMAIN_GSRV)
				{
					path = 0;
					drive = 0;
				}
			}
			else
			{
				memset(data->data, 0, sizeof(data->data));
				if (data->type == LAUNCH_WITH_LOGON)
				{
					data->logon_offset = LOGON_RECORD_OFFSET;
					g_online_client->logon_save((s_logon_record *)((byte *)data + LOGON_RECORD_OFFSET));
				}
				else
					data->logon_offset = 0;

				NTSTATUS status = 0;
				ANSI_STRING name;
				OBJECT_ATTRIBUTES attributes;
				IO_STATUS_BLOCK io;
				HANDLE file;
				if (EXECUTABLE->certificate->domain != DOMAIN_GSRV)
				{
					if (flags & LAUNCH_UPDATE_DASHBOARD)
						XapipUpdateDashIfNecessary(data);
					RtlInitAnsiString(&name, "\\Device\\Harddisk0\\partition2\\XODash\\xonlinedash.xbe");
					attributes.RootDirectory = 0;
					attributes.ObjectName = &name;
					attributes.Attributes = 0x40;
					status = NtOpenFile(&file, 0x80100000, &attributes, &io, 1, 0x10);
					if (NT_SUCCESS(status))
					{
						path = "xonlinedash.xbe";
						drive = "\\Device\\Harddisk0\\partition2\\XODash";
						NtClose(file);
					}
				}
				if (EXECUTABLE->certificate->domain == DOMAIN_GSRV || !NT_SUCCESS(status))
				{
					RtlInitAnsiString(&name, "\\Device\\Cdrom0\\XODash\\xonlinedash.xbe");
					attributes.RootDirectory = 0;
					attributes.ObjectName = &name;
					attributes.Attributes = 0x40;
					status = NtOpenFile(&file, 0x80100000, &attributes, &io, 1, 0x10);
					if (NT_SUCCESS(status))
					{
						path = "xonlinedash.xbe";
						drive = "\\Device\\Cdrom0\\XODASH";
						NtClose(file);
					}
				}
			}
		}
		if (g_online_client != 0)
			g_online_client->client_flush_files();
		return XWriteTitleInfoAndRebootA(path, drive, data != 0 ? 1 : -1, EXECUTABLE->certificate->title_id, data);
	}

	dword title_id = EXECUTABLE->certificate->title_id;
	long with_d_drive = 1;
	long on_d_drive = 0;
	const char *launch_path;
	const char *launch_drive;
	XapipUpdateGetCurrentDDriveMapping(d_drive, sizeof(d_drive));
	if ((path[0] == 'D' || path[0] == 'd') && path[1] == ':' && path[2] == '\\')
	{
		launch_path = path + 3;
		path = launch_path;
		launch_drive = d_drive;
		on_d_drive = 1;
	}
	else
	{
		if ((path[0] == 'T' || path[0] == 't') && path[1] == ':' && path[2] == '\\' && path[3] == '$'
			&& (path[4] == 'U' || path[4] == 'u') && path[5] == '\\')
		{
			path += 6;
			if (online_print(full_path, sizeof(full_path), g_online_update_path_format, title_id, path) < 0)
				goto invalid;
		}
		else if ((flags & LAUNCH_ALLOW_Y) && (path[0] == 'Y' || path[0] == 'y') && path[1] == ':' && path[2] == '\\')
		{
			path += 3;
			if (online_print(full_path, sizeof(full_path), "%s%s", g_online_partition2_path, path) < 0)
				goto invalid;
		}
		else
			goto invalid;
		launch_drive = 0;
		launch_path = full_path;
		with_d_drive = 0;
	}
	NTSTATUS status;
	status = XWriteTitleInfoNoReboot(launch_path, launch_drive, with_d_drive, data != 0 ? type : -1, title_id, data);
	if (!on_d_drive || data != 0)
		XapipUpdateSaveDDriveMappingToLaunchPage(d_drive, path);
	if (NT_SUCCESS(status))
	{
		if (g_online_client != 0)
			g_online_client->client_flush_files();
		tell_monitor_reboot();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
invalid:
	return ERROR_BAD_PARAMETER;
}

// Starts the update of a title: the one on the hard disk if it is there and valid, else the one on the disc. If bit 4 of the
// flags of the executable is set, the dashboard is started instead.
// @retail 0x3b056f
HRESULT __stdcall online_launch_title_update(s_launch_data *data)
{
	if (EXECUTABLE->flags & 0x10)
	{
		s_launch_data page;
		memset(&page, 0, sizeof(page));
		page.type = 1;
		page.field_4 = 0;
		page.field_8 = 1;
		page.field_c = 0;
		XLaunchNewImageA(0, &page);
	}
	const char *path = "d:\\update.xbe";
	if (SUCCEEDED(XapipUpdateDetectAndVerify("update.xbe", data->title_id, data->version, 0)))
		path = "t:\\$u\\update.xbe";
	online_launch_image(path, data, 0, 0);
	return 0;
}

// Starts the update of the running title.
// @retail 0x3b05ef
HRESULT c_client::title_update_start(dword field_4)
{
	s_launch_data page;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	page.type = 0;
	page.field_4 = field_4;
	page.field_8 = 0;
	page.field_c = 0;
	page.title_id = title_id;
	page.field_14 = 0;
	page.version = title_version;
	online_launch_title_update(&page);
	return 0;
}
