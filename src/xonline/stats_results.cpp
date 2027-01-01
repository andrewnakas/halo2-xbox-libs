// Online library: statistics of the players: the results of the tasks of stats_tasks.cpp: stats_write_get_result after writing,
// stats_read_get_result after reading. In front of them two helpers that other files use: a text as UTF-8, and the size of a column in the
// stream of changes (stats_changes.cpp).
// @flags /O1 /Oi
#include "xonline_lib.h"

// Writes a text as UTF-8 without a zero at the end, gives its length in bytes and returns the place after it. For a text that is empty, cannot
// be converted, or takes more than 65535 bytes the length is 0 and the result `out` itself, though the last one is written. Whether there is
// room at `out` is not checked.
// @retail 0x3ba6a3
byte *c_client::text_to_utf8(word *length, byte *out, const wchar *text)
{
	int size = lstrlenW(text);
	if (*text == 0)
		size = 0;
	else
	{
		int most = size * 3;
		if (most <= 0xffff)
			most = 0xffff;            // at least, not at most
		size = WideCharToMultiByte(CP_UTF8, 0, text, size, (char *)out, most, 0, 0);
		if (size == 0 || size > 0xffff)
			size = 0;
	}
	if (length != 0)
		*length = (word)size;
	return out + (word)size;
}

// Returns how many bytes a column takes in the stream of changes, with its number and the two tags. Returns 0 for a text, which cannot be
// there.
// @retail 0x3ba6ff
dword __stdcall online_stats_column_size(const s_stats_column *column)
{
	switch (column->type)
	{
	case _column_empty:
		return k_size_word + k_size_empty;
	case _column_dword:
		return k_size_word + k_size_dword;
	case _column_qword:
		return k_size_word + k_size_qword;
	case _column_double:
		return k_size_word + k_size_double;
	}
	return 0;
}

// Gives the result of writing statistics: that of the task. If it is k_stats_file_wanted, also the name of the file for the server (an
// s_file_name), and the users or teams that refer to it (records of 12 bytes) with their number; else these are 0. Both are in the task and
// are gone with it. Each of the three may be left out. Without a client it returns k_online_not_started and sets none of them.
// @retail 0x3ba7b3
HRESULT c_client::stats_write_get_result(s_stats_task *task, void **file, void **references, dword *count)
{
	void *name = 0;
	dword reference_count = 0;
	void *users = 0;
	if (this == 0)
		return k_online_not_started;
	if (task->result == k_stats_file_wanted)
	{
		s_file_report *report = &task->commit.report;
		reference_count = report->count;
		name = &task->file_name;
		users = report->name + report->name_length;
	}
	if (file != 0)
		*file = name;
	if (count != 0)
		*count = reference_count;
	if (references != 0)
		*references = users;
	return task->result;
}

// Copies the server's values into the title's columns and puts the text in the title's buffer of texts_size bytes.
// Rows must match the requested players and boards in order. Columns may arrive in any order. A repeated column ID writes to the same
// column again. The function does not check for missing IDs or bytes left after the requested rows.
//
// Returns k_online_unexpected for a different player or board or an unrequested column ID. Returns k_online_bad_reply for a short reply,
// an unknown type or a player name that does not fit. Returns E_FAIL if other text does not fit. Text that cannot be converted comes
// out empty. If the conversion into the buffer gives a different length from the first conversion, the result is k_online_unexpected.
// Otherwise the function returns 0 or the request error. Values copied before an error stay in place.
// @retail 0x3ba817
HRESULT c_client::stats_read_get_result(s_stats_task *task, dword count, s_stats_row *rows, dword texts_size, byte *texts)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	dword at = 0;
	byte *data = 0;
	dword texts_used = 0;
	dword size, status;
	qword done, total;
	result = web_request_get_results(&task->request, &data, &size, &done, &total, &status, 0);
	if (FAILED(result))
		goto done;
	result = 0;
	size = (dword)done;
	dword i;
	for (i = 0; i < count; i++)
	{
		// Check the next row against the player and board at the same position in the request.
		if (size - at < sizeof(s_stats_packed_row))
		{
			result = k_online_bad_reply;
			goto done;
		}
		s_stats_packed_row *row = (s_stats_packed_row *)(data + at);
		at += sizeof(s_stats_packed_row);
		if (rows[i].id != row->id || rows[i].board != row->board)
		{
			result = k_online_unexpected;
			goto done;
		}
		for (dword j = 0; j < rows[i].count; j++)
		{
			if (size - at < sizeof(s_stats_packed_column))
			{
				result = k_online_bad_reply;
				goto done;
			}
			s_stats_packed_column *packed = (s_stats_packed_column *)(data + at);
			at += sizeof(s_stats_packed_column);

			// Find the destination by column ID within this row.
			s_stats_column *column = 0;
			for (dword k = 0; k < rows[i].count; k++)
				if (rows[i].columns[k].id == packed->id)
				{
					column = &rows[i].columns[k];
					break;
				}
			if (column == 0)
			{
				result = k_online_unexpected;
				goto done;
			}
			if (packed->type >= k_column_type_count)
			{
				result = k_online_bad_reply;
				goto done;
			}

			// Fixed-size values go directly into the column. Both text formats use the caller's buffer below.
			column->type = packed->type;
			if (column->type != _column_text)
			{
				if (size - at < g_online_stats_type_sizes[packed->type])
				{
					result = k_online_bad_reply;
					goto done;
				}
				memcpy(&column->value, data + at, g_online_stats_type_sizes[packed->type]);
				at += g_online_stats_type_sizes[packed->type];
			}
			else if (column->id == k_column_id_name)
			{
				// A player name starts with a one-byte length in bytes. Its characters are already 16 bits wide.
				if (size - at < 1)
				{
					result = k_online_bad_reply;
					goto done;
				}
				dword length = data[at];
				at++;
				if (size - at < length)
				{
					result = k_online_bad_reply;
					goto done;
				}
				if (texts_size - texts_used < length + sizeof(wchar))
				{
					result = k_online_bad_reply;
					goto done;
				}
				column->text = (wchar *)(texts + texts_used);
				memcpy(texts + texts_used, data + at, length);
				*(wchar *)(texts + texts_used + length) = 0;
				texts_used += length + sizeof(wchar);
				at += length;
			}
			else
			{
				// Other text starts with a two-byte length in bytes. Measure the UTF-8 text before converting it.
				if (size - at < sizeof(word))
				{
					result = k_online_bad_reply;
					goto done;
				}
				dword length = *(word *)(data + at);
				at += sizeof(word);
				if (size - at < length)
				{
					result = k_online_bad_reply;
					goto done;
				}
				int wide = MultiByteToWideChar(CP_UTF8, 0, (char *)data + at, length, 0, 0);
				dword bytes = wide * sizeof(wchar);
				if (texts_size - texts_used < bytes + sizeof(wchar))
				{
					result = E_FAIL;
					goto done;
				}
				column->text = (wchar *)(texts + texts_used);
				if (MultiByteToWideChar(CP_UTF8, 0, (char *)data + at, length, (wchar *)(texts + texts_used), wide) != wide)
				{
					result = k_online_unexpected;
					goto done;
				}
				*(wchar *)(texts + texts_used + bytes) = 0;
				// As in the original the length of the texts is not tested exactly here. `texts_used` goes by the bytes in the
				// answer, not by the characters, so that a text that is not plain ASCII leaves a gap in the buffer.
				texts_used += length * sizeof(wchar) + sizeof(wchar);
				at += length;
			}
		}
	}
done:               // A mismatch or a short buffer stops the reply at the first affected row.
	return result;
}
