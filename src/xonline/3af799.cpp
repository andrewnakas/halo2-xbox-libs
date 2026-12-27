// Online library: the second half of the teams (a member by id, asking for the teams of the users and adding them to a request),
// the exported forwarders, searches at the query server (attributes packed, results unpacked), and starting another title or the
// online dashboard.
// @flags /O1 /Oi
#include "xl.h"
#include <xboxkrnl/xboxkrnl.h>

typedef const unsigned short *text_t;

extern "C"
{
	void *__cdecl memcpy(void *, const void *, unsigned int);
	void *__cdecl memset(void *, int, unsigned int);
	int __cdecl memcmp(const void *, const void *, unsigned int);
	int __stdcall lstrlenW(text_t);
	int __stdcall WideCharToMultiByte(dword, dword, text_t, int, char *, int, const char *, long *);
	int __stdcall MultiByteToWideChar(dword, dword, const char *, int, void *, int);
	int __stdcall XLaunchNewImageA(const char *path, void *data);
	long __stdcall XWriteTitleInfoNoReboot(const char *path, const char *d_drive, long with_d_drive, dword type, dword title_id, void *data);
	dword __stdcall XWriteTitleInfoAndRebootA(const char *path, const char *d_drive, dword type, dword title_id, void *data);
	HRESULT __stdcall XapipUpdateDetectAndVerify(const char *name, dword title_id, dword version, dword);
	void __stdcall XapipUpdateDashIfNecessary(void *data);
	void __stdcall XapipUpdateGetCurrentDDriveMapping(char *d_drive, dword size);
	void __stdcall XapipUpdateSaveDDriveMappingToLaunchPage(const char *d_drive, const char *path);
}

// ---- the running executable, always mapped at 0x10000, and the processor block behind fs

struct s_certificate
{
	byte unknown_00[8];
	dword title_id;               // 0x8
	byte unknown_0c[0x1d4 - 0xc];
	dword domain;                 // 0x1d4
};

struct s_executable
{
	byte unknown_00[0x118];
	s_certificate *certificate;   // 0x118
	byte unknown_11c[8];
	dword flags;                  // 0x124
};
#define EXECUTABLE ((s_executable *)0x10000)

struct s_debug_monitor { byte unknown_00[0x14]; int (__stdcall *notify)(dword code, void *data); };
struct s_processor { byte unknown_00[0x250]; s_debug_monitor *monitor; };
__forceinline s_processor *current_processor() { __asm mov eax, fs:[0x20] }

__forceinline void tell_monitor_reboot()
{
	s_debug_monitor *monitor = current_processor()->monitor;
	if (monitor != 0)
		monitor->notify(2, 0);
}

#pragma pack(push, 4)
struct s_user_id { qword id; dword flags; };

struct s_user                     // 0x70 bytes, four per console
{
	qword id;
	dword flags;                  // 0x8: low two bits: guest number
	byte unknown_0c[0x1c - 0xc];
	dword options;                // 0x1c: the top four bits say which memory unit the account is on
	byte unknown_20[0x60 - 0x20];
	dword time;                   // 0x60
	byte unknown_64[8];
	HRESULT result;               // 0x6c
};

struct s_account                  // 0x6c bytes: an account as it is stored
{
	qword id;
	dword flags;                  // 0x8
	byte unknown_0c[0x1b - 0xc];
	char name_end;                // 0x1b
	byte unknown_1c[3];
	byte options_high;            // 0x1f: the top byte of options
	byte unknown_20[0x37 - 0x20];
	char domain_end;              // 0x37
	byte unknown_38[0x4f - 0x38];
	char realm_end;               // 0x4f
	byte key[16];                 // 0x50: enciphered
	dword time;                   // 0x60: the newer of two copies is listed
	dword digest[2];              // 0x64: of what is before it
};

struct s_account_place { dword used; qword vector; };   // on the hard disk; vector is the start value of the cipher
struct s_account_record { qword id; qword last_used; dword unknown_10, unknown_14; };
struct s_account_query { dword found, more; s_account_record *record; dword size, data; };

#pragma pack(push, 1)
struct s_time { dword low, high; };

struct s_team_member              // 0x92 bytes, what the game reads
{
	s_user_id id;
	byte unknown_0c[0x86 - 0xc];
	dword flags;                  // 0x86
	s_time joined;                // 0x8a
};

