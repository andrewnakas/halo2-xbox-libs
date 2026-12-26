// Online library: the steps of a logon. The console asks for its own account, then for a ticket for each user and
// for the console, then for tickets of the services. Tickets of the last logon are kept ciphered on the hard disk.
// @flags /O1 /Oi
#include "xl.h"

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	int memcmp(const void *, const void *, unsigned int);
	char *strcpy(char *, const char *);
	__declspec(dllimport) extern const byte XboxHDKey[16];
	__declspec(dllimport) extern struct { dword flags; dword revision; } XboxHardwareInfo;
}

#pragma pack(push, 4)
struct s_user                     // 0x70 bytes, four per console; the console itself has one too
{
	qword id;
	dword flags;                  // low two bits: guest number
	char name[0x2c];              // 0xc
	char realm[0x18];             // 0x38
	byte key[16];                 // 0x50
	byte unknown_60[0x10];
};

struct s_service { dword id, address, field_8; long result; void *ticket; };
struct s_address { short family; word port; dword address; byte zero[8]; };
struct s_buffer { dword size; void *data; };
struct s_overlapped { dword internal, internal_high, offset, offset_high; void *event; };
struct s_receive { byte unknown_00[0x38]; };

struct s_network_address          // 0x24 bytes: the console on the network
{
	dword address;
	dword online_address;
	word online_port;
	byte ethernet[6];             // 0xa
	byte online[20];
};

struct s_addresses                // 0x28 bytes: answer of a name lookup
{
	long status;
	dword count;
	dword list[8];
};

struct s_lookup                   // 0x18 bytes
{
	void *run;
	void *cleanup;
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	void *server;                 // 0x10
	void *answer;                 // 0x14
};

struct s_machine_account
{
	qword id;
	byte field_8[16];
	byte field_18[20];
	byte field_2c[24];
	byte field_44[16];
};

struct s_machine                  // 0x6c bytes: the console's identity
{
	qword id;                     // 0x0
	byte unknown_08[4];
	byte field_c[16];             // 0xc
	byte unknown_1c[8];
	byte field_24[20];            // 0x24
	byte field_38[24];            // 0x38
	byte field_50[16];            // 0x50
	byte unknown_60[0xc];
};

struct s_ticket                   // 0x568 bytes: for the console and its users
{
	qword machine_id;
	qword user_ids[4];            // 0x8
	int64 start;                  // 0x28
	int64 end;                    // 0x30
	byte unknown_38[0xa8 - 0x38];
	void *field_a8;               // 0xa8
	s_machine_account *account;   // 0xac
	byte saved[0x90];             // 0xb0
	byte key[16];                 // 0x140
	byte digest[20];              // 0x150
	byte unknown_164[0x568 - 0x164];
};

struct s_services_ticket          // 0x6e0 bytes
{
	qword machine_id;
	qword user_ids[4];            // 0x8
	dword title_id;               // 0x28
	dword title_version;          // 0x2c
	dword count;                  // 0x30
	byte services[0x30];          // 0x34
	int64 start;                  // 0x64
	int64 end;                    // 0x6c
	byte unknown_74[0xd8 - 0x74];
	HRESULT status;               // 0xd8
	byte unknown_dc[0x1b8 - 0xdc];
	byte saved[0x48];             // 0x1b8
	long results[16];             // 0x200
	byte unknown_240[0x2b8 - 0x240];
	byte key[16];                 // 0x2b8
	byte digest[20];              // 0x2c8
	byte unknown_2dc[0x6e0 - 0x2dc];
};

struct s_query                    // 0x14 bytes: a search in the ticket file
{
	dword found;
	dword pending;
	const void *key;              // 0x8
	dword data_size;
	void *data;                   // 0x10
};

struct __single_inheritance c_client;
struct s_ticket_task;
struct s_machine_task;
struct s_console_task;
struct s_services_task;
typedef HRESULT (c_client::*ticket_callback)(s_ticket_task *);
typedef HRESULT (c_client::*machine_callback)(s_machine_task *);
typedef HRESULT (c_client::*console_callback)(s_console_task *);
typedef HRESULT (c_client::*services_callback)(s_services_task *);

