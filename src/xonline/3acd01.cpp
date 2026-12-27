// Online library: sending one block of memory as a file, the progress of a transfer, the steps of the files task that start
// the cabinet and read the next file, and arbitration of matches: registration, its report and the messages they are built of.
// @flags /O1 /Oi
#include "xl.h"

typedef unsigned short wchar;

#pragma pack(push, 4)
union s_large { struct { dword low, high; }; qword value; };
struct s_find_data { dword attributes; dword created[2]; dword accessed[2]; dword written[2]; dword size_high; dword size; dword reserved[2]; char name[0x104]; char short_name[14]; };

extern "C"
{
	void *memcpy(void *, const void *, unsigned int);
	void *memset(void *, int, unsigned int);
	unsigned int strlen(const char *);
	char *strcpy(char *, const char *);
	char *strcat(char *, const char *);
	unsigned int __cdecl wcslen(const wchar *);
	dword __stdcall GetLastError();
	void *__stdcall CreateFileA(const char *, dword, dword, void *, dword, dword, void *);
	int __stdcall CloseHandle(void *);
	int __stdcall GetFileSizeEx(void *, s_large *);
	int __stdcall GetDiskFreeSpaceExA(const char *, qword *, qword *, qword *);
	int __stdcall WideCharToMultiByte(dword, dword, const wchar *, int, char *, int, const char *, long *);
	void *__stdcall XCalculateSignatureBegin(dword flags);
	dword __stdcall XCalculateSignatureUpdate(void *, const void *, dword);
	dword __stdcall XCalculateSignatureEnd(void *, void *);
}

struct __single_inheritance c_client;
struct s_user;

struct s_task                     // the head of every task
{
	HRESULT (c_client::*run)(void *);
	void (c_client::*cleanup)(void *);
	void *event;                  // 0x8
	long result;                  // 0xc: of a request; other tasks have their state here
};

struct s_file_name                // the server name of a file
{
	long facility;                // 0x0: whose storage: 3 a team, 4 the title, 5 a user
	const byte *before;           // 0x4: a task to wait for before the transfer; both point into data
	const byte *after;            // 0x8: a task that follows the transfer
	dword data_size;              // 0xc
	const byte *data;             // 0x10: the tasks that come with the name
	void *owner;                  // 0x14
	dword size;                   // 0x18
	byte body[4];                 // 0x1c: the name as the server gets it
};

struct s_sha { dword state[0x74 / 4]; };

struct s_transfer                 // an asynchronous read or write, 0x34 bytes
{
	byte unknown_00[0x1c];
	void *file;                   // 0x1c
	byte unknown_20[0x34 - 0x20];
};

struct s_cabinet                  // the head of a cabinet with its reserved part, 0x60 bytes
{
	dword signature;              // 0x0
	dword reserved_4;
	dword size;                   // 0x8
	dword reserved_c;
	dword files_offset;           // 0x10
	dword reserved_14;
	word version;                 // 0x18
	word folder_count;            // 0x1a
	word file_count;              // 0x1c
	word flags;                   // 0x1e
	word set;                     // 0x20
	word index;                   // 0x22
	word reserve;                 // 0x24
	byte folder_reserve;          // 0x26
	byte data_reserve;            // 0x27
	byte folders_hash[0x14];      // 0x28
	byte unknown_3c[8];
	byte files_hash[0x14];        // 0x44
	byte unknown_58[8];
};

struct s_folder                   // 0x24 bytes
{
	dword offset;                 // 0x0
	word block_count;             // 0x4
	word compression;             // 0x6
	byte hash[0x14];              // 0x8
	byte unknown_1c[8];
};

struct s_find                     // the task that lists the files, 0x378 bytes
{
	s_task task;                  // 0x0
	byte unknown_10[4];
	const char *path;             // 0x14: the folder of the found file
	dword path_length;            // 0x18
	byte unknown_1c[0x2c - 0x1c];
	s_find_data found;            // 0x2c
	byte unknown_16c[0x378 - 0x16c];
};

struct s_file_callback { HRESULT (c_client::*run)(s_file_callback *); void *cleanup; void *event; };

