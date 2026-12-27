// Online library: sending one block of memory as a file, the progress of a transfer, the steps of the files task that start
// the cabinet and read the next file, and arbitration of matches: registration, its report and the messages they are built of.
// @flags /O1 /Oi
#include "xonline_lib.h"

#pragma pack(push, 4)


struct s_block_task               // a transfer that sends one block, 0x1314 bytes (0x1368 for a team)
{
	s_request upload;              // 0x0
	 s_file_request range;          // 0x150: the task that finds the server and adds the teams of the user
	byte body[0x1000];            // 0x17c: the buffer of the request
	byte name[0x198];             // 0x117c: the name of the file as the server gets it
};

struct s_arbitration_task         // then the message, then the room for the answer
{
	HRESULT (c_client::*run)(s_arbitration_task *);
	void (c_client::*cleanup)(s_arbitration_task *);
	void *event;                  // 0x8
	long state;                   // 0xc: 0 running, 1 finished
	union { s_request request; s_datagram datagram; };   // 0x10: a web request, or the task of the datagrams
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
	const s_network_address *machines;    // 0x8
	byte user_count;              // 0xc
	const s_user_id *users;       // 0x10
};

struct s_groups                   // what a report says besides the statistics
{
	byte machine_count;           // 0x0
	const s_network_address *machines;    // 0x4
	const s_group *group_8;
	const s_group *group_c;
	const s_group *group_10;
};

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

long __stdcall function_3cd11a(const s_network_address *machine, void *id);

#define ONLINE_DONE              0x1500f0     // the task is finished
#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define ONLINE_UNEXPECTED         0x80150007   // an answer or a head that cannot be read
#define ARBITRATION_TIMED_OUT    0x8015b101   // no answer to the datagrams
#define STORAGE_BAD_NAME         0x8015c005   // the record of the name is damaged
#define STORAGE_BAD_TEXT         0x8015c008   // the text of the name cannot be converted
#define STATS_FILE_WANTED        0x159203     // the statistics are written, a file has to follow
#define E_FAIL                   0x80004005
#define E_OUTOFMEMORY            0x8007000e
#define E_INVALIDARG             0x80070057
#define E_DISK_FULL              0x80070070   // ERROR_DISK_FULL
#define E_FILE_INVALID           0x800703ee   // ERROR_FILE_INVALID
#define E_CONNECTION_TIMED_OUT              0x8007274c   // WSAETIMEDOUT
#define FACILITY_TEAM 3                       // the storage of a team; 4 is the title's, 5 a user's
#define FILES_WAIT 0x80000000                 // the end of a read or write sets the event: the task must not set it itself
#define REGISTER_TEAMS 0x10                   // the teams of the users are sent too
#define BODY_TEAMS 8                          // the same, in the message
// what a report has, in the flags of the message
#define REPORT_GROUP_8 0x800
#define REPORT_GROUP_C 0x400
#define REPORT_GROUP_10 0x200
#define REPORT_CHANGES 0x100
#define REPORT_DATA 0x80
// the steps of the files task, in the order of the table online_storage_upload_steps
enum
{
	STEP_LIST, STEP_WAIT_BEFORE, STEP_FIND_SERVER, STEP_WAIT_TEAMS, STEP_START_CABINET, STEP_START_SIGNATURES,
	STEP_NEXT_FILE, STEP_READ, STEP_WRITE, STEP_END_FILE, STEP_LAST_WRITE, STEP_ADD_SIGNATURES, STEP_END_CABINET,
	STEP_SEND, STEP_SENDING, STEP_WAIT_AFTER, STEP_CLEAN_UP, STEP_DONE
};

#define LAST_ERROR() HRESULT_FROM_WIN32(GetLastError())

// Starts to send a block of memory as a file; its signature goes with the name.
// @retail 0x3acd01
HRESULT c_client::storage_upload_memory_start(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	HRESULT result;
	long team = facility == FACILITY_TEAM;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	long pooled = (flags >> 30) & 1;      // from the heap of the library itself
	dword length = 0x1314;
	if (team)
		length = 0x1368;
	s_block_task *task = (s_block_task *)(pooled ? heap_allocate_cleared(length, 0x20a8) : memory_allocate_cleared(length, 0x20a8));
	byte *volatile body;                 // volatile only for the compiler
	byte *next = task->body;
	body = next;
	byte *file = next + 0x1000;
	task->upload.pooled = pooled;
	result = service_get_info(15, (s_service_info *)&task->upload.address);
	if (FAILED(result))
		goto failed;
	char text[0x100];
	length = WideCharToMultiByte(0, 0, name, wcslen(name) + 1, text, sizeof(text), 0, 0);
	if (length == 0)
	{
		result = STORAGE_BAD_TEXT;
		goto failed;
	}
	byte hash[0x14];
	memset(hash, 0, sizeof(hash));
	void *signature = XCalculateSignatureBegin(4);
	if (signature != (void *)-1)
	{
		XCalculateSignatureUpdate(signature, data, size);
		XCalculateSignatureEnd(signature, hash);
		length = 0x198;
		result = storage_write_name(facility, 1, user, text, 0, 1, size, size, (const s_time *)&time, hash, file, &length);
		if (FAILED(result))
			goto failed;
		dword space = 0x198;
		if (team)
			space += 0x54;
		s_file_request *range = &task->range;
		result = storage_block_start(facility, user, (s_file_task *)task, name, (char *)file, length, space, 0, "/stfd/writefile.ashx", body, 0x1000, data, size, flags, 60000, event, range, &c_client::storage_file_request_run, &c_client::storage_block_close, 0);
		if (FAILED(result))
			goto failed;
		*out = task;
		goto done;
	}
	else
		result = E_FAIL;
failed:
	if (pooled)
		heap_free(task);
	else
		memory_free_untagged(task);
done:
	return result;
}

