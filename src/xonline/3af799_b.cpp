// Online library: the calls through the two pointers of a task, and the accounts of the console: signed, checked and listed,
// the last used first. Another source file than 3af799.cpp: nothing here is inlined there.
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
extern const byte memory_unit_type_4087a8[];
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
dword __stdcall get_devices_409884(const void *type, long, long);
HRESULT __stdcall read_unit_header_41136f(dword port, dword slot, void *data, dword first, dword size);

void c_client::function_3b064a(void *task)
{
	memset(task, 0, sizeof(s_task_head));
}

void c_client::function_3b0658(long)
{
}

HRESULT c_client::function_3b065b(void *task)
{
	if (this == 0)
		return 0x80150005;
	return (this->*((s_task_head *)task)->run)(task);
}

HRESULT c_client::function_3b0670(void *task)
{
	if (this == 0)
		return 0x80150005;
	(this->*((s_task_head *)task)->cleanup)(task);
	return 0;
}

void c_client::function_3b0688()
{
	if (account_file_state == 1)
	{
		HRESULT result;
		do
			result = function_3b065b(account_file_task);
		while (result == 0);
		if (FAILED(result))
			function_3a10f7();
		else
			account_file_state = 2;
	}
}

void c_client::function_3b06bb(const s_account *account, dword options, s_user *user)
{
	memcpy(user, account, sizeof(*account));
	user->flags = 0;
	user->result = 0;
	if (options & 0x80000000)
		user->options |= options;
}

// the key and the start value come from the console, or are fixed ones for accounts that move with a memory unit
__forceinline void cipher_key(void *data, const void *master, const qword *vector, dword encrypt)
{
	byte table[0x180];
	byte key[24];
	qword feedback = *vector;
	function_2d6f96(data_56ae6c, 16, master, 16, 0, 0, key);
	function_2d6f96(data_56ae58, 16, master, 16, 0, 0, key + 4);
	function_36d200(key, sizeof(key));
	function_36d1fa(1, table, key);
	function_36d1f4(1, 16, data, data, table, encrypt, &feedback);
}

void c_client::function_3b06e4(s_account *account, const qword *vector)
{
	dword digest[5];
	if (vector != 0)
	{
		function_2d6f96(XboxHDKey, 16, account, 100, 0, 0, digest);
		cipher_key(account->key, XboxHDKey, vector, 1);
	}
	else
	{
		function_2d6f96(data_56b4d4, 16, account, 100, 0, 0, digest);
		cipher_key(account->key, data_56b4c0, &data_56ae28, 1);
	}
	account->digest[0] = digest[0];
	account->digest[1] = digest[1];
}

__forceinline long is_clean(const s_account *account)
{
	if (account->field_1f & 0xf0)
		return 0;
	if (account->field_8 != 0)
		return 0;
	if (account->name_end != 0)
		return 0;
	if (account->domain_end != 0)
		return 0;
	return account->realm_end == 0;
}

long c_client::function_3b07d9(s_account *account, const qword *vector)
{
	dword digest[5];
	if (vector != 0)
	{
		void *data = account->key;
		cipher_key(data, XboxHDKey, vector, 0);
		function_2d6f96(XboxHDKey, 16, account, 100, 0, 0, digest);
	}
	else
	{
		cipher_key(account->key, data_56b4c0, &data_56ae28, 0);
		function_2d6f96(data_56b4d4, 16, account, 100, 0, 0, digest);
	}
	return memcmp(account->digest, digest, 8) != 0 ? 0 : is_clean(account);
}

void c_client::function_3b094c(s_account *account, const qword *vector, dword options, qword *times, s_user *users, dword *count)
{
	if (function_3b07d9(account, vector))
	{
		dword i, j;
		s_account_record record;
		memset(&record, 0, sizeof(record));
		if (account_file != 0)
		{
			s_account_query query;
			memset(&query, 0, sizeof(query));
			record.id = account->id;
			query.record = &record;
			function_3c048b(account_file, &query);
		}
		for (i = 0; i < *count; i++)
		{
			if (users[i].id == account->id)
			{
				if (users[i].time < account->time)
					function_3b06bb(account, options, &users[i]);
				return;
			}
		}
		for (i = 0; i < *count; i++)
			if (times[i] < record.time)
				break;
		for (j = *count; j > i; j--)
		{
			dword k = j - i;
			users[i + k] = users[i + k - 1];
			times[i + k] = times[i + k - 1];
		}
		function_3b06bb(account, options, &users[i]);
		times[i] = record.time;
		(*count)++;
	}
}

__forceinline long get_settings(long handle, dword kind, void *data, dword size)
{
	return function_3cf9d6(handle, kind, data, size);
}

HRESULT c_client::function_3b0a87(s_user *users, dword *count)
{
	byte data[0x1ec];
	qword times[16];
	s_account_place places[8];
	dword i, j;
	if (this == 0)
		return 0x80150005;
	memset(users, 0, 16 * sizeof(s_user));
	*count = 0;
	function_3b0688();
	if (get_settings(settings, (domain[0] == 'VRSG' ? 12 : 0) + 3, data, sizeof(data)) == 0)
		memset(data, 0, sizeof(data));
	memcpy(places, data, sizeof(places));
	for (i = 0; i < 8; i++)
	{
		if (places[i].used != 0)
		{
			if (get_settings(settings, (domain[0] == 'VRSG' ? 12 : 0) + i + 4, data, sizeof(data)) == 0)
				memset(data, 0, sizeof(data));
			function_3b094c((s_account *)data, &places[i].key, 0, times, users, count);
		}
	}
	if (domain[0] != 'VRSG')
	{
		dword present = get_devices_409884(memory_unit_type_4087a8, 0, 0);
		for (i = 0; i < 4; i++)
			for (j = 0; j < 2; j++)
				if (present & (1 << (i + j * 16)))
					if (SUCCEEDED(read_unit_header_41136f(i, j, data, 0x50, sizeof(s_account))))
						function_3b094c((s_account *)data, 0, (((i | 0xfffffffc) << 1) | j) << 28, times, users, count);
	}
	return 0;
}
