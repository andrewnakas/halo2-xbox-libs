// Online library: the second half of the teams (a member by id, sending the team data in front of a request), the exported
// forwarders, statistics requests (attributes packed and unpacked), starting another title or the online dashboard, the calls
// through the two pointers of a task, and the accounts of the console: signed, checked and listed, the last used first.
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
	dword options;                // 0x1c
	byte unknown_20[0x60 - 0x20];
	dword time;                   // 0x60
	byte unknown_64[8];
	HRESULT result;               // 0x6c
};

struct s_account                  // 0x6c bytes: an account as it is stored
{
	qword id;
	dword field_8;
	byte unknown_0c[0x1b - 0xc];
	char name_end;                // 0x1b
	byte unknown_1c[3];
	byte field_1f;
	byte unknown_20[0x37 - 0x20];
	char domain_end;              // 0x37
	byte unknown_38[0x4f - 0x38];
	char realm_end;               // 0x4f
	byte key[16];                 // 0x50: enciphered
	dword time;                   // 0x60
	dword digest[2];              // 0x64
};

struct s_account_place { dword used; qword key; };   // on the hard disk
struct s_account_record { qword id; qword time; dword unknown_10, unknown_14; };
struct s_account_query { dword unknown_00, unknown_04; s_account_record *record; dword unknown_0c, unknown_10; };

#pragma pack(push, 1)
struct s_time { dword low, high; };

struct s_team_member              // 0x92 bytes, what the game reads
{
	s_user_id id;
	byte unknown_0c[0x86 - 0xc];
	dword flags;                  // 0x86
	s_time joined;                // 0x8a
};

struct s_member_entry { qword id; byte name_size; dword answered; };   // one member in the reply of the server

struct s_member_reply             // the members of a team
{
	byte unknown_00[0x20];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	byte entries[0x3bc6 - 0x2e];  // 0x2e
};

struct s_info_reply               // the teams of a user
{
	dword type;                   // 0x0
	dword size;                   // 0x4
	dword user;                   // 0x8
	byte unknown_0c[0x20 - 0xc];
	HRESULT result;               // 0x20
	byte unknown_24[8];
	word count;                   // 0x2c
	word data_size;               // 0x2e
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

struct s_team_info                // 0x58 bytes: what the consoles of a session tell about a user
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
	dword timeout;                // 0x18
	byte unknown_1c[0x30 - 0x1c];
	dword service;                // 0x30
	dword address;                // 0x34
	byte unknown_38[0x4c - 0x38];
	byte *body;                   // 0x4c
	dword body_size;              // 0x50
	byte unknown_54[0xa8 - 0x54];
	dword head_size;              // 0xa8
	dword unknown_ac;
	char *head;                   // 0xb0
	dword head_capacity;          // 0xb4
	byte unknown_b8[0xe8 - 0xb8];
	qword content_size;           // 0xe8
	byte unknown_f0[0x150 - 0xf0];
};

struct __single_inheritance c_client;
struct s_send_task;
struct s_task_head;

struct s_send_task                // 0x310 bytes: asks for the teams of the users, then puts them in front of the request
{
	HRESULT (c_client::*run)(s_send_task *);
	void (c_client::*cleanup)(s_send_task *);
	void *event;                  // 0x8
	dword mask;                   // 0xc
	s_request request;            // 0x10
	dword request_open;           // 0x160
	s_request *target;            // 0x164
	struct
	{
		dword type;               // 0x168
		dword size;
		long user;                // 0x170
		byte address[0x14];       // 0x174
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

struct s_column { dword id; dword size; };           // the kind of a column in the bits 20-23
struct s_attribute                // 0x10 bytes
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

struct s_stats_body               // the request
{
	dword title_id;
	dword field_4;
	dword field_8;
	dword field_c;
	dword rows;                   // 0x10
	dword column_count;           // 0x14
	dword attribute_count;        // 0x18
	s_column columns[1];          // 0x1c
};

struct s_stats_reply { dword total; dword rows; dword field_8; byte data[1]; };

struct s_stats_task               // 0x1a0 bytes
{
	byte unknown_00[0x168];
	HRESULT result;               // 0x168
	s_stats_body *body;           // 0x16c
	dword body_size;              // 0x170
	s_stats_reply *reply;         // 0x174
	dword reply_size;             // 0x178
	dword unknown_17c;
	dword tag;                    // 0x180
	byte unknown_184[0x198 - 0x184];
	void (c_client::*release)(s_stats_task *);   // 0x198
	dword unknown_19c;
};

struct s_logon_record;
struct s_launch_data              // 0xc00 bytes: what is left in memory for the title started next
{
	dword type;
	dword field_4;
	dword field_8;
	dword field_c;
	union { dword field_10; dword title_id; };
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

struct s_service_name { const char *name; dword unknown_04; dword field_8; dword unknown_0c[2]; };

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