struct s_ticket_task              // 0x670 bytes: asks for a ticket
{
	ticket_callback run;
	void (c_client::*cleanup)(s_ticket_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	dword refused;                // 0x14
	dword attempt;                // 0x18
	dword deadline;               // 0x1c
	byte timer[0x14];             // 0x20
	long for_console;             // 0x34
	const void *user;             // 0x38
	s_lookup lookup;              // 0x3c
	s_addresses *addresses;       // 0x54
	s_overlapped send;            // 0x58
	s_buffer buffer;              // 0x6c
	s_receive receive;            // 0x74
	byte reply[0x5c0];            // 0xac
	s_ticket *ticket;             // 0x66c
};

struct s_machine_task             // 0x668 bytes: asks for the console's account
{
	machine_callback run;
	void (c_client::*cleanup)(s_machine_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	dword refused;                // 0x14
	dword attempt;                // 0x18
	dword deadline;               // 0x1c
	byte timer[0x14];             // 0x20
	s_lookup lookup;              // 0x34
	s_addresses *addresses;       // 0x4c
	s_overlapped send;            // 0x50
	s_buffer buffer;              // 0x64
	s_receive receive;            // 0x6c
	byte reply[0x5c0];            // 0xa4
	s_ticket *ticket;             // 0x664
};

struct s_console_task             // 0xb4 bytes: gets the ticket for the users and the console
{
	console_callback run;
	void (c_client::*cleanup)(s_console_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	s_machine machine;            // 0x14
	dword unknown_80;
	dword user;                   // 0x84
	s_ticket_task *request;       // 0x88
	s_query query;                // 0x8c
	dword saved;                  // 0xa0
	dword cached;                 // 0xa4
	dword cache_only;             // 0xa8
	s_ticket *old_ticket;         // 0xac
	s_ticket *ticket;             // 0xb0
};

struct s_services_task            // 0x698 bytes: gets the tickets for the services
{
	services_callback run;
	void (c_client::*cleanup)(s_services_task *);
	void *event;                  // 0x8
	HRESULT result;               // 0xc
	dword state;                  // 0x10
	dword refused;                // 0x14
	dword attempt;                // 0x18
	dword deadline;               // 0x1c
	byte timer[0x14];             // 0x20
	s_ticket *console_ticket;     // 0x34
	s_lookup lookup;              // 0x38
	HRESULT lookup_result;        // 0x50
	s_addresses *addresses;       // 0x54
	s_overlapped send;            // 0x58
	s_buffer buffer;              // 0x6c
	s_receive receive;            // 0x74
	byte reply[0x5c0];            // 0xac
	s_query query;                // 0x66c
	dword saved;                  // 0x680
	dword cached;                 // 0x684
	dword cache_only;             // 0x688
	s_services_ticket *new_ticket;   // 0x68c
	s_services_ticket *old_ticket;   // 0x690
	s_services_ticket *ticket;    // 0x694
};

struct s_logon_task               // 0x414 bytes
{
	byte unknown_00[0xc];
	HRESULT result;               // 0xc
	byte unknown_10[0x30 - 0x10];
	dword flag_0 : 1;             // 0x30
	dword unknown_console : 1;
	dword refused_console : 1;
	dword no_memory : 1;
	dword flag_4 : 3;
	dword machine_state : 3;      // 7: 1 sent, 2 done, 3 bad answer, 4 not sent, 5 not received, 6 no memory, 7 timeout
	dword ticket_state : 3;       // 10
	dword services_state : 3;     // 13
	dword machine_lookup : 2;     // 16
	dword ticket_lookup : 2;      // 18
	dword services_lookup : 2;    // 20
	dword machine_cache : 2;      // 22
	dword ticket_cache : 2;       // 24
	dword services_cache : 2;     // 26
	dword flag_28 : 4;
	dword error;                  // 0x34
	byte unknown_38[0x44 - 0x38];
	dword field_44;               // 0x44
	dword unknown_48;
	long socket;                  // 0x4c
};

struct s_certificate              // of the running executable
{
	byte unknown_00[0x1d4];
	dword domain;                 // 0x1d4
};

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4
	dword title_version;          // 0x8
	dword title_region;           // 0xc
	char serial[12];              // 0x10
	dword domain[2];              // 0x1c
	s_machine machine;            // 0x24
	dword unknown_90;
	long field_94;                // 0x94
	void *heap;                   // 0x98
	byte unknown_9c[0xc0 - 0x9c];
	void *logon_event;            // 0xc0
	s_logon_task *current;        // 0xc4
	s_logon_task *logon;          // 0xc8
	s_logon_task *change;         // 0xcc
	s_user *online_users;         // 0xd0
	s_service services[16];       // 0xd4
	s_user users[4];              // 0x214
	s_user kept_users[4];         // 0x3d4
	dword user_count;             // 0x594
	s_user *user_list[4];         // 0x598
	byte unknown_5a8[0x730 - 0x5a8];
	void *ticket_file;            // 0x730
	void *ticket_file_task;       // 0x734
	dword ticket_file_state;      // 0x738: 1 opening, 2 open, 3 writing, 4 written, 5 closing, 6 closed, 8 failed
	dword ticket_file_dirty;      // 0x73c
	s_ticket saved_ticket;        // 0x740
	void *services_file;          // 0xca8
	void *services_file_task;     // 0xcac
	dword services_file_state;    // 0xcb0
	dword services_file_dirty;    // 0xcb4
	s_services_ticket saved_services_ticket;   // 0xcb8