struct s_member_entry { qword id; byte name_size; dword field_9; };   // one member in the reply of the server

struct s_member_reply             // the members of a team
{
	byte unknown_00[0x20];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	byte entries[0x3bc6 - 0x2e];  // 0x2e
};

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

struct s_member_index { qword id; dword flags; s_member_entry *entry; };

struct s_member_list              // 0x43a8 bytes
{
	byte unknown_00[0x168];
	HRESULT result;               // 0x168
	byte unknown_16c[0x1a0 - 0x16c];
	s_member_reply reply_data;    // 0x1a0
	s_member_index index[100];    // 0x3d68
};

struct s_team_info                // 0x58 bytes: the teams of a user, as they are sent along with requests
{
	dword valid;
	word count;                   // 0x4
	qword teams[8];               // 0x8
	word size;                    // 0x48
	byte data[14];                // 0x4a
};

struct s_request                  // 0x150 bytes: a web request
{
	byte unknown_00[0x18];
	dword flags;                  // 0x18
	byte unknown_1c[0x30 - 0x1c];
	dword service;                // 0x30
	dword address;                // 0x34
	byte unknown_38[0x4c - 0x38];
	byte *body;                   // 0x4c
	dword body_size;              // 0x50
	byte unknown_54[0xa8 - 0x54];
	dword buffer_used;            // 0xa8
	dword unknown_ac;
	char *buffer;                 // 0xb0: begins with the head of the request
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xe8 - 0xb8];
	qword size;                   // 0xe8: of the body
	byte unknown_f0[0x150 - 0xf0];
};

struct __single_inheritance c_client;
struct s_teams_task;
struct s_task_head;

struct s_teams_task               // 0x310 bytes: asks for the teams of the users, then puts them in front of the request
{
	HRESULT (c_client::*run)(s_teams_task *);
	void (c_client::*cleanup)(s_teams_task *);
	void *event;                  // 0x8
	dword mask;                   // 0xc: a bit for each user
	s_request request;            // 0x10
	dword request_open;           // 0x160
	s_request *target;            // 0x164: the request that waits for the teams, or 0
	struct
	{
		dword type;               // 0x168
		dword size;
		long user;                // 0x170
		byte online_id[0x14];     // 0x174: of the console, from the network stack
		qword id;                 // 0x188
		dword title_id;           // 0x190
	} body;
	byte reply[0x178];            // 0x194
	dword unknown_30c;
};

struct s_task_head
{
	HRESULT (c_client::*run)(void *);
	void (c_client::*cleanup)(void *);
	void *event;
};

struct s_column { dword id; dword size; };           // what the title wants to read; the kind of the value is in the bits 20-23, see VALUE_KIND
struct s_attribute                // 0x10 bytes: a value that is searched for
{
	dword id;
	dword unknown_04;
	union
	{
		qword number;
		struct { text_t text; };
		struct { const void *data; dword size; };
	};
};

struct s_search_body              // the request
{
	dword title_id;
	dword field_4;
	dword field_8;
	dword field_c;
	dword rows;                   // 0x10: the most rows of an answer
	dword column_count;           // 0x14
	dword attribute_count;        // 0x18
	s_column columns[1];          // 0x1c; then the packed attributes
};

struct s_search_reply { dword total; dword rows; dword field_8; byte data[1]; };   // each value has a dword, its length, and the bytes

struct s_search_task              // 0x1a0 bytes
{
	byte unknown_00[0x168];
	HRESULT result;               // 0x168
	s_search_body *body;          // 0x16c
	dword body_size;              // 0x170
	s_search_reply *reply;        // 0x174
	dword reply_size;             // 0x178
	dword unknown_17c;
	dword tag;                    // 0x180
	byte unknown_184[0x198 - 0x184];
	void (c_client::*release)(s_search_task *);   // 0x198
	dword unknown_19c;
};

struct s_logon_record;
struct s_launch_data              // 0xc00 bytes: what is left in memory for the title started next
{
	dword type;
	dword field_4;
	dword field_8;
	dword field_c;
	union { dword logon_offset; dword title_id; };   // 0x10: where the logon record is in this block
	dword field_14;
	dword version;                // 0x18
	byte data[0xc00 - 0x1c];      // 0x1c
};