// How far a transfer is, for the three kinds of transfer tasks. A folder counts twice: written to the cabinet, then sent.
// @retail 0x3acec8
HRESULT c_client::storage_get_progress(void *task, dword *percent, qword *out_done, qword *out_total)
{
	HRESULT result;
	qword done, total;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_files_task *files = (s_files_task *)task;
	s_request *upload = (s_request *)task;
	if (files->run == (files_callback)&c_client::web_download_run)
		result = web_download_get_progress((s_web_request *)task, percent, &done, &total);
	else if (files->run == &c_client::storage_upload_step)
	{
		result = web_request_get_progress(&files->upload, percent, &done, &total);
		done += files->written;
		total = (long)(files->cabinet.size * 2);   // it is written once and sent once
		if (percent != 0)
		{
			if (total == 0)
				*percent = 0;
			else
			{
				*percent = (dword)(done * 100 / total);
				if (*percent > 100)
					*percent = 100;
			}
		}
	}
	else if (files->run == (files_callback)&c_client::web_request_run)
	{
		result = web_request_get_progress((s_request *)task, percent, &done, &total);
		done += upload->done;
		total += upload->total;
		if (percent != 0)
		{
			if (total == 0)
				*percent = 0;
			else
				*percent = (dword)(done * 100 / total);
		}
	}
	else
	{
		result = E_INVALIDARG;
		goto done;
	}
	if (out_done != 0)
		*out_done = done;
	if (out_total != 0)
		*out_total = total;
done:
	return result;
}

// The server took the statistics and wants a file: keeps the name it gave, and prepares the task that reports to the server
// when the file is there.
// @retail 0x3ad01c
HRESULT c_client::stats_prepare_file(s_stats_task *task, const byte *answer, long)
{
	dword size = 0x198;
	online_storage_check_name(answer, &size);
	s_commit_task *commit = &task->commit;
	memcpy(task->file_name.body, answer, size);
	task->file_name.size = size;
	task->file_name.facility = 1;
	task->file_name.data = (const byte *)commit;
	task->file_name.data_size = sizeof(s_commit_task);
	task->file_name.before = 0;
	task->file_name.after = (const byte *)commit;
	task->file_name.owner = 0;
	task_init(commit);
	answer += size;
	commit->run = &c_client::stats_commit_step;
	commit->cleanup = &c_client::stats_commit_close;
	commit->event = task->event;
	commit->state = 0;
	commit->report.title_id = title_id;
	commit->report.packed_size = 0;
	commit->report.disk_size = 0;
	commit->report.name_length = task->name_length;
	commit->report.count = *(word *)answer;
	answer += 2;
	if (commit->report.count > 20)
		return STORAGE_BAD_NAME;
	if (commit->report.name_length > 0x100)
		return STORAGE_BAD_TEXT;
	strcpy(commit->report.name, task->text);
	size = commit->report.count * sizeof(s_user_id);
	memcpy(commit->report.name + commit->report.name_length, answer, size);
	commit->size = commit->report.name_length + size + 0x10;
	return STATS_FILE_WANTED;
}

// Public entry: sends the files of a folder.
// @retail 0x3ad149
HRESULT __stdcall XOnlineStorageUploadByServerPath(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	return g_online_client->storage_upload_folder_start(facility, user, name, time, directory, flags, event, out);
}

// Public entry: sends a block of memory.
// @retail 0x3ad176
HRESULT __stdcall XOnlineStorageUploadFromMemory(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	return g_online_client->storage_upload_memory_start(facility, user, name, time, data, size, flags, event, out);
}

// Public entry: how far a transfer is.
// @retail 0x3ad1a6
HRESULT __stdcall XOnlineStorageGetProgress(void *task, dword *percent, qword *done, qword *total)
{
	return g_online_client->storage_get_progress(task, percent, done, total);
}