struct s_stream                   // how the request gets its body
{
	void (*more)();
	void (*received)();
	void (*notify)();
	dword close;                  // 0xc
	dword before;                 // 0x10: tasks to wait for before the start, before each block, at the end
	void *block;                  // 0x14
	dword after;                  // 0x18
};

struct s_wait_task { void (*run)(); void *unknown_04; void *event; dword state; };

struct s_upload                   // the web request that sends a file, 0x150 bytes
{
	s_task task;                  // 0x0
	dword final;                  // 0x10
	dword unknown_14;
	dword flags;                  // 0x18
	dword timeout;                // 0x1c
	dword unknown_20;
	dword method;                 // 0x24
	dword delay;                  // 0x28: milliseconds to wait before the request
	dword call_number;            // 0x2c
	byte address[0x58 - 0x30];    // 0x30: service, address and port of the server
	void *file;                   // 0x58
	byte unknown_5c[0xb0 - 0x5c];
	byte *buffer;                 // 0xb0
	dword buffer_size;            // 0xb4
	byte unknown_b8[0xd0 - 0xb8];
	qword receive_size;           // 0xd0
	qword received;               // 0xd8
	qword sent;                   // 0xe0
	int64 size;                   // 0xe8
	byte unknown_f0[0x104 - 0xf0];
	s_stream stream;              // 0x104
	byte unknown_120[8];
	long pooled;                  // 0x128
	byte unknown_12c[0x140 - 0x12c];
	s_wait_task wait;             // 0x140
};

struct s_files_task;
typedef HRESULT (c_client::*files_callback)(s_files_task *);

struct s_files_task               // 0x21f58 bytes, then the name
{
	files_callback run;           // 0x0
	void (c_client::*cleanup)(s_files_task *);
	void *event;                  // 0x8
	long state;                   // 0xc
	HRESULT result;               // 0x10
	dword title_id;               // 0x14
	dword flags;                  // 0x18: see FILES_WAIT
	long user;                    // 0x1c
	s_file_name name;             // 0x20
	byte unknown_40[0x58 - 0x40];
	word name_length;             // 0x58
	byte unknown_5a[0x1d4 - 0x5a];
	long step;                    // 0x1d4: STEP_..
	dword packed_size;            // 0x1d8: size of the files with the heads of their blocks; later the size of the cabinet so far
	dword written;                // 0x1dc: bytes that are written to the cabinet, for the progress
	dword disk_size;              // 0x1e0: the files in clusters of 16 KB
	dword files_size;             // 0x1e4
	dword signature_size;         // 0x1e8: of the signature file
	dword packed_signature_size;  // 0x1ec: with the heads of its blocks
	dword folder_count;           // 0x1f0
	dword file_count;             // 0x1f4
	dword unknown_1f8;
	dword folder;                 // 0x1fc
	dword file_index;             // 0x200
	dword names_offset;           // 0x204: of the current file in names
	dword names_size;             // 0x208
	dword relative_names_size;    // 0x20c: the names without the directory
	dword folder_size;            // 0x210: bytes of the files that are in the folder already
	dword unknown_214;
	dword file_size;              // 0x218
	dword output_used;            // 0x21c
	s_large file_position;        // 0x220: where the current file is read
	s_large entries_position;     // 0x228: where the next entry of a file goes in the cabinet
	s_large write_position;       // 0x230: where the next blocks go
	void *cabinet_file;           // 0x238: a second handle for what is written at once
	s_cabinet cabinet;            // 0x23c
	s_folder folders[100];        // 0x29c: the first has the signature file, the second the files
	s_find find;                  // 0x10ac
	s_file_callback file_found;   // 0x1424: called for each file of the list
	s_sha file_sha;               // 0x1430
	s_sha folder_sha;             // 0x14a4
	s_sha files_sha;              // 0x1518
	s_transfer read;              // 0x158c
	s_transfer write;             // 0x15c0
	byte input[0x8000];           // 0x15f4
	byte output[0x8400];          // 0x95f4
	char names[0x10000];          // 0x119f4: the paths of the files; at the end the hash of the signature
	char directory[0x200];        // 0x219f4
	char path[0x204];             // 0x21bf4
	s_upload upload;              // 0x21df8
	void *name_task;              // 0x21f48: finds the server
	void *teams_task;             // 0x21f4c: asks for the teams of the user
	byte unknown_21f50[8];
	byte extra[4];                // 0x21f58
};