	HRESULT function_3af799(s_member_list *list, s_user_id id, s_team_member *member);
	HRESULT function_3af833(s_send_task *task);
	HRESULT function_3afcc9(dword mask, void *event, s_request *target, byte *out, dword size, s_send_task **task);
	HRESULT function_3afd37(dword mask, void *event, s_request *target, byte *out, dword *size, s_send_task **task);
	void function_3afd7c(s_stats_task *task);
	dword function_3afdbb(dword rows, dword count, const s_column *columns);
	dword function_3afe14(byte *out, dword count, const s_attribute *attributes, dword *written);
	dword function_3aff20(dword count, const s_attribute *attributes);
	HRESULT function_3aff8b(dword a, dword b, dword c, dword rows, dword column_count, const s_column *columns, dword count, const s_attribute *attributes, void *event, s_stats_task **out);
	HRESULT function_3b00d5(s_stats_task *task, dword *total, dword *rows, dword *size, byte *out);
	HRESULT function_3b05ef(dword reason);
	void function_3b064a(void *task);
	void function_3b0658(long);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b0670(void *task);
	void function_3b0688();
	void function_3b06bb(const s_account *account, dword options, s_user *user);
	void function_3b06e4(s_account *account, const qword *vector);
	long function_3b07d9(s_account *account, const qword *vector);
	void function_3b094c(s_account *account, const qword *vector, dword options, qword *times, s_user *users, dword *count);
	HRESULT function_3b0a87(s_user *users, dword *count);