	void function_3a1a49(s_ticket_task *task);
	HRESULT function_3a1ad1(long for_console, s_ticket *before, const void *user, void *event, s_ticket_task **out);
	HRESULT function_3a1bcb(s_machine_task *task);
	HRESULT function_3a1e60(s_machine_task *task);
	void function_3a224d(s_machine_task *task);
	HRESULT function_3a22d5(dword use_saved, void *event, s_machine_task **out);
	HRESULT function_3a23e4(s_console_task *task);
	HRESULT function_3a2a72(const s_machine *machine, dword cache_only, void *event, s_console_task **out);
	HRESULT function_3a2b04(s_services_task *task);
	HRESULT function_3a2c1d(s_services_task *task);

	HRESULT function_3a0bc4(char *serial);
	HRESULT function_3a0da5(s_lookup *lookup, s_addresses **addresses);
	HRESULT function_3a0dcd(s_ticket_task *task, s_ticket **ticket);
	void function_3a0e21(s_console_task *task);
	void function_3a11b9(byte *block, byte *digest);
	long function_3a1308(byte *block, byte *digest);
	HRESULT function_3a1459(s_lookup *lookup);
	HRESULT function_3a1544(long index, void *event, s_lookup *lookup);
	HRESULT function_3a174c(s_ticket_task *task);
	void function_3a33f0(s_services_task *task);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	HRESULT function_3b0670(void *task);
	long function_3b0c03();
	HRESULT function_3c048b(void *file, s_query *query);
	HRESULT function_3c0540(void *file, s_query *query);
	HRESULT function_3c0936(void *file, void *task, s_query *query);
	HRESULT function_3c10f5(void *file, void *task, const void *key, const void *data, long);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c2282(s_receive *, dword *size, long, long);
	HRESULT function_3c248a(s_receive *, long);
	HRESULT function_3c2507(long socket, s_buffer *, long count, long, void *event, s_receive *);
	HRESULT function_3c3d33(long for_console, const void *user, void *data, dword *size, s_ticket *);
	HRESULT function_3c406d(void *data, dword size, s_ticket *);
	HRESULT function_3c43f3(s_ticket *console_ticket, void *data, dword size, s_services_ticket *);
	HRESULT function_3c4ad8(s_ticket *console_ticket, void *data, dword *size, s_services_ticket *);
	void function_3cf990(void *timer, void *event, dword milliseconds);
};

extern dword data_4653cc, data_4653d0;
extern dword data_4653d4[], data_4653ec[];
extern const byte data_56ae44[16], data_56aea0[16], data_56aec4[16];

void __stdcall function_2d6f96(const void *key, dword key_size, const void *, dword, const void *, dword, void *digest);   // XcHMAC
long __stdcall function_2d6f9c(dword index, dword *type, void *data, dword size, dword *result_size);                     // ExQueryNonVolatileSetting
void __stdcall function_3303f3(int64 *time);
dword __stdcall function_3314b0();
void __stdcall function_36d1e8(void *state, dword size, void *data);                                                      // XcRC4Crypt
void __stdcall function_36d1ee(void *state, dword size, const void *key);                                                 // XcRC4Key
dword __stdcall function_3cd17d(s_network_address *);
long __stdcall function_3cd206(long socket);
long __stdcall function_3cd263(long socket, s_buffer *, long count, dword *sent, long, const s_address *, long, s_overlapped *, long);
dword __stdcall function_3cd718();

__forceinline long send_to(long socket, s_buffer *buffers, long count, dword *sent, long flags, const s_address *address, long address_size, s_overlapped *overlapped, long done)
{
	return function_3cd263(socket, buffers, count, sent, flags, address, address_size, overlapped, done);
}

void c_client::function_3a1a49(s_ticket_task *task)
{
	if (task->lookup.server != 0)
		function_3b0670(&task->lookup);
	if (current->socket != -1)
		function_3cd206(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->account != 0)
			function_3c210d(task->ticket->account);
		if (task->ticket->field_a8 != 0)
			function_3c210d(task->ticket->field_a8);
		function_3c210d(task->ticket);
	}
	function_3cf990(task->timer, 0, -1);
	function_3c210d(task);
}

HRESULT c_client::function_3a1ad1(long for_console, s_ticket *before, const void *user, void *event, s_ticket_task **out)
{
	HRESULT result;
	s_ticket_task *task = (s_ticket_task *)function_3c20f9(sizeof(s_ticket_task), 0x2015);
	if (task == 0)
	{
		current->no_memory = 1;
		result = 0x80150008;
		goto done;
	}
	function_3b064a(task);
	task->result = 0;
	task->run = &c_client::function_3a174c;
	task->cleanup = &c_client::function_3a1a49;
	task->event = event;
	task->user = user;
	task->for_console = for_console;
	task->ticket = (s_ticket *)function_3c20f9(sizeof(s_ticket), 0x2014);
	if (task->ticket == 0)
	{
		current->no_memory = 1;
		result = 0x80150008;
		goto done;
	}
	task->ticket->machine_id = machine.id;
	task->ticket->field_a8 = before;
	result = function_3a1544(1, event, &task->lookup);
	current->ticket_lookup = 1;
	task->state = 6;
	function_3a174c(task);
	*out = task;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
		{
			if (task->lookup.server != 0)
				function_3b0670(&task->lookup);
			function_3c210d(task);
		}
	}
	return result;
}

