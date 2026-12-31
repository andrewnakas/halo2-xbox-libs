// The variables that src/xonline only declares: those that begin empty, and those that point to functions or to other variables. The texts and numbers come
// from the executable, see from_executable.c and records_from_executable.cpp. The keys and the start values of the ciphers, which the sources leave out on
// purpose, are not in this library: native/xonline/console/keys.cpp has made-up ones for the tests.
#include "xonline_lib.h"
#include "xonline_asn1.h"
#include "start_lists.h"

// ---- what begins empty

c_client *g_online_client;
long g_online_client_lock, g_online_messages_of_other_titles, g_online_messages_of_unknown_types;
int64 g_online_last_time;
dword g_online_time_step;
const char *g_online_storage_lookup_headers;
dword g_online_storage_lookup_headers_size;
extern const byte g_online_no_session[k_session_size] = { 0 };

// of src/xapilib/signatures.cpp, which is built into this library as well: online_signature_install puts its functions there
extern "C"
{
	void *(__stdcall *g_online_signature_begin_call)(unsigned long);
	unsigned long (__stdcall *g_online_signature_add_call)(void *, const void *, unsigned long);
	unsigned long (__stdcall *g_online_signature_end_call)(void *, void *);
}

// ---- the functions that the start of the program and the start of another title call: content_hash.cpp and title_launch.cpp

HRESULT __stdcall online_signature_install();
dword __stdcall online_launch_image(const char *path, s_launch_data *data, dword flags, dword type);
LINK_IN_C_INITIALIZER(g_online_signature_link, online_signature_install)
LINK_IN_LAUNCH_HOOK(g_online_launch_link, online_launch_image)

// ---- the steps of long tasks: by the number of the state the function that goes on

typedef s_method_pointer<c_client, HRESULT(s_walk_task *)> walk_state;         // as build.py writes it in folder_tasks.cpp

extern const walk_state g_online_folder_walk_steps[4] =
{
	&c_client::folder_walk_next,
	&c_client::folder_walk_run_folder_task,
	&c_client::folder_walk_run_file_task,
	&c_client::folder_walk_end,
};
extern install_callback const g_online_package_steps[] =
{
	&c_client::package_wait_servers,
	&c_client::package_look_for_cache,
	&c_client::package_resume,
	&c_client::package_old_deleted,
	&c_client::package_create_cache,
	&c_client::package_find_file,
	&c_client::package_check_installed,
	&c_client::package_wait,
	&c_client::package_receive_head,
	&c_client::package_wait_signature,
	&c_client::package_unpack,
	&c_client::package_open_file,
	&c_client::package_write_file,
	&c_client::package_save_progress,
	&c_client::package_file_folder_made,
	&c_client::package_check_file_list,
	&c_client::package_finish,
	&c_client::package_delete_cache,
	&c_client::package_wait_end,
};
extern files_callback const g_online_storage_upload_steps[17] =
{
	&c_client::storage_upload_list_files,
	&c_client::storage_upload_wait_before,
	&c_client::storage_upload_find_server,
	&c_client::storage_upload_wait_teams,
	&c_client::storage_upload_start_cabinet,
	&c_client::storage_upload_start_signatures,
	&c_client::storage_upload_next_file,
	&c_client::storage_upload_block_read,
	&c_client::storage_upload_block_written,
	&c_client::storage_upload_end_file,
	&c_client::storage_upload_last_written,
	&c_client::storage_upload_add_signatures,
	&c_client::storage_upload_end_cabinet,
	&c_client::storage_upload_send,
	&c_client::storage_upload_sending,
	&c_client::storage_upload_wait_after,
	&c_client::storage_upload_clean_up,
};
extern const request_step g_online_download_steps[] =
{
	(request_step)&c_client::web_download_wait_before,
	(request_step)&c_client::web_request_wait_delay,
	(request_step)&c_client::web_download_connected,
	(request_step)&c_client::web_download_sent,
	(request_step)&c_client::web_download_received,
	(request_step)&c_client::web_download_block_done,
	(request_step)&c_client::web_download_wait_after,
	(request_step)&c_client::web_download_close,
};
extern const request_step g_online_request_steps[] =
{
	(request_step)&c_client::web_request_wait_before,
	(request_step)&c_client::web_request_wait_delay,
	(request_step)&c_client::web_request_connected,
	(request_step)&c_client::web_request_send_block,
	(request_step)&c_client::web_request_block_sent,
	(request_step)&c_client::web_request_received,
	(request_step)&c_client::web_request_part_received,
	(request_step)&c_client::web_request_part_taken,
	(request_step)&c_client::web_request_wait_after,
	(request_step)&c_client::web_request_close,
};

// ---- the Kerberos messages: for each type of the public description (RFC 1510) the functions here that write and read it, and the size of its record. Of the
// others nothing here needs any