struct s_user_state               // 0x48 bytes
{
	byte unknown_00[0x3c];
	s_team_info *info;            // 0x3c
	byte unknown_40[8];
};

struct s_service_name { const char *service; dword method; dword path; dword unknown_0c[2]; };   // the number of the service, not a text

struct c_title                    // which title the teams belong to
{
	dword value;

	dword get(dword title_id)
	{
		if (value == 0)
			value = title_id;
		return value;
	}
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	byte unknown_0c[0x1c - 0xc];
	dword domain[2];              // 0x1c: four letters, null-terminated
	byte unknown_24[0x94 - 0x24];
	long settings;                // 0x94
	byte unknown_98[0xd0 - 0x98];
	s_user *users;                // 0xd0
	byte unknown_d4[0x724 - 0xd4];
	void *account_file;           // 0x724
	void *account_file_task;      // 0x728
	dword account_file_state;     // 0x72c: 1 opening, 2 open
	byte unknown_730[0x13a8 - 0x730];
	s_user_state states[4];       // 0x13a8
	byte unknown_14c8[0x1854 - 0x14c8];
	c_title team_title;           // 0x1854

	HRESULT teams_get_member_details(s_member_list *list, s_user_id id, s_team_member *member);
	HRESULT teams_ask_step(s_teams_task *task);
	HRESULT teams_ask_start(dword mask, void *event, s_request *target, byte *out, dword size, s_teams_task **task);
	HRESULT teams_pack_or_ask(dword mask, void *event, s_request *target, byte *out, dword *size, s_teams_task **task);
	void query_free(s_search_task *task);
	dword query_results_size(dword rows, dword count, const s_column *columns);
	dword query_pack_attributes(byte *out, dword count, const s_attribute *attributes, dword *written);
	dword query_attributes_size(dword count, const s_attribute *attributes);
	HRESULT query_start(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_column *columns, dword count, const s_attribute *attributes, void *event, s_search_task **out);
	HRESULT query_get_results(s_search_task *task, dword *total, dword *rows, dword *size, byte *out);
	HRESULT title_update_start(dword field_4);
	void task_init(void *task);
	void task_no_op(long);
	HRESULT task_continue(void *task);
	HRESULT task_close(void *task);
	void accounts_wait_for_file();
	void accounts_put_user(const s_account *account, dword memory_unit, s_user *user);
	void accounts_seal(s_account *account, const qword *vector);
	long accounts_unseal(s_account *account, const qword *vector);
	void accounts_add(s_account *account, const qword *vector, dword memory_unit, qword *last_used, s_user *users, dword *count);
	HRESULT accounts_list(s_user *users, dword *count);