HRESULT c_client::function_3a1bcb(s_machine_task *task)
{
	HRESULT result;
	byte data[0x5c0];
	dword size = sizeof(data);
	struct { dword a; char serial[20]; byte key[24]; } identity;
	byte digest[20];
	s_user user;
	long unknown = 0;

	if (FAILED(function_3a0bc4(identity.serial)))
		unknown = 1;
	if (XboxHardwareInfo.flags & 2)
		unknown = 1;
	dword type, type_size;
	if (!unknown)
	{
		if (memcmp(XboxHDKey, data_56aec4, 16) == 0 || function_2d6f9c(0x102, &type, identity.key, 16, &type_size) != 0)
			unknown = 1;
		else
		{
			byte cipher[0x104];
			function_2d6f96(data_56ae44, 16, XboxHDKey, 16, 0, 0, digest);
			function_36d1ee(cipher, 20, digest);
			function_36d1e8(cipher, 16, identity.key);
		}
	}
	if (unknown)
	{
		if ((*(s_certificate **)0x10118)->domain != 0)
		{
		s_network_address address;
		function_3cd17d(&address);
		function_2d6f96(this->serial, 12, address.ethernet, 6, 0, 0, digest);
		for (dword i = 0; i < 12; i++)
			identity.serial[i] = digest[i] % 10 + '0';
		identity.serial[9] = '9';
		identity.serial[8] = '9';
		memcpy(identity.key, data_56aea0, 16);
		}
		else
		{
			current->unknown_console = 1;
			result = 0x80151905;
			goto done;
		}
	}

	memset(&user, 0, sizeof(user));
	memcpy(user.name, identity.serial, 12);
	memcpy(user.key, identity.key, 16);
	memcpy(user.realm, "MACS.XBOX.COM", 14);
	if (task->ticket == 0)
	{
		task->ticket = (s_ticket *)function_3c20f9(sizeof(s_ticket), 0x2014);
		if (task->ticket == 0)
		{
			current->no_memory = 1;
			result = 0x80150008;
			goto done;
		}
	}
	result = function_3c3d33(0, &user, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = 0x80150008;
		goto done;
	}
	s_address address;
	address.family = 2;
	address.address = task->addresses->list[task->attempt % task->addresses->count];
	address.port = 0x5800;
	s_buffer buffer;
	buffer.size = size;
	buffer.data = data;
	task->send.event = task->event;
	if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
	{
		current->machine_state = 4;
		current->error = function_3cd718();
		result = 0x80151906;
		goto done;
	}
	current->machine_state = 1;
	task->deadline = function_3314b0() + data_4653ec[task->attempt];
	function_3cf990(task->timer, task->event, data_4653ec[task->attempt]);
done:
	return result;
}