struct s_block_task               // a transfer that sends one block, 0x1314 bytes (0x1368 for a team)
{
	s_upload upload;              // 0x0
	byte range[0x17c - 0x150];    // 0x150: the task that finds the server and adds the teams of the user
	byte body[0x1000];            // 0x17c: the buffer of the request
	byte name[0x198];             // 0x117c: the name of the file as the server gets it
};

#pragma pack(push, 2)
struct s_commit_task              // 0x418 bytes: tells the statistics server that the file is in place
{
	void (*run)();
	void (*cleanup)();
	void *event;                  // 0x8
	dword state;                  // 0xc
	dword unknown_10;             // 0x10: the request
	dword size;                   // 0x14: of what is sent, from title_id on
	dword title_id;               // 0x18
	dword packed_size;            // 0x1c: this and the next are filled in after the upload
	dword disk_size;              // 0x20
	word name_length;             // 0x24
	word count;                   // 0x26: records of 12 bytes behind the name
	char name[0x418 - 0x28];      // 0x28, then the records
};
#pragma pack(pop)

struct s_stats_task               // statistics that were written, and the name of the file that has to follow
{
	byte unknown_000[8];
	void *event;                  // 0x8
	byte unknown_00c[0x188 - 0xc];
	s_commit_task commit;         // 0x188
	dword file_facility;          // 0x5a0: from here on an s_file_name
	dword file_before;            // 0x5a4
	s_commit_task *file_after;    // 0x5a8
	dword file_data_size;         // 0x5ac
	s_commit_task *file_data;     // 0x5b0
	dword file_owner;             // 0x5b4
	dword file_size;              // 0x5b8
	byte name[0x1c];              // 0x5bc
	word name_length;             // 0x5d8
	char text[2];                 // 0x5da
};

struct s_user_id { qword id; dword flags; };

struct s_address { dword flags; dword service; dword address; word port; word unknown_0e; };

struct s_request                  // the web request inside a task
{
	byte unknown_00[0xc];
	HRESULT result;
	byte unknown_10[8];
	dword flags;                  // 0x18
	byte unknown_1c[0x30 - 0x1c];
	dword address[3];             // 0x30: service, address, port
	byte unknown_3c[0xb8 - 0x3c];
	dword status;                 // 0xb8: of HTTP
	byte unknown_bc[0x150 - 0xbc];
};

struct s_arbitration_task         // then the message, then the room for the answer
{
	HRESULT (c_client::*run)(s_arbitration_task *);
	void (c_client::*cleanup)(s_arbitration_task *);
	void *event;                  // 0x8
	long state;                   // 0xc: 0 running, 1 finished
	s_request request;            // 0x10: a web request, or the task of the datagrams
	long request_open;            // 0x160
	long datagram_open;           // 0x164
	void *teams_task;             // 0x168: asks for the teams of the users
	dword datagram_size;          // 0x16c: what is sent of the message if it has to go by datagram
	word *body_flags;             // 0x170
	word datagram_flags;          // 0x174: the flags for that case
	word unknown_176;
	byte data[4];                 // 0x178
};
typedef HRESULT (c_client::*arbitration_callback)(s_arbitration_task *);

struct s_round_id { qword session; qword round; };

struct s_machine { byte unknown_00[0x24]; };   // the address of a console

struct s_group                    // machines and users that are reported, with a text
{
	const char *text;             // 0x0
	byte machine_count;           // 0x4
	const s_machine *machines;    // 0x8
	byte user_count;              // 0xc
	const s_user_id *users;       // 0x10
};

struct s_groups                   // what a report says besides the statistics
{
	byte machine_count;           // 0x0
	const s_machine *machines;    // 0x4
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

struct s_user { qword id; dword flags; byte unknown_0c[0x70 - 0xc]; };

struct c_client
{
	long references;              // 0x0
	dword title_id;               // 0x4