	void client_flush_files();
	HRESULT logon_save(s_logon_record *record);
	void account_file_close();
	HRESULT teams_unpack_member(const s_member_entry *entry, s_team_member *member);
	HRESULT teams_pack_info(dword mask, byte *buffer, dword *size);
	void teams_ask_close(s_teams_task *task);
	HRESULT teams_create_start(long, long, long, long, long, long);
	HRESULT teams_delete_start(long user, s_user_id team, void *event, void **out);
	HRESULT teams_set_member_start(long user, s_user_id team, s_user_id member, void *properties, void *event, void **out);
	HRESULT teams_remove_member_start(long user, s_user_id team, s_user_id member, void *event, void **out);
	HRESULT teams_list_start(long user, s_user_id owner, void *event, void **out);
	HRESULT teams_get_details(void *list, s_user_id id, void *team);
	HRESULT teams_list_members_start(long user, s_user_id team, dword flags, void *event, void **out);
	HRESULT web_request_get_results(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT web_request_init(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	HRESULT cache_find(void *file, s_account_query *query);
	HRESULT web_request_print_post(dword service, const char *url, dword address, void *out, dword *size, long, long, qword body_size, dword);
	void web_request_shut_down(s_request *request);
	void *memory_allocate(dword size, dword tag);
	void *memory_allocate_cleared(dword size, dword tag);
	void memory_free(void *, dword tag);
	void service_task_init(void *task, s_service_name *service, void *event);
	dword function_3cfd65(void *online_id, long);
};

extern c_client *g_online_client;
extern const byte g_memory_unit_type[];
extern const char g_online_partition2_path[];  // "\\Device\\Harddisk0\\Partition2\\"
extern const char g_online_update_path_format[];  // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
extern const qword g_online_user_cipher_start;
extern const byte g_online_cipher_key_tail[16], g_online_cipher_key_head[16], g_online_memory_unit_cipher_key[16], g_online_memory_unit_digest_key[16];
extern s_service_name g_online_query_service;

void __stdcall function_2d6f96(const void *key, dword key_size, const void *, dword, const void *, dword, void *digest);   // XcHMAC
void __stdcall function_36d1f4(dword cipher, dword size, void *out, const void *in, void *table, dword encrypt, void *feedback);   // XcBlockCryptCBC
void __stdcall function_36d1fa(dword cipher, void *table, const void *key);                                               // XcKeyTable
void __stdcall function_36d200(void *key, dword size);                                                                    // XcDESKeyParity
int __cdecl online_print(char *out, dword size, const char *format, ...);
long __stdcall function_3cf9d6(long, dword, void *, dword size);
dword __stdcall input_get_devices(const void *type, long, long);
HRESULT __stdcall memory_unit_read_header(dword port, dword slot, void *data, dword first, dword size);

#define ONLINE_DONE              0x1500f0     // the task is finished
#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define ONLINE_MALFORMED         0x80150007   // an answer or a head that cannot be read
#define ONLINE_BAD_REPLY         0x8015000a   // the answer of the server is not what was asked for
#define ONLINE_TEAMS_UNKNOWN     0x80152102   // the teams of the users have to be asked for first
#define E_FAIL                   0x80004005
#define E_OUTOFMEMORY            0x8007000e
#define E_BUFFER_TOO_SMALL       0x8007007a   // ERROR_INSUFFICIENT_BUFFER
#define TEAMS_FOR_REQUEST 0x411                // the types of the request for the teams and of its answer
#define TEAMS_FOR_REQUEST_REPLY 0x45c
#define VALUE_KIND 0xf00000                   // in the number of a column or attribute
#define VALUE_NUMBER 0                        // 8 bytes
#define VALUE_TEXT 0x100000                   // UTF-16 here, UTF-8 on the way
#define VALUE_BYTES 0x200000
#define VALUE_NONE 0xf00000                   // is not sent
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
		s_team_info *info = states[reply->user].info;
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
		if (users[i].id != 0 && !(users[i].flags & 3) && (task->mask & (1 << i)) && !states[i].info->valid)
		{
			task->body.type = TEAMS_FOR_REQUEST;
			task->body.size = 0xc;
			task->body.user = i;
			function_3cfd65(task->body.online_id, 0);
			task->body.id = users[i].id;
			task->body.title_id = team_title.get(title_id);
			result = web_request_init(0x13, 4, "/xpnfront/xteams.srf", task->reply, sizeof(task->reply), 0, 0, &task->body, sizeof(task->body), 30000, task->event, &task->request, 0, 0);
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
		dword body_size = target->body_size;
		byte *body = target->body;
		result = teams_pack_info(task->mask, body + body_size, &size);
		if (FAILED(result))
			return result;
		body_size += size;
		target->body_size = body_size;
		target->size = body_size;
		target->buffer_used = target->buffer_size;
		char *to = url;
		const char *from = target->buffer;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = ONLINE_MALFORMED;
				goto done;
			}
			from++;
		}
		from++;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
			{
				result = ONLINE_MALFORMED;
				goto done;
			}
			*to = *from;
			from++;
			to++;
		}
		*to = 0;
		web_request_print_post(target->service, url, target->address, target->buffer, &target->buffer_used, 0, 0, target->size, target->flags);
	}
	result = ONLINE_DONE;
done:
	return result;
}