	void function_3a0a96();
	HRESULT function_3a105a(s_logon_record *record);
	void function_3a10f7();
	HRESULT function_3ae913(const s_member_entry *entry, s_team_member *member);
	HRESULT function_3ae9ae(dword mask, byte *buffer, dword *size);
	void function_3aeb6a(s_send_task *task);
	HRESULT function_3aebbb(long, long, long, long, long, long);
	HRESULT function_3aefe2(long user, s_user_id team, void *event, void **out);
	HRESULT function_3af139(long user, s_user_id team, s_user_id member, void *blob, void *event, void **out);
	HRESULT function_3af2d3(long user, s_user_id team, s_user_id member, void *event, void **out);
	HRESULT function_3af467(long user, s_user_id owner, void *event, void **out);
	HRESULT function_3af5bc(void *list, s_user_id id, void *team);
	HRESULT function_3af63f(long user, s_user_id team, dword flags, void *event, void **out);
	HRESULT function_3b9d63(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, long, long);
	HRESULT function_3c048b(void *file, s_account_query *query);
	HRESULT function_3c1515(dword service, const char *url, dword address, void *out, dword *size, long, long, qword body_size, dword);
	void function_3c1f83(s_request *request);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c661e(void *task, s_service_name *service, void *event);
	dword function_3cfd65(void *address, long);
};

extern c_client *data_48480c;
extern const byte data_4087a8[];
extern const char data_4654a0[];  // "\\Device\\Harddisk0\\Partition2\\"
extern const char data_4654d0[];  // "\\Device\\Harddisk0\\Partition1\\TDATA\\%08x\\$u\\%s"
extern const qword data_56ae28;
extern const byte data_56ae58[16], data_56ae6c[16], data_56b4c0[16], data_56b4d4[16];
extern s_service_name data_56b2dc;

void __stdcall function_2d6f96(const void *key, dword key_size, const void *, dword, const void *, dword, void *digest);   // XcHMAC
void __stdcall function_36d1f4(dword cipher, dword size, void *out, const void *in, void *table, dword encrypt, void *feedback);   // XcBlockCryptCBC
void __stdcall function_36d1fa(dword cipher, void *table, const void *key);                                               // XcKeyTable
void __stdcall function_36d200(void *key, dword size);                                                                    // XcDESKeyParity
int __cdecl function_3c1133(char *out, dword size, const char *format, ...);
long __stdcall function_3cf9d6(long, dword, void *, dword size);
dword __stdcall function_409884(const void *type, long, long);
HRESULT __stdcall function_41136f(dword port, dword slot, void *data, dword first, dword size);

HRESULT c_client::function_3af799(s_member_list *list, s_user_id id, s_team_member *member)
{
	if (this == 0)
		return 0x80150005;
	HRESULT result = list->result;
	if (SUCCEEDED(result))
	{
		dword count = list->reply_data.count;
		result = 0x80004005;
		for (dword i = 0; i < count; i++)
		{
			if (list->index[i].id == id.id)
			{
				result = function_3ae913(list->index[i].entry, member);
				member->flags = list->index[i].flags;
				if (list->index[i].entry->answered == 0)
					member->flags |= 4;
				break;
			}
		}
	}
	return result;
}

HRESULT c_client::function_3af833(s_send_task *task)
{
	HRESULT result;
	dword size;
	byte *data;
	dword status;
	if (task->request_open)
	{
		result = function_3b065b(&task->request);
		if (result == 0 || FAILED(result))
			return result;
		result = function_3b9d63(&task->request, &data, &size, 0, 0, &status, 0);
		if (FAILED(result))
			return result;
		s_info_reply *reply = (s_info_reply *)data;
		if (data == 0 || status != 200 || size < sizeof(s_info_reply))
			return 0x8015000a;
		size -= sizeof(s_info_reply);
		if (reply->type != 0x45c || reply->user > 4)
			return 0x8015000a;
		result = reply->result;
		if (FAILED(result))
			return result;
		if (reply->count > 8 || reply->count * 8u > size)
			return 0x8015000a;
		size -= reply->count * 8;
		if (reply->data_size > 8 || reply->data_size > size)
			return 0x8015000a;
		size -= reply->data_size;
		data += sizeof(s_info_reply);
		s_team_info *info = states[reply->user].info;
		info->count = reply->count;
		memcpy(info->teams, data, reply->count * 8);
		data += reply->count * 8;
		info->size = reply->data_size;
		memcpy(info->data, data, reply->data_size);
		data += reply->data_size;
		info->valid = 1;
		function_3c1f83(&task->request);
		memset(&task->request, 0, sizeof(task->request));
		task->request_open = 0;
	}
	for (dword i = 0; i < 4; i++)
	{
		if (users[i].id != 0 && !(users[i].flags & 3) && (task->mask & (1 << i)) && !states[i].info->valid)
		{
			task->body.type = 0x411;
			task->body.size = 0xc;
			task->body.user = i;
			function_3cfd65(task->body.address, 0);
			task->body.id = users[i].id;
			task->body.title_id = team_title.get(title_id);
			result = function_3ba40f(0x13, 4, "/xpnfront/xteams.srf", task->reply, sizeof(task->reply), 0, 0, &task->body, sizeof(task->body), 30000, task->event, &task->request, 0, 0);
			if (FAILED(result))
				return result;
			task->request_open = 1;
			return 0;
		}
	}
	s_request *target = task->target;
	if (target != 0)
	{
		char url[0x100];
		dword size = 0x156;
		dword body_size = target->body_size;
		byte *body = target->body;
		result = function_3ae9ae(task->mask, body + body_size, &size);
		if (FAILED(result))
			return result;
		body_size += size;
		char *head = target->head;
		target->body_size = body_size;
		target->content_size = body_size;
		target->head_size = target->head_capacity;
		char *to = url;
		const char *from = head;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
				{ result = 0x80150007; goto done; }
			from++;
		}
		from++;
		while (*from != ' ')
		{
			if (*from == 0 || *from == '\n' || *from == '\r')
				{ result = 0x80150007; goto done; }
			*to = *from;
			from++;
			to++;
		}
		*to = 0;
		function_3c1515(target->service, url, target->address, target->head, &target->head_size, 0, 0, target->content_size, target->timeout);
	}
	result = 0x1500f0;
done:
	return result;
}

HRESULT __stdcall function_3afb80(long user, long team, long blob, long flags, long event, long out) { return data_48480c->function_3aebbb(user, team, blob, flags, event, out); }
HRESULT __stdcall function_3afb8f(long user, s_user_id team, void *event, void **out) { return data_48480c->function_3aefe2(user, team, event, out); }
HRESULT __stdcall function_3afbb9(long user, s_user_id team, s_user_id member, void *blob, void *event, void **out) { return data_48480c->function_3af139(user, team, member, blob, event, out); }
HRESULT __stdcall function_3afbf1(long user, s_user_id team, s_user_id member, void *event, void **out) { return data_48480c->function_3af2d3(user, team, member, event, out); }
HRESULT __stdcall function_3afc26(long user, s_user_id owner, void *event, void **out) { return data_48480c->function_3af467(user, owner, event, out); }
HRESULT __stdcall function_3afc50(void *list, s_user_id id, void *team) { return data_48480c->function_3af5bc(list, id, team); }
HRESULT __stdcall function_3afc76(long user, s_user_id team, dword flags, void *event, void **out) { return data_48480c->function_3af63f(user, team, flags, event, out); }
HRESULT __stdcall function_3afca3(s_member_list *list, s_user_id id, s_team_member *member) { return data_48480c->function_3af799(list, id, member); }

HRESULT c_client::function_3afcc9(dword mask, void *event, s_request *target, byte *, dword, s_send_task **out)
{
	HRESULT result = 0;
	s_send_task *task = (s_send_task *)function_3c209b(sizeof(s_send_task), 0xa5);
	if (task == 0)
		result = 0x8007000e;
	else
	{
		function_3b064a(task);
		task->event = event;
		task->mask = mask;
		task->run = &c_client::function_3af833;
		task->cleanup = &c_client::function_3aeb6a;
		memset(&task->request, 0, sizeof(task->request));
		task->target = target;
		task->request_open = 0;
		*out = task;
	}
	return result;
}

HRESULT c_client::function_3afd37(dword mask, void *event, s_request *target, byte *out, dword *size, s_send_task **task)
{
	dword capacity = *size;
	HRESULT result = function_3ae9ae(mask, out, size);
	if (FAILED(result) && result == 0x80152102)
	{
		*size = 0;
		result = function_3afcc9(mask, event, target, out, capacity, task);
	}
	return result;
}

void c_client::function_3afd7c(s_stats_task *task)
{
	if (task->body != 0)
	{
		function_3c20d2(task->body, 0x56);
		task->body = 0;
	}
	if (task->reply != 0)
	{
		function_3c20d2(task->reply, 0x57);
		task->reply = 0;
	}
}

dword c_client::function_3afdbb(dword rows, dword count, const s_column *columns)
{
	if (this == 0)
		return 0x80150005;
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		switch (columns[i].id & 0xf00000)
		{
		case 0:
			size += 8;
			break;
		case 0x100000:
			size += columns[i].size * 2;
			break;
		case 0x200000:
			size += columns[i].size + 2;
			break;
		}
	}
	return size * rows;
}