	HRESULT function_3acd01(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out);
	HRESULT function_3acec8(void *task, dword *percent, qword *out_done, qword *out_total);
	HRESULT function_3ad01c(s_stats_task *task, const byte *answer, long);
	HRESULT function_3ad1b1(s_files_task *task);
	HRESULT function_3ad491(s_files_task *task);
	int function_3ad6ed(const s_group *group);
	HRESULT function_3ad723(s_address *address, qword session);
	void function_3ad75c(s_arbitration_task *task);
	HRESULT function_3ad7c0(s_arbitration_task *task);
	HRESULT function_3ad8da(s_arbitration_task *task);
	HRESULT function_3ad95a(s_arbitration_task *task);
	HRESULT function_3adac5(qword *round);
	byte *function_3adaea(byte count, const s_machine *machines, byte *out);
	byte *function_3adb18(const s_group *group, byte *out);
	HRESULT function_3adbb2(dword body_size, dword reply_size, arbitration_callback run, void *event, s_arbitration_task **out, void **body, void **reply);
	HRESULT function_3adc57(const s_round_id *id, word seconds, dword flags, void *event, s_arbitration_task **out);
	HRESULT function_3adde5(const s_round_id *id, word seconds, void *event, s_arbitration_task **out);
	HRESULT function_3adf1f(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups, dword data_size, const void *data, dword flags, void *event, s_arbitration_task **out);