// Public entry: makes a team.
// @retail 0x3afb80
HRESULT __stdcall XOnlineTeamCreate(long user, long team, long properties, long member_limit, long event, long out) { return g_online_client->teams_create_start(user, team, properties, member_limit, event, out); }
// Public entry: deletes a team.
// @retail 0x3afb8f
HRESULT __stdcall XOnlineTeamDelete(long user, s_user_id team, void *event, void **out) { return g_online_client->teams_delete_start(user, team, event, out); }
// Public entry: changes a member.
// @retail 0x3afbb9
HRESULT __stdcall XOnlineTeamMemberSetProperties(long user, s_user_id team, s_user_id member, void *properties, void *event, void **out) { return g_online_client->teams_set_member_start(user, team, member, properties, event, out); }
// Public entry: removes a member.
// @retail 0x3afbf1
HRESULT __stdcall XOnlineTeamMemberRemove(long user, s_user_id team, s_user_id member, void *event, void **out) { return g_online_client->teams_remove_member_start(user, team, member, event, out); }
// Public entry: lists the teams of a user.
// @retail 0x3afc26
HRESULT __stdcall XOnlineTeamEnumerateByUserXUID(long user, s_user_id owner, void *event, void **out) { return g_online_client->teams_list_start(user, owner, event, out); }
// Public entry: one team of a list.
// @retail 0x3afc50
HRESULT __stdcall XOnlineTeamGetDetails(void *list, s_user_id id, void *team) { return g_online_client->teams_get_details(list, id, team); }
// Public entry: lists the members of a team.
// @retail 0x3afc76
HRESULT __stdcall XOnlineTeamMembersEnumerate(long user, s_user_id team, dword flags, void *event, void **out) { return g_online_client->teams_list_members_start(user, team, flags, event, out); }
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
void c_client::query_free(s_search_task *task)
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
dword c_client::query_results_size(dword rows, dword count, const s_column *columns)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		switch (columns[i].id & VALUE_KIND)
		{
		case VALUE_NUMBER:
			size += 8;
			break;
		case VALUE_TEXT:
			size += columns[i].size * 2;
			break;
		case VALUE_BYTES:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows;
}

// Writes the values to search for into the message: number, length, bytes; texts as UTF-8.
// @retail 0x3afe14
dword c_client::query_pack_attributes(byte *out, dword count, const s_attribute *attributes, dword *written)
{
	byte *start = out;
	*written = count;
	for (dword i = 0; i < count; i++)
	{
		dword id = attributes[i].id;
		switch (id & VALUE_KIND)
		{
		case VALUE_NUMBER:
			*(dword *)out = id;
			out += 4;
			*(dword *)out = 8;
			out += 4;
			*(qword *)out = attributes[i].number;
			out += 8;
			break;
		case VALUE_TEXT:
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
		case VALUE_BYTES:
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
		case VALUE_NONE:
			(*written)--;
			break;
		}
	}
	return out - start;
}

// The size of these values in the message.
// @retail 0x3aff20
dword c_client::query_attributes_size(dword count, const s_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (attributes[i].id & VALUE_KIND)
		{
		case VALUE_NUMBER:
			size += 8;
			break;
		case VALUE_TEXT:
			size += WideCharToMultiByte(CP_UTF8, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			break;
		case VALUE_BYTES:
			size += attributes[i].size;
			break;
		}
	}
	return size;
}

// Starts a search.
// @retail 0x3aff8b
HRESULT c_client::query_start(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_column *columns, dword count, const s_attribute *attributes, void *event, s_search_task **out)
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
		dword columns_size = column_count * sizeof(s_column);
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
		task->release = &c_client::query_free;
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
	s_search_body *body = task->body;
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
		s_search_reply *reply = task->reply;
		*total = reply->total;
		*rows = reply->rows;
		const byte *data = task->reply->data;
		byte *to = out;
		for (dword i = 0; i < reply->rows; i++)
		{
			for (dword j = 0; j < body->column_count; j++)
			{
				data += 4;
				dword length = *(dword *)data;
				data += 4;
				switch (body->columns[j].id & VALUE_KIND)
				{
				case VALUE_NUMBER:
					*(qword *)to = *(qword *)data;
					data += 8;
					to += 8;
					break;
				case VALUE_TEXT:
					MultiByteToWideChar(CP_UTF8, 0, (const char *)data, length, to, body->columns[j].size);
					data += length;
					to += body->columns[j].size * 2;
					break;
				case VALUE_BYTES:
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
HRESULT __stdcall XOnlineQuerySearch(dword field_4, dword field_8, dword field_c, dword rows, dword column_count, const s_column *columns, dword count, const s_attribute *attributes, void *event, s_search_task **out)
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