HRESULT c_client::function_3a1e60(s_machine_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 6:
		result = function_3a1459(&task->lookup);
		if (result == 0x1500f0)
		{
			function_3a0da5(&task->lookup, &task->addresses);
			current->machine_lookup = 2;
			task->buffer.size = sizeof(task->reply);
			task->buffer.data = task->reply;
			function_3c2507(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
			result = function_3a1bcb(task);
			if (FAILED(result))
			{
				task->result = result;
				goto done;
			}
			result = function_3c248a(&task->receive, 0);
			if (FAILED(result))
			{
				current->machine_state = 4;
				current->error = result;
				task->result = 0x80151906;
				goto done;
			}
			task->state = 8;
		}
		else if (FAILED(result))
		{
			current->machine_lookup = 3;
			task->result = result;
		}
		break;
	case 8:
		result = function_3b065b(&task->receive);
		if (result == 0x1500f0)
		{
			dword size = 0;
			function_3c2282(&task->receive, &size, 0, 0);
			result = function_3c406d(task->reply, size, task->ticket);
			if ((result & 0xffff) == 0x25 || (result & 0xffff) == 0x19)
			{
				if (task->refused < 2)
				{
					task->refused++;
					result = function_3a1bcb(task);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
					result = function_3c248a(&task->receive, 0);
					if (FAILED(result))
					{
						current->machine_state = 4;
						current->error = result;
						task->result = 0x80151906;
						goto done;
					}
				}
				else
				{
					current->machine_state = 3;
					current->error = result;
					task->result = 0x80151906;
					goto done;
				}
			}
			else if (result == 0xc000006d)
			{
				result = function_3c248a(&task->receive, 0);
				if (FAILED(result))
				{
					current->machine_state = 4;
					current->error = result;
					task->result = 0x80151906;
					goto done;
				}
			}
			else if (result == 0xc000009a)
			{
				current->machine_state = 6;
				task->result = 0x80150008;
				goto done;
			}
			else if (FAILED(result))
			{
				current->machine_state = 3;
				current->error = result;
				if ((result & 0xffff) == 0x18 || (result & 0xffff) == 6 || (result & 0xffff) == 0x12)
				{
					current->refused_console = 1;
					task->result = 0x80151905;
				}
				else
					task->result = 0x80151906;
			}
			else if (task->ticket->account == 0)
			{
				current->machine_state = 3;
				result = 0x80151906;
				current->error = result;
				task->result = result;
				goto done;
			}
			else
			{
				machine.id = task->ticket->account->id;
				memcpy(machine.field_c, task->ticket->account->field_8, 16);
				memcpy(machine.field_24, task->ticket->account->field_18, 20);
				memcpy(machine.field_38, task->ticket->account->field_2c, 24);
				memcpy(machine.field_50, task->ticket->account->field_44, 16);
				if (function_3b0c03() == 0)
				{
					current->machine_state = 3;
					result = 0x8015000b;
					current->error = result;
					task->result = result;
					goto done;
				}
				current->machine_state = 2;
				task->state = 0x12;
				task->deadline = function_3314b0() + 2000;
				function_3cf990(task->timer, task->event, 2000);
			}
		}
		else if (FAILED(result))
		{
			current->machine_state = 5;
			current->error = result;
			task->result = 0x80151906;
			goto done;
		}
		else if (function_3314b0() >= task->deadline)
		{
			task->attempt++;
			if (task->attempt >= data_4653d0)
			{
				current->machine_state = 7;
				task->result = 0x80151907;
			}
			else
			{
				result = function_3a1bcb(task);
				if (FAILED(result))
					task->result = result;
			}
		}
		break;
	case 0x12:
		if (function_3314b0() >= task->deadline)
		{
			task->state = 99;
			task->result = 0x1500f0;
		}
		break;
	}
done:
	if (task->result != 0)
		task->state = 99;
	return task->result;
}

void c_client::function_3a224d(s_machine_task *task)
{
	if (task->lookup.server != 0)
		function_3b0670(&task->lookup);
	if (current->socket != -1)
		function_3cd206(current->socket);
	if (task->ticket != 0)
	{
		if (task->ticket->field_a8 != 0)
			function_3c210d(task->ticket->field_a8);
		if (task->ticket->account != 0)
			function_3c210d(task->ticket->account);
		function_3c210d(task->ticket);
	}
	function_3cf990(task->timer, 0, -1);
	function_3c210d(task);
}

HRESULT c_client::function_3a22d5(dword use_saved, void *event, s_machine_task **out)
{
	HRESULT result = 0;
	*out = 0;
	s_machine_task *task = (s_machine_task *)function_3c20f9(sizeof(s_machine_task), 0x2016);
	if (task == 0)
	{
		current->no_memory = 1;
		result = 0x80150008;
		goto done;
	}
	function_3b064a(task);
	task->run = &c_client::function_3a1e60;
	task->cleanup = &c_client::function_3a224d;
	task->event = event;
	task->result = 0;
	if (use_saved)
	{
		current->machine_cache = 1;
		if (machine.id != 0)
		{
			current->machine_cache = 2;
			task->state = 99;
			task->result = 0x1500f0;
		}
		else
			current->machine_cache = 3;
	}
	if (task->result == 0)
	{
		result = function_3a1544(0, event, &task->lookup);
		current->machine_lookup = 1;
		task->state = 6;
		function_3a1e60(task);
	}
	*out = task;
done:
	if (FAILED(result))
	{
		*out = 0;
		if (task != 0)
			function_3c210d(task);
	}
	return result;
}