	HRESULT function_3a38b7(long service, void *);
	HRESULT function_3ab708(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes);
	HRESULT function_3ac7cb(s_files_task *task);
	HRESULT function_3aca10(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out);
	HRESULT function_3afd37(long, void *event, s_request *, byte *out, dword *size, void **task);
	void function_3b064a(void *task);
	HRESULT function_3b065b(void *task);
	void function_3b0670(void *task);
	HRESULT function_3b9174(void *task);
	HRESULT function_3b93a3(void *task, dword *percent, qword *done, qword *total);
	HRESULT function_3b99cd(void *task);
	HRESULT function_3b9cc5(void *task, dword *percent, qword *done, qword *total);
	HRESULT function_3b9d63(s_request *, void *data, dword *size, qword *, qword *, dword *status, long);
	HRESULT function_3ba40f(long, long, const char *url, void *reply, dword reply_size, long, long, void *request, dword request_size, dword timeout, void *event, s_request *, const s_address *, void *before);
	HRESULT function_3bad83(const char *name, dword change_count, const void *changes, dword *size, dword *);
	HRESULT function_3badc9(dword title_id, dword change_count, const void *changes, byte *out, dword size);
	dword function_3cf9a6();
	HRESULT function_3c1515(dword service, const char *path, dword address, void *out, dword *size, const char *headers, dword headers_size, qword content, dword flags);
	void function_3c1f83(void *request);
	void *function_3c209b(dword size, dword tag);
	void *function_3c20a0(dword size, dword tag);
	void function_3c20d2(void *, dword tag);
	void function_3c20d7(void *);
	void *function_3c20f9(dword size, dword tag);
	void function_3c210d(void *);
	HRESULT function_3c2195(s_transfer *transfer, long read);
	void function_3c21f5(void *file, void *data, dword size, s_large position, void *event, s_transfer *transfer);
	HRESULT function_3c65f4(s_request *, void *, dword *);
	HRESULT function_3c6669(long, const void *body, dword size, void *reply, dword reply_size, long tries, dword timeout, void *event, s_request *, const s_address *, long);
	void function_3c6891(s_request *, long);
	HRESULT function_3c690d(s_request *);
	HRESULT function_3c7292(const byte *name, dword *size);
	HRESULT function_3c7394(long facility, long, long user, const char *name, long, long, dword, dword, qword *time, const byte *hash, byte *out, dword *size);
	HRESULT function_3c7b28(long facility, long user, void *task, const wchar *name, const byte *file, dword file_size, dword space, long, const char *url, byte *body, dword body_size, const void *data, dword size, dword flags, dword timeout, void *event, void *range, void (*)(), void (*)(), long);
};

extern c_client *data_48480c;
extern const char *data_465480, *data_465484, *data_465488;

void __stdcall function_2d6f84(s_sha *sha, void *hash);
void __stdcall function_2d6f8a(s_sha *sha, const void *data, dword size);
void __stdcall function_2d6f90(s_sha *sha);
HRESULT __stdcall function_3ab708(s_files_task *task, dword offset, const char *name, dword size, word folder, word attributes);
void function_3bb3f8();
void function_3bb495();
void function_3c77a3();
void function_3c791a();
long __stdcall function_3cd0c0(void *out, dword size);
long __stdcall function_3cd11a(const s_machine *machine, void *id);

#define ONLINE_DONE              0x1500f0     // the task is finished
#define ONLINE_NOT_STARTED       0x80150005   // the library is not started
#define ONLINE_MALFORMED         0x80150007   // an answer or a head that cannot be read
#define ARBITRATION_TIMED_OUT    0x8015b101   // no answer to the datagrams
#define STORAGE_BAD_NAME         0x8015c005   // the record of the name is damaged
#define STORAGE_BAD_TEXT         0x8015c008   // the text of the name cannot be converted
#define STATS_FILE_WANTED        0x159203     // the statistics are written, a file has to follow
#define E_FAIL                   0x80004005
#define E_OUTOFMEMORY            0x8007000e
#define E_INVALIDARG             0x80070057
#define E_DISK_FULL              0x80070070   // ERROR_DISK_FULL
#define E_FILE_INVALID           0x800703ee   // ERROR_FILE_INVALID
#define E_TIMED_OUT              0x8007274c   // WSAETIMEDOUT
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

HRESULT c_client::function_3acd01(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	HRESULT result;
	long team = facility == FACILITY_TEAM;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	long pooled = (flags >> 30) & 1;      // from the heap of the library itself
	dword length = 0x1314;
	if (team)
		length = 0x1368;
	s_block_task *task = (s_block_task *)(pooled ? function_3c20f9(length, 0x20a8) : function_3c20a0(length, 0x20a8));
	byte *volatile body;                 // volatile only for the compiler
	byte *next = task->body;
	body = next;
	byte *file = next + 0x1000;
	task->upload.pooled = pooled;
	result = function_3a38b7(15, task->upload.address);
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
		result = function_3c7394(facility, 1, user, text, 0, 1, size, size, &time, hash, file, &length);
		if (FAILED(result))
			goto failed;
		dword space = 0x198;
		if (team)
			space += 0x54;
		void *range = task->range;
		result = function_3c7b28(facility, user, task, name, file, length, space, 0, "/stfd/writefile.ashx", body, 0x1000, data, size, flags, 60000, event, range, function_3c77a3, function_3c791a, 0);
		if (FAILED(result))
			goto failed;
		*out = task;
		goto done;
	}
	else
		result = E_FAIL;
failed:
	if (pooled)
		function_3c210d(task);
	else
		function_3c20d7(task);
done:
	return result;
}