// Step 4: works out where everything goes in the cabinet, creates the file for it and checks the free space of the drive.
// @retail 0x3ad1b1
HRESULT c_client::storage_upload_start_cabinet(s_files_task *task)
{
	HRESULT result;
	task->file_count++;
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;
	cabinet->signature = 'FCSM';
	cabinet->reserved_4 = 0;
	cabinet->reserved_c = 0;
	cabinet->files_offset = task->folder_count * sizeof(s_cabinet_folder) + 0x180;
	cabinet->reserved_14 = 0;
	cabinet->version = 0x103;
	cabinet->folder_count = (word)task->folder_count;
	cabinet->file_count = (word)task->file_count;
	cabinet->flags = 4;
	cabinet->set = 0;
	cabinet->number = 0;
	cabinet->head_extra = 0x158;
	cabinet->folder_extra = 0x1c;
	cabinet->block_extra = 0;
	task->write_position.low = (task->relative_names_size + task->file_count * 16 + cabinet->files_offset + 0x20f) & ~0x1ff;
	dword blocks = (task->signature_size + 0x7fff) >> 15;
	task->packed_signature_size = task->signature_size + blocks * 8;
	dword rounded = (task->packed_signature_size + 0x1ff) & ~0x1ff;
	task->folders[0].offset = task->write_position.low - task->packed_signature_size + rounded;
	task->folders[0].block_count = (word)blocks;
	task->folder = 1;
	task->file_index = 1;
	task->write_position.low += rounded;
	task->write_position.high = 0;
	task->folders[0].method = 0;
	task->folders[1].offset = task->write_position.low;
	task->folder_size = 0;
	task->output_used = 0;
	task->folders[1].block_count = 0;
	task->folders[1].method = 0;
	cabinet->size = task->packed_size + task->write_position.low;
	task->packed_size = task->folders[1].offset;
	task->entries_position.value = cabinet->files_offset;
	task->names_size = task->names_offset;
	task->names_offset = 0;
	strcpy(task->path, task->directory);
	strcat(task->path, "$.$$$");
	qword available, unused;
	void *file = CreateFileA(task->path, 0xc0000000, 3, 0, 2, 0x60000000, 0);
	if (file == (void *)-1)
	{
		result = LAST_ERROR();
		goto done;
	}
	task->cabinet_file = CreateFileA(task->path, 0x40000000, 3, 0, 3, 0, 0);
	if (task->cabinet_file == (void *)-1)
	{
		result = LAST_ERROR();
		goto failed;
	}
	if (!GetDiskFreeSpaceExA("T:\\", &available, &unused, 0))
	{
		result = LAST_ERROR();
		goto failed;
	}
	if (available < (qword)(long)task->cabinet.size)
	{
		result = E_DISK_FULL;
		goto failed;
	}
	task->write.file = file;
	function_2d6f90(&task->folder_sha);
	function_2d6f90(&task->files_sha);
	result = ::cabinet_write_file_entry(task, 0, "contentmeta.xbx", task->signature_size, 0, 0);
	if (FAILED(result))
	{
failed:
		CloseHandle(file);
	}
	else
		task->step = STEP_START_SIGNATURES;
done:
	return result;
}

// Step 6: opens the next file, writes its entry and starts to read. After the last one it finishes the folder and writes what
// is left.
// @retail 0x3ad491
HRESULT c_client::storage_upload_next_file(s_files_task *task)
{
	HRESULT result = 0;
	void *file = (void *)-1;
	if (task->file_index < task->file_count && task->names_offset < task->names_size)
	{
		s_large size;
		const char *name = task->names + task->names_offset;
		file = CreateFileA(name, 0x80000000, 1, 0, 3, 0x60000000, 0);
		if (file == (void *)-1)
		{
			result = LAST_ERROR();
			goto done;
		}
		if (!GetFileSizeEx(file, &size))
		{
			result = LAST_ERROR();
			goto failed;
		}
		if (size.high > 0)
		{
			result = E_FILE_INVALID;
			goto failed;
		}
		task->file_size = size.low;
		task->file_position.value = 0;
		task->read.file = file;
		function_2d6f90(&task->file_sha);
		result = ::cabinet_write_file_entry(task, task->folder_size, task->names + task->names_offset + strlen(task->directory), task->file_size, (word)task->folder, 0);
		if (FAILED(result))
			goto failed;
		file_transfer_init(task->read.file, task->input, 0x8000, task->file_position, task->event, &task->read);
		result = file_transfer_start(&task->read, 1);
		if (FAILED(result))
			goto failed;
		task->flags |= FILES_WAIT;
		task->step = STEP_READ;
		goto done;
	}
	else
	{
		function_2d6f84(&task->folder_sha, task->folders[task->folder].digest.hash);
		memset(task->folders[task->folder].digest.nonce, 0, sizeof(task->folders[0].digest.nonce));
		task->folder++;
		if (task->output_used != 0)
		{
			file_transfer_init(task->write.file, task->output, (task->output_used + 0x1ff) & ~0x1ff, task->write_position, task->event, &task->write);
			result = file_transfer_start(&task->write, 0);
			if (FAILED(result))
				goto failed;
			task->flags |= FILES_WAIT;
			task->step = STEP_LAST_WRITE;
		}
		else
			task->step = STEP_END_CABINET;
		goto done;
	}
failed:
	if (file != (void *)-1)
		CloseHandle(file);
done:
	return result;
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
		function_3cd0c0(round, sizeof(*round));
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
		function_3cd11a(machine, out);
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

// a 64-bit value from its halves
static __forceinline qword large(dword low, dword high)
{
	s_large value;
	value.low = low;
	value.high = high;
	return value.value;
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
	dword limit = function_3cf9a6() - 0x100;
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
#pragma pack(pop)