HRESULT c_client::function_3a23e4(s_console_task *task)
{
	HRESULT result;
	int64 now;
	long again;
	do
	{
		again = 0;
		switch (task->state)
		{
		case 2:
			if (ticket_file_state == 1)
				break;
			if (ticket_file_state != 2 && ticket_file_state != 4)
			{
				task->state = 4;
				again = 1;
				break;
			}
			current->ticket_cache = 1;
			task->ticket = (s_ticket *)function_3c20f9(sizeof(s_ticket), 0x2014);
			if (task->ticket == 0)
			{
				current->no_memory = 1;
				task->result = 0x80150008;
				goto done;
			}
			task->ticket->machine_id = task->machine.id;
			{
				for (dword i = 0; i < user_count; i++)
					task->ticket->user_ids[i] = user_list[i]->id;
			}
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = 0x4b8;
			task->query.data = task->ticket->saved;
			task->query.key = task->ticket;
			if (SUCCEEDED(function_3c048b(ticket_file, &task->query)) && task->query.found)
			{
				function_3303f3(&now);
				if (task->ticket->end < now)
				{
					function_3c0540(ticket_file, &task->query);
					task->state = 4;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(function_3c0936(ticket_file, ticket_file_task, &task->query)) ? 4 : 3;
					again = 1;
				}
				else if (function_3a1308(task->ticket->key, task->ticket->digest))
				{
					s_ticket *ticket = task->ticket;
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->cache_only)
						{
							task->state = 4;
							again = 1;
						}
						else
						{
							task->ticket = 0;
							task->old_ticket = ticket;
							current->ticket_cache = 0;
							task->state = 5;
							again = 1;
						}
					}
					else if (task->cache_only)
					{
						current->ticket_cache = 2;
						task->cached = 1;
						task->result = 0x1500f0;
					}
					else
					{
						current->ticket_cache = 0;
						task->state = 5;
						again = 1;
					}
				}
				else
				{
					function_3c0540(ticket_file, &task->query);
					task->state = 4;
					again = 1;
				}
			}
			else
			{
				task->state = 4;
				again = 1;
			}
			break;
		case 3:
			result = function_3b065b(ticket_file_task);
			if (result == 0x1500f0)
			{
				if (function_3a1308(task->ticket->key, task->ticket->digest))
				{
					function_3303f3(&now);
					s_ticket *ticket = task->ticket;
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->cache_only)
						{
							task->state = 4;
							again = 1;
						}
						else
						{
							task->ticket = 0;
							task->old_ticket = ticket;
							current->ticket_cache = 0;
							task->state = 5;
							again = 1;
						}
					}
					else if (task->cache_only)
					{
						current->ticket_cache = 2;
						task->cached = 1;
						task->result = 0x1500f0;
						ticket_file_dirty = 1;
					}
					else
					{
						current->ticket_cache = 0;
						task->state = 5;
						again = 1;
					}
				}
				else
				{
					function_3c0540(ticket_file, &task->query);
					task->state = 4;
					again = 1;
				}
			}
			else if (FAILED(result))
			{
				task->state = 4;
				again = 1;
			}
			break;
		case 4:
			if (task->cache_only)
				current->ticket_cache = 3;
			else
				current->ticket_cache = 0;
		case 5:
			if (task->cache_only)
			{
				task->result = 0x80151916;
				goto done;
			}
			if (task->ticket != 0)
			{
				function_3c210d(task->ticket);
				task->ticket = 0;
			}
			if (user_count > 0)
			{
				result = function_3a1ad1(0, 0, user_list[task->user], task->event, &task->request);
				if (FAILED(result))
				{
					task->result = result;
					break;
				}
			}
			else
				again = 1;
			task->state = 7;
			break;
		case 7:
			if (task->request != 0)
			{
				result = function_3a174c(task->request);
				if (result == 0x1500f0)
				{
					function_3a0dcd(task->request, &task->ticket);
					function_3b0670(task->request);
					task->request = 0;
					task->user++;
					if (task->user < user_count)
					{
						result = function_3a1ad1(0, task->ticket, user_list[task->user], task->event, &task->request);
						if (FAILED(result))
						{
							task->result = result;
							goto done;
						}
						task->ticket = 0;
					}
				}
				else if (FAILED(result))
				{
					if (task->user > user_count && result == 0x80151908)
						result = 0x80151914;
					task->result = result;
					goto done;
				}
			}
			if (task->request == 0)
			{
				if (task->user == user_count)
				{
					result = function_3a1ad1(1, task->ticket, &task->machine, task->event, &task->request);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
					task->ticket = 0;
					task->user++;
				}
				else
				{
					task->state = 99;
					task->result = 0x1500f0;
					again = 1;
				}
			}
			break;
		case 99:
			if (task->result == 0x1500f0 && !task->cached && !task->saved &&
				(ticket_file_state == 2 || ticket_file_state == 4 || ticket_file_state == 6))
			{
				memcpy(&saved_ticket, task->ticket, sizeof(saved_ticket));
				function_3a11b9(saved_ticket.key, saved_ticket.digest);
				if (SUCCEEDED(function_3c10f5(ticket_file, ticket_file_task, &saved_ticket, saved_ticket.saved, 1)))
				{
					ticket_file_state = 3;
					ticket_file_dirty = 1;
				}
				task->saved = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = 99;
		if (FAILED(task->result) && !current->field_44 && task->old_ticket != 0)
		{
			current->ticket_cache = 2;
			if (task->ticket != 0)
			{
				function_3c210d(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->cached = 1;
			task->result = 0x1500f0;
		}
	}
	return task->result;
}

HRESULT c_client::function_3a2a72(const s_machine *machine, dword cache_only, void *event, s_console_task **out)
{
	HRESULT result;
	*out = 0;
	s_console_task *task = (s_console_task *)function_3c20f9(sizeof(s_console_task), 0x2017);
	if (task == 0)
	{
	current->no_memory = 1;
	result = 0x80150008;
	goto done;
	}
function_3b064a(task);
task->result = 0;
task->event = event;
task->state = 7;
task->run = &c_client::function_3a23e4;
task->cleanup = &c_client::function_3a0e21;
task->cache_only = cache_only;
task->machine = *machine;
task->state = 2;
function_3a23e4(task);
*out = task;
result = 0;
done:
if (FAILED(result))
{
*out = 0;
}
return result;
}

HRESULT c_client::function_3a2b04(s_services_task *task)
{
	byte data[0x5c0];
	dword size = sizeof(data);

	HRESULT result = function_3c4ad8(task->console_ticket, data, &size, task->ticket);
	if (FAILED(result))
	{
		current->no_memory = 1;
		result = 0x80150008;
	}
	else
	{
		s_address address;
		address.family = 2;
		address.address = task->addresses->list[task->attempt % task->addresses->count];
		address.port = 0x5800;
		s_buffer buffer;
		buffer.size = size;
		buffer.data = data;
		task->send.event = task->event;
		if (send_to(current->socket, &buffer, 1, &size, 0, &address, sizeof(address), &task->send, 0) == -1)
		{
			current->services_state = 4;
			current->error = function_3cd718();
			result = 0x8015190a;
		}
		else
		{
			current->services_state = 1;
			task->deadline = function_3314b0() + data_4653d4[task->attempt];
			function_3cf990(task->timer, task->event, data_4653d4[task->attempt]);
		}
	}
	return result;
}

HRESULT c_client::function_3a2c1d(s_services_task *task)
{
	HRESULT result;
	int64 now;

	if (task->lookup.server != 0)
	{
		task->lookup_result = function_3a1459(&task->lookup);
		if (task->lookup_result == 0x1500f0)
		{
			function_3a0da5(&task->lookup, &task->addresses);
			current->services_lookup = 2;
		}
	}
	long again;
	do
	{
		again = 0;
		switch (task->state)
		{
		case 2:
			if (services_file_state == 1)
				break;
			if (services_file_state != 2 && services_file_state != 4)
			{
				task->state = 4;
				again = 1;
				break;
			}
			current->services_cache = 1;
			memset(&task->query, 0, sizeof(task->query));
			task->query.data_size = 0x528;
			task->query.data = task->ticket->saved;
			task->query.key = task->ticket;
			if (SUCCEEDED(function_3c048b(services_file, &task->query)) && task->query.found)
			{
				function_3303f3(&now);
				if (task->ticket->end < now)
				{
					function_3c0540(services_file, &task->query);
					task->state = 4;
					again = 1;
				}
				else if (task->query.pending)
				{
					task->state = FAILED(function_3c0936(services_file, services_file_task, &task->query)) ? 4 : 3;
					again = 1;
				}
				else if (function_3a1308(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->cache_only)
						{
							task->state = 4;
							again = 1;
						}
						else
						{
							s_services_ticket *new_ticket = task->new_ticket;
							task->new_ticket = 0;
							task->old_ticket = ticket;
							task->ticket = new_ticket;
							current->services_cache = 0;
							task->state = 5;
							again = 1;
						}
					}
					else if (task->cache_only)
					{
						current->services_cache = 2;
						task->cached = 1;
						task->result = 0x1500f0;
					}
					else
					{
						current->services_cache = 0;
						task->state = 5;
						again = 1;
					}
				}
				else
				{
					function_3c0540(services_file, &task->query);
					task->state = 4;
					again = 1;
				}
			}
			else
			{
				task->state = 4;
				again = 1;
			}
			break;
		case 3:
			result = function_3b065b(services_file_task);
			if (result == 0x1500f0)
			{
				if (function_3a1308(task->ticket->key, task->ticket->digest))
				{
					s_services_ticket *ticket = task->ticket;
					if (now > ticket->start && (ticket->end - ticket->start) * 50 < (now - ticket->start) * 100)
					{
						if (task->cache_only)
						{
							task->state = 4;
							again = 1;
						}
						else
						{
							s_services_ticket *new_ticket = task->new_ticket;
							task->new_ticket = 0;
							task->old_ticket = ticket;
							task->ticket = new_ticket;
							current->services_cache = 0;
							task->state = 5;
							again = 1;
						}
					}
					else if (task->cache_only)
					{
						current->services_cache = 2;
						task->cached = 1;
						task->result = 0x1500f0;
						services_file_dirty = 1;
					}
					else
					{
						current->services_cache = 0;
						task->state = 5;
						again = 1;
					}
				}
				else
				{
					function_3c0540(services_file, &task->query);
					task->state = 4;
					again = 1;
				}
			}
			else if (FAILED(result))
			{
				task->state = 4;
				again = 1;
			}
			break;
		case 4:
			if (task->cache_only)
				current->services_cache = 3;
			else
				current->services_cache = 0;
		case 5:
			if (task->cache_only || task->console_ticket == 0)
			{
				task->result = 0x80151916;
				goto done;
			}
			if (FAILED(task->lookup_result))
			{
				current->services_lookup = 3;
				task->result = task->lookup_result;
				goto done;
			}
			else if (task->lookup_result == 0x1500f0)
			{
				if (task->buffer.size == 0)
				{
					task->buffer.data = task->reply;
					task->buffer.size = sizeof(task->reply);
					function_3c2507(current->socket, &task->buffer, 1, 0, task->event, &task->receive);
				}
				result = function_3a2b04(task);
				if (FAILED(result))
				{
					task->result = result;
					goto done;
				}
				result = function_3c248a(&task->receive, 0);
				if (FAILED(result))
				{
					current->services_state = 4;
					current->error = result;
					task->result = 0x8015190a;
					goto done;
				}
				task->state = 8;
			}
			break;
		case 8:
			result = function_3b065b(&task->receive);
			if (result == 0x1500f0)
			{
				dword size = 0;
				function_3c2282(&task->receive, &size, 0, 0);
				result = function_3c43f3(task->console_ticket, task->reply, size, task->ticket);
				if ((result & 0xffff) == 0x25)
				{
					if (task->refused < 2)
					{
						task->refused++;
						task->state = 5;
						again = 1;
						break;
					}
					current->services_state = 3;
					current->error = result;
					task->result = 0x8015190a;
					goto done;
				}
				else if (result == 0xc000006d)
				{
					result = function_3c248a(&task->receive, 0);
					if (FAILED(result))
					{
						current->services_state = 4;
						current->error = result;
						task->result = 0x8015190a;
						goto done;
					}
				}
				else if (result == 0xc000009a)
				{
					current->services_state = 6;
					task->result = 0x80150008;
				}
				else if (FAILED(result))
				{
					current->services_state = 3;
					current->error = result;
					if ((result & 0xffff) == 0x14 || (result & 0xffff) == 0x20 || (result & 0xffff) == 0x1f)
						task->result = 0x80151915;
					else
						task->result = 0x8015190a;
				}
				else if (FAILED(task->ticket->status))
				{
					current->services_state = 3;
					current->error = task->ticket->status;
					task->result = task->ticket->status;
				}
				else
				{
					current->services_state = 2;
					task->result = 0x1500f0;
					task->state = 99;
					again = 1;
					break;
				}
				goto done;
			}
			else if (FAILED(result))
			{
				current->services_state = 5;
				current->error = result;
				task->result = 0x8015190a;
				goto done;
			}
			else if (function_3314b0() >= task->deadline)
			{
				task->attempt++;
				if (task->attempt >= data_4653cc)
				{
					current->services_state = 7;
					task->result = 0x8015190b;
					goto done;
				}
				else
				{
					result = function_3a2b04(task);
					if (FAILED(result))
					{
						task->result = result;
						goto done;
					}
				}
			}
			break;
		case 99:
			if (task->result == 0x1500f0 && !task->cached && !task->saved &&
				(services_file_state == 2 || services_file_state == 4 || services_file_state == 6))
			{
				long incomplete = 0;
				dword i;
				if (task->ticket->count <= 12)
				{
					for (i = 0; i < task->ticket->count; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				else
				{
					for (i = 0; i < 16; i++)
						if (FAILED(task->ticket->results[i]))
							incomplete = 1;
				}
				if (!incomplete)
				{
					memcpy(&saved_services_ticket, task->ticket, sizeof(saved_services_ticket));
					function_3a11b9(saved_services_ticket.key, saved_services_ticket.digest);
					if (SUCCEEDED(function_3c10f5(services_file, services_file_task, &saved_services_ticket, saved_services_ticket.saved, 1)))
					{
						services_file_state = 3;
						services_file_dirty = 1;
					}
				}
				task->saved = 1;
			}
			break;
		}
	}
	while (again);
done:
	if (task->result != 0)
	{
		task->state = 99;
		if (FAILED(task->result) && !current->field_44 && task->old_ticket != 0)
		{
			current->services_cache = 2;
			if (task->ticket != 0)
			{
				function_3c210d(task->ticket);
				task->ticket = 0;
			}
			task->ticket = task->old_ticket;
			task->old_ticket = 0;
			task->cached = 1;
			task->result = 0x1500f0;
		}
	}
	return task->result;
}
