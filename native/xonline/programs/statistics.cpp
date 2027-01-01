// The programs about statistics: statistics writes rows of players on two boards, writes one for which the server then wants a file, and reads rows back.
// statistics_with_a_file sends such a file, too.
#include "made_up_service.h"
#include "signatures.h"

static const dword k_services[] = { k_service_stats, k_service_storage };
static const dword k_best_times = 1, k_wins = 2;       // the boards
static const qword k_one_and_a_half = 0x3ff8000000000000LL;          // as a double
static wchar g_name[] = { 'p', 'l', 'a', 'y', 'e', 'r', ' ', 'o', 'n', 'e', 0 };
static s_stats_task *g_task;      // of the present request

static s_stats_column column(word id, long type, qword value)
{
	s_stats_column made;
	memset(&made, 0, sizeof(made));
	made.id = id;
	made.type = type;
	made.value64 = value;
	return made;
}

static s_stats_column name_column()
{
	s_stats_column made = column(k_column_id_name, _column_text, 0);
	made.text = g_name;
	return made;
}

static s_stats_row row(qword player, dword board, dword count, s_stats_column *columns)
{
	s_stats_row made = { player, 0, board, count, columns };
	return made;
}

// Writes rows, once more if the server cannot, and notes the result, which has the name of a file if the server wants one for them.
static void write(dword count, s_stats_row *rows)
{
	for (long i = 0; i < 2 && g_task == 0; i++)
		if (FAILED(finish("XOnlineStatWrite", XOnlineStatWrite(count, rows, g_logon_event, &g_task), &g_task)))
			close_request(&g_task);
	if (g_task == 0)
		return;
	s_file_name *file;
	s_user_id *references;
	dword reference_count;
	note("XOnlineStatWriteGetResult: %x", XOnlineStatWriteGetResult(g_task, (void **)&file, (void **)&references, &reference_count));
	if (file != 0)
	{
		note("a file is wanted, of the kind %d", file->facility);
		note_bytes("its name", file->body, file->size);
		for (dword i = 0; i < reference_count; i++)
			note("it is for %x", (dword)references[i].id);
	}
	close_request(&g_task);
}

// Reads rows, whose columns have only their numbers, and notes what the server has put into them.
static void read(dword count, s_stats_row *rows)
{
	wchar texts[128];
	memset(texts, 0, sizeof(texts));
	if (FAILED(finish("XOnlineStatRead", XOnlineStatRead(count, rows, g_logon_event, &g_task), &g_task)))
	{
		close_request(&g_task);
		return;
	}
	note("XOnlineStatReadGetResult: %x", XOnlineStatReadGetResult(g_task, count, rows, sizeof(texts), (byte *)texts));
	for (dword i = 0; i < count; i++)
		for (dword j = 0; j < rows[i].count; j++)
		{
			const s_stats_column *one = &rows[i].columns[j];
			if (one->type == _column_text)
			{
				note("player %x, board %u, column %x: a text", (dword)rows[i].id, rows[i].board, one->id);
				note_bytes("it is", one->text, lstrlenW(one->text) * sizeof(wchar));
			}
			else
				note("player %x, board %u, column %x: type %d, %x %x", (dword)rows[i].id, rows[i].board, one->id, one->type, (dword)(one->value64 >> 32),
					one->value);
		}
	close_request(&g_task);
}

void statistics()
{
	if (start_signed_in(k_services, 2))
	{
		s_stats_column times[4] = { column(1, _column_dword, 77), column(2, _column_qword, 0x1234567801020304LL), column(3, _column_double, k_one_and_a_half),
			name_column() };
		s_stats_column wins[1] = { column(1, _column_dword, 5) };
		s_stats_row rows[2] = { row(k_player_one, k_best_times, 4, times), row(k_player_one, k_wins, 1, wins) };
		write(2, rows);

		s_stats_column record[1] = { column(7, _column_dword, 60) };               // for this one the server wants to have a file
		rows[0] = row(k_player_one, k_best_times, 1, record);
		write(1, rows);

		s_stats_column all[6] = { column(k_column_id_name, 0, 0), column(k_column_id_text, 0, 0), column(1, 0, 0), column(2, 0, 0), column(3, 0, 0),
			column(9, 0, 0) };
		s_stats_column some[2] = { column(1, 0, 0), column(k_column_id_name, 0, 0) };
		for (long i = 0; i < 2; i++)
		{
			rows[0] = row(k_player_one, k_best_times, 6, all);
			rows[1] = row(k_anna, k_wins, 2, some);
			read(2, rows);
		}
	}
	stop_signed_in();
}