long __stdcall kerberos_write_credentials_part(s_encoder *to, dword tag, s_credentials_part *value);
long __stdcall kerberos_read_error(s_decoder *from, dword tag, s_kerberos_error *value);
long __stdcall kerberos_write_encrypted(s_encoder *to, dword tag, s_encrypted *value);
long __stdcall kerberos_read_encrypted(s_decoder *from, dword tag, s_encrypted *value);
long __stdcall kerberos_write_time_stamp(s_encoder *to, dword tag, s_time_stamp *value);
long __stdcall kerberos_write_wish(s_encoder *to, dword tag, s_wish *value);
long __stdcall kerberos_write_ticket(s_encoder *to, dword tag, s_kerberos_ticket *value);
long __stdcall kerberos_read_ticket(s_decoder *from, dword tag, s_kerberos_ticket *value);
long __stdcall kerberos_write_authenticator(s_encoder *to, dword tag, s_authenticator *value);
long __stdcall kerberos_write_application_request(s_encoder *to, dword tag, s_application_request *value);
long __stdcall kerberos_read_application_reply(s_decoder *from, dword tag, s_application_reply *value);
long __stdcall kerberos_read_application_reply_part(s_decoder *from, dword tag, s_application_reply_part *value);
long __stdcall kerberos_write_credentials(s_encoder *to, dword tag, s_credentials *value);
long __stdcall kerberos_write_ticket_list(s_encoder *to, dword tag, s_kerberos_ticket_list **value);
long __stdcall kerberos_write_request_body(s_encoder *to, dword tag, s_kerberos_request_body *value);
long __stdcall kerberos_read_as_reply(s_decoder *from, dword tag, s_kerberos_reply *value);
long __stdcall kerberos_read_tgs_reply(s_decoder *from, dword tag, s_kerberos_reply *value);
long __stdcall kerberos_read_as_reply_part(s_decoder *from, dword tag, s_kerberos_reply_part *value);
long __stdcall kerberos_read_tgs_reply_part(s_decoder *from, dword tag, s_kerberos_reply_part *value);
long __stdcall kerberos_write_as_request(s_encoder *to, dword tag, s_kerberos_request *value);
long __stdcall kerberos_write_tgs_request(s_encoder *to, dword tag, s_kerberos_request *value);

#define NONE(ROW) ROW(0, 0, 0)
#define KERBEROS_TYPES(ROW) \
	/* 0 to 3 */ NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) \
	/* 4: EncKrbCredPart */ ROW(kerberos_write_credentials_part, 0, sizeof(s_credentials_part)) \
	/* 5: k_type_error */ ROW(0, kerberos_read_error, sizeof(s_kerberos_error)) \
	/* 6: k_type_encrypted */ ROW(kerberos_write_encrypted, kerberos_read_encrypted, sizeof(s_encrypted)) \
	/* 7 to 8 */ NONE(ROW) NONE(ROW) \
	/* 9: k_type_time_stamp */ ROW(kerberos_write_time_stamp, 0, sizeof(s_time_stamp)) \
	/* 10 to 27 */ NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) \
		NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) NONE(ROW) \
		NONE(ROW) NONE(ROW) \
	/* 28: k_type_wish */ ROW(kerberos_write_wish, 0, sizeof(s_wish)) \
	/* 29: k_type_ticket */ ROW(kerberos_write_ticket, kerberos_read_ticket, sizeof(s_kerberos_ticket)) \
	/* 30 */ NONE(ROW) \
	/* 31: k_type_authenticator */ ROW(kerberos_write_authenticator, 0, sizeof(s_authenticator)) \
	/* 32: k_type_ap_req */ ROW(kerberos_write_application_request, 0, sizeof(s_application_request)) \
	/* 33: k_type_ap_rep */ ROW(0, kerberos_read_application_reply, sizeof(s_application_reply)) \
	/* 34: k_type_ap_rep_part */ ROW(0, kerberos_read_application_reply_part, sizeof(s_application_reply_part)) \
	/* 35 to 36 */ NONE(ROW) NONE(ROW) \
	/* 37: KRB-CRED */ ROW(kerberos_write_credentials, 0, sizeof(s_credentials)) \
	/* 38 to 40 */ NONE(ROW) NONE(ROW) NONE(ROW) \
	/* 41: k_type_ticket_list */ ROW(kerberos_write_ticket_list, 0, sizeof(s_kerberos_ticket_list)) \
	/* 42: k_type_request_body */ ROW(kerberos_write_request_body, 0, sizeof(s_kerberos_request_body)) \
	/* 43: k_type_as_rep */ ROW(0, kerberos_read_as_reply, sizeof(s_kerberos_reply)) \
	/* 44: k_type_tgs_rep */ ROW(0, kerberos_read_tgs_reply, sizeof(s_kerberos_reply)) \
	/* 45: k_type_as_rep_part */ ROW(0, kerberos_read_as_reply_part, sizeof(s_kerberos_reply_part)) \
	/* 46: k_type_tgs_rep_part */ ROW(0, kerberos_read_tgs_reply_part, sizeof(s_kerberos_reply_part)) \
	/* 47 */ NONE(ROW) \
	/* 48: k_type_as_req */ ROW(kerberos_write_as_request, 0, sizeof(s_kerberos_request)) \
	/* 49: k_type_tgs_req */ ROW(kerberos_write_tgs_request, 0, sizeof(s_kerberos_request)) \
	/* 50 */ NONE(ROW)
#define WRITER(writer, reader, size) (const void *)writer,
#define READER(writer, reader, size) (const void *)reader,
#define SIZE(writer, reader, size) size,
enum { k_kerberos_type_count = 51 };                             // the same as in kerberos_read.cpp
extern const void *const g_kerberos_writers[k_kerberos_type_count] = { KERBEROS_TYPES(WRITER) };
extern const void *const g_kerberos_readers[k_kerberos_type_count] = { KERBEROS_TYPES(READER) };
extern const release_type g_kerberos_releasers[k_kerberos_type_count] = { 0 };
extern const dword g_kerberos_type_sizes[k_kerberos_type_count] = { KERBEROS_TYPES(SIZE) };