dword c_client::function_3afe14(byte *out, dword count, const s_attribute *attributes, dword *written)
{
	byte *start = out;
	*written = count;
	for (dword i = 0; i < count; i++)
	{
		dword id = attributes[i].id;
		switch (id & 0xf00000)
		{
		case 0:
			*(dword *)out = id;
			out += 4;
			*(dword *)out = 8;
			out += 4;
			*(qword *)out = attributes[i].number;
			out += 8;
			break;
		case 0x100000:
		{
			dword size = WideCharToMultiByte(65001, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			*(dword *)out = attributes[i].id;
			out += 4;
			*(dword *)out = size;
			out += 4;
			WideCharToMultiByte(65001, 0, attributes[i].text, lstrlenW(attributes[i].text), (char *)out, size, 0, 0);
			out += size;
			break;
		}
		case 0x200000:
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
		case 0xf00000:
			(*written)--;
			break;
		}
	}
	return out - start;
}

dword c_client::function_3aff20(dword count, const s_attribute *attributes)
{
	dword size = 0;
	for (dword i = 0; i < count; i++)
	{
		size += 8;
		switch (attributes[i].id & 0xf00000)
		{
		case 0:
			size += 8;
			break;
		case 0x100000:
			size += WideCharToMultiByte(65001, 0, attributes[i].text, lstrlenW(attributes[i].text), 0, 0, 0, 0);
			break;
		case 0x200000:
			size += attributes[i].size;
			break;
		}
	}
	return size;
}

HRESULT c_client::function_3aff8b(dword a, dword b, dword c, dword rows, dword column_count, const s_column *columns, dword count, const s_attribute *attributes, void *event, s_stats_task **out)
{
	HRESULT result = 0;
	if (this == 0)
		return 0x80150005;
	s_stats_task *task = (s_stats_task *)function_3c20a0(sizeof(s_stats_task), 0x8055);
	if (task == 0)
		result = 0x8007000e;
	else
	{
		task->tag = 0x8055;
		dword columns_size = column_count * sizeof(s_column);
		task->body_size = function_3aff20(count, attributes) + columns_size + 0x1c;
		s_stats_body *body = (s_stats_body *)function_3c20a0(task->body_size, 0x56);
		body->title_id = title_id;
		body->field_4 = a;
		body->field_8 = b;
		body->field_c = c;
		body->rows = rows;
		body->column_count = column_count;
		memcpy(body->columns, columns, columns_size);
		function_3afe14((byte *)&body->columns[column_count], count, attributes, &body->attribute_count);
		task->reply_size = function_3afdbb(rows, column_count, columns) + rows * column_count * 8 + 12;
		task->reply_size = (task->reply_size > 0x200 ? task->reply_size : 0x200) + 300;
		s_stats_reply *reply = (s_stats_reply *)function_3c20a0(task->reply_size, 0x57);
		function_3c661e(task, &data_56b2dc, event);
		task->reply = reply;
		task->body = body;
		task->release = &c_client::function_3afd7c;
		*out = task;
	}
	return result;
}

HRESULT c_client::function_3b00d5(s_stats_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	if (this == 0)
		return 0x80150005;
	s_stats_body *body = task->body;
	dword needed = function_3afdbb(body->rows, body->column_count, body->columns);
	if (*size < needed)
	{
		*size = needed;
		return 0x8007007a;
	}
	*size = needed;
	memset(out, 0, needed);
	if (FAILED(task->result))
		*rows = 0;
	else
	{
		s_stats_reply *reply = task->reply;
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
				switch (body->columns[j].id & 0xf00000)
				{
				case 0:
					*(qword *)to = *(qword *)data;
					data += 8;
					to += 8;
					break;
				case 0x100000:
					MultiByteToWideChar(65001, 0, (const char *)data, length, to, body->columns[j].size);
					data += length;
					to += body->columns[j].size * 2;
					break;
				case 0x200000:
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

HRESULT __stdcall function_3b0254(dword a, dword b, dword c, dword rows, dword column_count, const s_column *columns, dword count, const s_attribute *attributes, void *event, s_stats_task **out)
{
	return data_48480c->function_3aff8b(a, b, c, rows, column_count, columns, count, attributes, event, out);
}

HRESULT __stdcall function_3b0263(s_stats_task *task, dword *total, dword *rows, dword *size, byte *out)
{
	return data_48480c->function_3b00d5(task, total, rows, size, out);
}

dword __stdcall function_3b0272(const char *path, s_launch_data *data, dword flags, dword type)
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
				if (EXECUTABLE->certificate->domain == 'VRSG')
				{
					path = 0;
					drive = 0;
				}
			}
			else
			{
				memset(data->data, 0, sizeof(data->data));
				if (data->type == 8)
				{
					data->field_10 = 0x9fc;
					data_48480c->function_3a105a((s_logon_record *)((byte *)data + 0x9fc));
				}
				else
					data->field_10 = 0;

				NTSTATUS status = 0;
				ANSI_STRING name;
				OBJECT_ATTRIBUTES attributes;
				IO_STATUS_BLOCK io;
				HANDLE file;
				if (EXECUTABLE->certificate->domain != 'VRSG')
				{
					if (flags & 1)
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
				if (EXECUTABLE->certificate->domain == 'VRSG' || !NT_SUCCESS(status))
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
		if (data_48480c != 0)
			data_48480c->function_3a0a96();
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
			if (function_3c1133(full_path, sizeof(full_path), data_4654d0, title_id, path) < 0)
				goto invalid;
		}
		else if ((flags & 2) && (path[0] == 'Y' || path[0] == 'y') && path[1] == ':' && path[2] == '\\')
		{
			path += 3;
			if (function_3c1133(full_path, sizeof(full_path), "%s%s", data_4654a0, path) < 0)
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
		if (data_48480c != 0)
			data_48480c->function_3a0a96();
		tell_monitor_reboot();
		HalReturnToFirmware(HalQuickRebootRoutine);
	}
	return RtlNtStatusToDosError(status);
invalid:
	return 87;
}

HRESULT __stdcall function_3b056f(s_launch_data *data)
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
	function_3b0272(path, data, 0, 0);
	return 0;
}

HRESULT c_client::function_3b05ef(dword reason)
{
	s_launch_data page;
	if (this == 0)
		return 0x80150005;
	page.type = 0;
	page.field_4 = reason;
	page.field_8 = 0;
	page.field_c = 0;
	page.title_id = title_id;
	page.field_14 = 0;
	page.version = title_version;
	function_3b056f(&page);
	return 0;
}