// ---- a file that goes with a row

// The name of the file as a text, out of the record that the statistics server gave.
static const wchar *text_of(const s_file_name *file)
{
	static wchar text[k_storage_text_most];
	const s_storage_name *name = (const s_storage_name *)file->body;
	for (dword i = 0; i < name->length; i++)
		text[i] = (byte)file->body[sizeof(s_storage_name) + i];
	text[name->length] = 0;
	return text;
}

// Starts to send a folder under the name that the statistics server gave. XOnlineStorageUploadByServerPath cannot do it, because it writes a record of its
// own for the name; the one of the server brings a task along, which runs when the file is there and tells the statistics server. The steps are those of
// storage_upload_folder_start in src/xonline/storage_upload.cpp.
static HRESULT send_file(s_file_name *file, const char *directory, s_files_task **out)
{
	char path[0x200];
	dword size = sizeof(s_files_task) + sizeof(s_file_name) + k_storage_name_most + file->data_size;
	s_files_task *task = (s_files_task *)g_online.memory_allocate_cleared(size, 0x20ac);
	HRESULT result = g_online.storage_upload_init(task, g_online.storage_title_id, 0, file, directory, 0, g_logon_event);
	*out = task;
	if (FAILED(result))
		return result;
	g_online.task_init(&task->file_found);
	task->file_found.event = g_logon_event;
	task->file_found.run = &c_client::storage_upload_count_file;
	strcpy(task->path, task->directory);
	result = g_online.folder_walk_init(task->path, 0, sizeof(task->directory), 0, 0, &task->file_found, g_logon_event, &task->find);
	if (SUCCEEDED(result))
		result = g_online.storage_lookup_start(text_of(file), k_lookup_with_cache, k_from_own_heap, g_logon_event, &task->name_task);
	strcpy(path, directory);
	strcpy(path + strlen(path), k_signature_file);
	if (SUCCEEDED(result) && !(XcsCreateSignatureFile(path, directory)
		&& XcsSetSignatureFileInformationEx(g_online.storage_title_id, 0, 0, 0, k_content_has_options, path, 0)))
		result = E_FAIL;
	return result;
}

// Makes 22 folders of such files. The library leaves twenty of them, and a new one counts as well, so that three have to go. The last one gets the place on the
// disk of a file that was there before, so that the newest folder is the first one that a search finds.
enum { k_folder_count = 22 };
static char *folder_name(dword number)
{
	static char path[] = "t:\\$y\\old00";
	path[sizeof(path) - 3] = '0' + number / 10;
	path[sizeof(path) - 2] = '0' + number % 10;
	return path;
}

static void make_old_folders()
{
	disk_put_file("t:\\before", "", 0);
	disk_make_folder("t:\\$y");
	for (dword i = 0; i < k_folder_count; i++)
	{
		if (i == k_folder_count - 1)
			DeleteFileA("t:\\before");
		disk_make_folder(folder_name(i));
		Sleep(1000);
	}
}

static void note_old_folders()
{
	s_file_attributes attributes;
	for (dword i = 0; i < k_folder_count; i++)
		if (!GetFileAttributesExA(folder_name(i), 0, &attributes))
			note("gone: %s", folder_name(i));
}

// statistics_with_a_file: writes a row for which the server wants a file, sends the file, and installs it as another player would do it.
void statistics_with_a_file()
{
	static const dword k_services[] = { k_service_stats, k_service_storage, k_service_signatures };
	if (start_signed_in(k_services, 3))
	{
		s_stats_column record[1] = { column(7, _column_dword, 60) };
		s_stats_row rows[1] = { row(k_player_one, k_best_times, 1, record) };
		disk_make_folder("t:\\race");
		disk_put_file("t:\\race\\lap.txt", "a fast lap", 10);
		make_old_folders();
		if (finish("XOnlineStatWrite", XOnlineStatWrite(1, rows, g_logon_event, &g_task), &g_task) == k_stats_file_wanted)
		{
			s_file_name *file;
			s_files_task *upload = 0;
			s_install *download = 0;
			dword count;
			note("XOnlineStatWriteGetResult: %x", XOnlineStatWriteGetResult(g_task, (void **)&file, 0, &count));
			finish("the file", send_file(file, "t:\\race\\", &upload), &upload);
			close_request(&upload);
			finish("XOnlineStorageDownload", XOnlineStorageDownload(k_facility_limited, 0, text_of(file), 0, 0, g_logon_event, &download), &download);
			close_request(&download);
			note_old_folders();
		}
		close_request(&g_task);
	}
	stop_signed_in();
}