HRESULT c_client::function_3acec8(void *task, dword *percent, qword *out_done, qword *out_total)
{
	HRESULT result;
	qword done, total;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_files_task *files = (s_files_task *)task;
	s_upload *upload = (s_upload *)task;
	if (files->run == (files_callback)&c_client::function_3b9174)
		result = function_3b93a3(task, percent, &done, &total);
	else if (files->run == &c_client::function_3ac7cb)
	{
		result = function_3b9cc5(&files->upload, percent, &done, &total);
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
	else if (files->run == (files_callback)&c_client::function_3b99cd)
	{
		result = function_3b9cc5(task, percent, &done, &total);
		done += upload->received;
		total += upload->receive_size;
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

HRESULT c_client::function_3ad01c(s_stats_task *task, const byte *answer, long)
{
	dword size = 0x198;
	function_3c7292(answer, &size);
	s_commit_task *commit = &task->commit;
	memcpy(task->name, answer, size);
	task->file_size = size;
	task->file_facility = 1;
	task->file_data = commit;
	task->file_data_size = sizeof(s_commit_task);
	task->file_before = 0;
	task->file_after = commit;
	task->file_owner = 0;
	function_3b064a(commit);
	answer += size;
	commit->run = function_3bb3f8;
	commit->cleanup = function_3bb495;
	commit->event = task->event;
	commit->state = 0;
	commit->title_id = title_id;
	commit->packed_size = 0;
	commit->disk_size = 0;
	commit->name_length = task->name_length;
	commit->count = *(word *)answer;
	answer += 2;
	if (commit->count > 20)
		return STORAGE_BAD_NAME;
	if (commit->name_length > 0x100)
		return STORAGE_BAD_TEXT;
	strcpy(commit->name, task->text);
	size = commit->count * sizeof(s_user_id);
	memcpy(commit->name + commit->name_length, answer, size);
	commit->size = commit->name_length + size + 0x10;
	return STATS_FILE_WANTED;
}

HRESULT __stdcall function_3ad149(long facility, dword user, const wchar *name, qword time, const char *directory, dword flags, void *event, void **out)
{
	return data_48480c->function_3aca10(facility, user, name, time, directory, flags, event, out);
}

HRESULT __stdcall function_3ad176(long facility, dword user, const wchar *name, qword time, const void *data, dword size, dword flags, void *event, void **out)
{
	return data_48480c->function_3acd01(facility, user, name, time, data, size, flags, event, out);
}

HRESULT __stdcall function_3ad1a6(void *task, dword *percent, qword *done, qword *total)
{
	return data_48480c->function_3acec8(task, percent, done, total);
}

HRESULT c_client::function_3ad1b1(s_files_task *task)
{
	HRESULT result;
	task->file_count++;
	s_cabinet *cabinet = &task->cabinet;
	task->folder_count = 2;
	cabinet->signature = 'FCSM';
	cabinet->reserved_4 = 0;
	cabinet->reserved_c = 0;
	cabinet->files_offset = task->folder_count * sizeof(s_folder) + 0x180;
	cabinet->reserved_14 = 0;
	cabinet->version = 0x103;
	cabinet->folder_count = (word)task->folder_count;
	cabinet->file_count = (word)task->file_count;
	cabinet->flags = 4;
	cabinet->set = 0;
	cabinet->index = 0;
	cabinet->reserve = 0x158;
	cabinet->folder_reserve = 0x1c;
	cabinet->data_reserve = 0;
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
	task->folders[0].compression = 0;
	task->folders[1].offset = task->write_position.low;
	task->folder_size = 0;
	task->output_used = 0;
	task->folders[1].block_count = 0;
	task->folders[1].compression = 0;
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
	result = ::function_3ab708(task, 0, "contentmeta.xbx", task->signature_size, 0, 0);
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

HRESULT c_client::function_3ad491(s_files_task *task)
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
		result = ::function_3ab708(task, task->folder_size, task->names + task->names_offset + strlen(task->directory), task->file_size, (word)task->folder, 0);
		if (FAILED(result))
			goto failed;
		function_3c21f5(task->read.file, task->input, 0x8000, task->file_position, task->event, &task->read);
		result = function_3c2195(&task->read, 1);
		if (FAILED(result))
			goto failed;
		task->flags |= FILES_WAIT;
		task->step = STEP_READ;
		goto done;
	}
	else
	{
		function_2d6f84(&task->folder_sha, task->folders[task->folder].hash);
		memset(task->folders[task->folder].unknown_1c, 0, sizeof(task->folders[0].unknown_1c));
		task->folder++;
		if (task->output_used != 0)
		{
			function_3c21f5(task->write.file, task->output, (task->output_used + 0x1ff) & ~0x1ff, task->write_position, task->event, &task->write);
			result = function_3c2195(&task->write, 0);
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

int c_client::function_3ad6ed(const s_group *group)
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

HRESULT c_client::function_3ad723(s_address *address, qword session)
{
	memset(address, 0, sizeof(*address));
	HRESULT result = function_3a38b7(16, &address->service);
	if (SUCCEEDED(result))
	{
		address->port += (word)(session % 120);
		result = 0;
	}
	return result;
}

void c_client::function_3ad75c(s_arbitration_task *task)
{
	if (task->request_open)
	{
		function_3c1f83(&task->request);
		task->request_open = 0;
	}
	if (task->datagram_open)
	{
		function_3c6891(&task->request, 1);
		task->datagram_open = 0;
	}
	if (task->teams_task != 0)
	{
		function_3b0670(task->teams_task);
		task->teams_task = 0;
	}
	function_3c20d2(task, 0x9b);
}

HRESULT c_client::function_3ad7c0(s_arbitration_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = function_3b065b(&task->request);
		if (result == 0)
			return 0;
		if (SUCCEEDED(result))
		{
			byte *data;
			dword size;
			qword start, end;
			dword status;
			result = function_3b9d63(&task->request, &data, &size, &start, &end, &status, 0);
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
				result = ONLINE_MALFORMED;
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

HRESULT c_client::function_3ad8da(s_arbitration_task *task)
{
	HRESULT result;
	switch (task->state)
	{
	case 0:
		result = function_3c690d(&task->request);
		if (result == 0)
			break;
		if (FAILED(result))
		{
			if (result == E_TIMED_OUT)
				result = ARBITRATION_TIMED_OUT;
		}
		else
		{
			byte *data;
			dword size;
			function_3c65f4(&task->request, &data, &size);
			result = ONLINE_DONE;
		}
		function_3c6891(&task->request, 1);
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

HRESULT c_client::function_3ad95a(s_arbitration_task *task)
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
			result = function_3b065b(&task->request);
			if (result == 0)
				break;
			if (SUCCEEDED(result))
				result = function_3b9d63(&task->request, &data, &size, &start, &end, &status, 0);
			else
				status = task->request.status;
			if (FAILED(result) && status == 0)
			{
				struct { dword flags; dword address[3]; } address;
				address.flags = task->request.flags;
				memcpy(address.address, task->request.address, sizeof(address.address));
				function_3c1f83(&task->request);
				task->request_open = 0;
				memset(&task->request, 0, sizeof(task->request));
				*task->body_flags = task->datagram_flags;
				byte *body = task->data;
				byte *reply = body + task->datagram_size;
				result = function_3c6669(2, body, task->datagram_size, reply, 0x3ac8, 3, 1000, task->event, &task->request, (s_address *)&address, 0);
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
			result = function_3c690d(&task->request);
			if (result == 0)
				break;
			if (FAILED(result))
			{
				if (result == E_TIMED_OUT)
					result = ARBITRATION_TIMED_OUT;
			}
			else
				result = function_3c65f4(&task->request, &data, &length);
		}
		if (task->datagram_open)
		{
			function_3c6891(&task->request, 1);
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

HRESULT c_client::function_3adac5(qword *round)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	do
		function_3cd0c0(round, sizeof(*round));
	while (*round == 0);
	return 0;
}

byte *c_client::function_3adaea(byte count, const s_machine *machines, byte *out)
{
	const s_machine *machine = machines;
	for (byte i = 0; i < count; i++)
	{
		function_3cd11a(machine, out);
		out += sizeof(qword);
		machine++;
	}
	return out;
}

byte *c_client::function_3adb18(const s_group *group, byte *out)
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
	out = function_3adaea(group->machine_count, group->machines, out);
	*out++ = group->user_count;
	for (byte i = 0; i < group->user_count; i++)
	{
		*(qword *)out = group->users[i].id;
		out += sizeof(qword);
	}
	return out;
}

HRESULT c_client::function_3adbb2(dword body_size, dword reply_size, arbitration_callback run, void *event, s_arbitration_task **out, void **body, void **reply)
{
	*out = (s_arbitration_task *)function_3c209b(body_size + reply_size + 0x178, 0x9b);
	if (*out == 0)
		return E_OUTOFMEMORY;
	function_3b064a(*out);
	(*out)->run = run;
	(*out)->cleanup = &c_client::function_3ad75c;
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

HRESULT __stdcall function_3adc4c(qword *round)
{
	return data_48480c->function_3adac5(round);
}

HRESULT c_client::function_3adc57(const s_round_id *id, word seconds, dword flags, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	*out = 0;
	s_arbitration_task *task = 0;
	void *reply;
	dword left;
	s_address address;
	s_arbitration_body *body;
	dword size = 0x1a;
	dword with_teams = flags & REGISTER_TEAMS;
	if (with_teams)
		size = 0x170;
	HRESULT result = function_3ad723(&address, id->session);
	if (SUCCEEDED(result))
	{
		result = function_3adbb2(size, 0x3ac8, &c_client::function_3ad7c0, event, &task, (void **)&body, &reply);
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
				result = function_3afd37(15, event, &task->request, body->teams, &left, &task->teams_task);
				if (FAILED(result))
					goto done;
				size = left + 0x1a;
			}
			result = function_3ba40f(16, 0, data_465480, reply, 0x3ac8, 0, 0, body, size, 30000, task->event, &task->request, &address, task->teams_task);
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
			function_3ad75c(task);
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

HRESULT c_client::function_3adde5(const s_round_id *id, word seconds, void *event, s_arbitration_task **out)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_arbitration_task *task = 0;
	byte *start;
	void *reply;
	s_address address;
	HRESULT result = function_3ad723(&address, id->session);
	if (SUCCEEDED(result))
	{
		dword size = 0x11a;
		result = function_3adbb2(size, 0x100, &c_client::function_3ad8da, event, &task, (void **)&start, &reply);
		if (SUCCEEDED(result))
		{
			result = function_3c1515(16, data_465484, address.address, start, &size, 0, 0, large(0x1a, 0), address.flags);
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
				result = function_3c6669(1, start, size, reply, 0x100, 3, 1000, task->event, &task->request, &address, 0);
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
			function_3ad75c(task);
	}
	return result;
}

HRESULT c_client::function_3adf1f(const s_round_id *id, dword change_count, const void *changes, const s_groups *groups, dword data_size, const void *data, dword flags, void *event, s_arbitration_task **out)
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
			part = function_3ad6ed(groups->group_8);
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
			part = function_3ad6ed(groups->group_c);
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
			part = function_3ad6ed(groups->group_10);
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
		result = function_3bad83("XOnlineArbitrationReport", change_count, changes, &changes_size, &unused);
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
	s_address address;
	result = function_3ad723(&address, id->session);
	if (FAILED(result))
		goto done;
	byte *start;
	void *reply;
	result = function_3adbb2(size + 0x100, 0x3ac8, &c_client::function_3ad95a, event, &task, (void **)&start, &reply);
	if (FAILED(result))
		goto done;
	task->request.status = 0;
	head_size = 0x100;
	result = function_3c1515(16, data_465488, address.address, start, &head_size, 0, 0, datagram_size, address.flags);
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
			next = function_3adaea(groups->machine_count, groups->machines, next);
		}
		if (groups->group_8 != 0)
			next = function_3adb18(groups->group_8, next);
		if (groups->group_c != 0)
			next = function_3adb18(groups->group_c, next);
		if (groups->group_10 != 0)
			next = function_3adb18(groups->group_10, next);
	}
	if (change_count > 0)
	{
		*(dword *)next = changes_size;
		next += 4;
		function_3badc9(title_id, change_count, changes, next, changes_size);
		next += changes_size;
	}
	if (data_size > 0)
	{
		*(dword *)next = data_size;
		next += 4;
		memcpy(next, data, data_size);
	}
	result = function_3ba40f(16, 2, data_465488, reply, 0x3ac8, 0, 0, body, size, 30000, task->event, &task->request, &address, 0);
	if (FAILED(result))
	{
		memset(&task->request, 0, sizeof(task->request));
		*task->body_flags = task->datagram_flags;
		result = function_3c6669(2, start, task->datagram_size, reply, 0x3ac8, 3, 1000, task->event, &task->request, &address, 0);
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
		function_3ad75c(task);
	return result;
}
#pragma pack(pop)
