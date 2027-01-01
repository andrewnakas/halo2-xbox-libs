// Online library: tasks that make or delete a folder, find files, or walk through a tree of folders. Two kinds of tasks:
//   folder_task_init   prepares a task that makes the folders that lead to a file, deletes a tree, or finds the files and folders that fit a
//                      pattern; folder_task_run does one step
//   folder_walk_init   prepares one that goes through a tree and runs other tasks for what it finds; folder_walk_run does one step
// A step may also run a task for a file or folder and wait for a later call to continue. The paths belong to the caller and are changed
// while the task runs.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	int __stdcall CreateDirectoryA(const char *, void *);
	int __stdcall RemoveDirectoryA(const char *);
}

#define k_tag_folder_task 0xd
#define k_name_room 0x200                  // bytes that the caller has to give for s_folder_task.name
#define k_all_files "*.*"

// s_folder_task.flags; the caller gives the lower half, also k_make_without_last
#define k_make_from_here 0x80000000        // a part of the path that exists is found; the rest is made
#define k_delete_empty 0x40000000          // the next step tries to remove the folder itself, which may not be empty yet
#define k_find_files 1
#define k_find_folders 2
#define k_find_task_runs 0x20000000        // the task for the last one is at work
#define k_caller_flags 0xffff

// s_walk_task.state, the place in g_online_folder_walk_steps
#define k_walk_next 0
#define k_walk_folder 1                    // the task for a folder is at work
#define k_walk_file 2                      // the task for a file is at work
#define k_walk_end 3
#define k_walk_done 4

// START_SEARCH looks for the first name in the folder `path`, which ends with a backslash after `length` characters; the path is
// then as before. ADD_BACKSLASH puts a backslash after a path.
#define START_SEARCH(path, length, find, found) \
	strcpy(path + length, k_all_files); \
	find = FindFirstFileA(path, found); \
	path[length] = 0;

#define ADD_BACKSLASH(path, length) \
	path[length] = '\\'; \
	length++; \
	path[length] = 0

// For folder_walk_next, which has the label failed. LEAVE_FOLDER goes up from a folder: takes the last part off a path that ends with a
// backslash. ENTER_FOLDER goes down into the folder that was found: puts its name, of `name_length` bytes, and a backslash after the path.
#define LEAVE_FOLDER(path, length) \
	length--; \
	path[length] = 0; \
	result = path_cut_last(path, &length); \
	if (FAILED(result)) \
		goto failed; \
	ADD_BACKSLASH(path, length)
#define ENTER_FOLDER(path, length, name_length) \
	if (length + name_length >= task->capacity) \
	{ \
		result = k_e_insufficient_buffer; \
		goto failed; \
	} \
	strcpy(path + length, task->found.name); \
	length += name_length; \
	ADD_BACKSLASH(path, length)

typedef HRESULT (c_client::*walk_state)(s_walk_task *);

// The steps of the walk, by its state: k_walk_next and so on.
extern const walk_state g_online_folder_walk_steps[4];

// Cuts a path at its last backslash; *length becomes its new length. Returns 0, or E_FAIL if it has none.
// @retail 0x3c8bc4
HRESULT c_client::path_cut_last(char *path, dword *length)
{
	dword left = *length;
	char *at = path + left;
	while (left != 0)
	{
		left--;
		at--;
		if (*at == '\\')
		{
			*at = 0;
			*length = left;
			return 0;
		}
	}
	return E_FAIL;
}

// Takes back one step of path_cut_last: puts the backslash in again, so that the path has one part more. `end` is the length of the whole path.
// Returns 1 if it is complete now, 0 if more parts follow, E_FAIL if it was complete before.
// @retail 0x3c8bee
HRESULT c_client::path_add_next(char *path, dword end, dword *length)
{
	dword used = *length;
	char *at = path + used;
	if (used < end)
	{
		*at = '\\';
		do
		{
			at++;
			used++;
			if (*at == 0)
			{
				*length = used;
				return used == end;
			}
		} while (used < end);
	}
	return E_FAIL;
}

// Goes back to a part of the path that exists, one part in each step, then makes one folder after the other. Returns 0 while it goes on, then
// k_online_done or an error: k_e_file_exists if a file has the name of the folder. If no part of the path exists it is E_FAIL, for a path that
// begins with a name, or k_e_invalid_data, for one that begins with a backslash. As in the original a task without k_make_without_last makes
// all folders of the path but then ends with E_FAIL, because it does not see that the last one was the last; nothing in the program starts it
// so.
// @retail 0x3c8c26
HRESULT c_client::folder_make_step(s_folder_task *task)
{
	HRESULT result = 0;
	// is this part of the path there? If not, the next step asks for the part above it
	if (!(task->flags & k_make_from_here))
	{
		s_file_attributes attributes;
		if (!GetFileAttributesExA(task->path, 0, &attributes))
		{
			dword error = GetLastError();
			if (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND)
			{
				if (task->position == 0)
				{
					result = k_e_invalid_data;
					goto done;
				}
				result = path_cut_last(task->path, &task->position);
				goto done;
			}
			if (strlen(task->path) != 2 || task->path[1] != ':')     // accept a drive alone for errors other than a missing path or file
			{
				result = HRESULT_FROM_WIN32(error);
				goto done;
			}
		}
		else if (!(attributes.attributes & k_file_is_folder))
		{
			result = k_e_file_exists;
			goto done;
		}
		task->flags |= k_make_from_here;
	}
	// it is: the next part is put back and made
	if (task->flags & k_make_from_here)
	{
		result = path_add_next(task->path, task->size, &task->position);
		if (FAILED(result))
			goto done;
		if (result == 1)
		{
			if (task->flags & k_make_without_last)
			{
				result = k_online_done;
				goto done;
			}
			result = 0;
		}
		if (!CreateDirectoryA(task->path, 0))
		{
			result = HRESULT_FROM_WIN32(GetLastError());
			goto done;
		}
		// This test for a result of 1 is never true, because the result is 0 here: after the last folder the next step gives E_FAIL, see above.
		if (result == 1)
			result = k_online_done;
	}
done:
	task->result = result;
	return result;
}

// Returns 1 if a name is in the list, else 0; upper and lower case are the same.
// @retail 0x3c8d39
long c_client::folder_is_in_list(const s_name_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(name, list->names[i]) == 0)
			return 1;
	return 0;
}

// Removes the trailing backslash and marks the folder for removal on the next step. The search finds no more entries to delete.
// The folder may be missing or still contain names on the two lists of entries to keep.
__forceinline void leave_empty_folder(s_folder_task *task)
{
	task->length--;
	task->path[task->length] = 0;
	task->flags |= k_delete_empty;
}

// Deletes one file of a tree, or a folder that has become empty. First the files of a folder go, and the first folder in it is kept in
// task->name; then the task goes down into that one. When a folder is gone it tries to remove the one above, and looks through that once
// more if it is not empty. While a folder is looked through its path ends with a backslash; to be removed it has none. Returns 0 while it
// goes on, then k_online_done, or an error; that a folder is not there is no error. As in the original the task would never end if a name
// were to be kept (kept_folders, kept_files), because the folder around it does not become empty and is looked through again and again; but
// nothing fills these two lists.
// @retail 0x3c8d6f
HRESULT c_client::folder_delete_step(s_folder_task *task)
{
	s_find_data found;
	HRESULT result = 0;
	dword error;

	// an empty folder goes; then the path is that of the one above
	if (task->flags & k_delete_empty)
	{
		if (!RemoveDirectoryA(task->path))
		{
			error = GetLastError();
			if (error == ERROR_DIR_NOT_EMPTY)
			{
				ADD_BACKSLASH(task->path, task->length);
				task->flags &= ~k_delete_empty;
				goto done;
			}
			if (error != ERROR_PATH_NOT_FOUND && error != ERROR_FILE_NOT_FOUND)
			{
				result = HRESULT_FROM_WIN32(error);
				goto out;
			}
		}
		if (task->length + 1 == task->size)
		{
			result = k_online_done;
		}
		else
		{
			result = path_cut_last(task->path, &task->length);
		}
	}
	else
	{
		// the next name in the folder
		if (task->find == INVALID_HANDLE_VALUE)
		{
			if (task->length + sizeof(k_all_files) >= task->capacity)
			{
				result = k_e_insufficient_buffer;
				goto done;
			}
			START_SEARCH(task->path, task->length, task->find, &found)
			if (task->find == INVALID_HANDLE_VALUE)
			{
				error = GetLastError();
				if (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND)
				{
					leave_empty_folder(task);
				}
				else
				{
					result = HRESULT_FROM_WIN32(error);
				}
				goto done;
			}
		}
		else if (!FindNextFileA(task->find, &found))
		{
			error = GetLastError();
			if (error == ERROR_NO_MORE_FILES)
			{
				CloseHandle(task->find);
				task->find = INVALID_HANDLE_VALUE;
				if (task->name[0] == 0)          // no folder is left in it, but perhaps some that are kept
				{
					leave_empty_folder(task);
					goto done;
				}
				else if (strlen(task->name) + task->length >= task->capacity)
				{
					result = k_e_insufficient_buffer;
					goto done;
				}
				else                             // down into the folder that was kept
				{
					strcpy(task->path + task->length, task->name);
					task->length += task->name_length;
					ADD_BACKSLASH(task->path, task->length);
					task->name[0] = 0;
					task->name_length = 0;
				}
			}
			else
			{
				result = HRESULT_FROM_WIN32(GetLastError());
			}
			goto out;
		}

		if (found.attributes & k_file_is_folder)
		{
			// a folder: the first one is kept in task->name, unless it is in the list; the task goes down into it when all files are gone
			if (task->name[0] == 0)
			{
				task->name_length = strlen(found.name);
				if (task->length + task->name_length >= task->capacity)
				{
					result = k_e_insufficient_buffer;
					goto done;
				}
				// the whole path is there only to be looked for in the list
				lstrcpynA(task->name, task->path, k_name_room);
				task->name[task->length] = '\\';
				if (task->length + strlen(found.name) + 1 >= k_name_room)
				{
					result = k_e_insufficient_buffer;
					goto done;
				}
				strcpy(task->name + task->length + 1, found.name);
				if (folder_is_in_list(&task->kept_folders, task->name))
					task->name[0] = 0;
				else
					lstrcpynA(task->name, found.name, k_name_room);
			}
		}
		else if (strlen(found.name) + task->length >= task->capacity)
		{
			result = k_e_insufficient_buffer;
		}
		else
		{
			// a file is deleted, unless it is in the list
			strcpy(task->path + task->length, found.name);
			if (!folder_is_in_list(&task->kept_files, task->path) && !DeleteFileA(task->path))
			{
				result = HRESULT_FROM_WIN32(GetLastError());
			}
			else
				task->path[task->length] = 0;
		}
	}
done:                      // two labels at one place, only for the compiler: with one it merges other ends of the branches
out:                // Removal errors and the end of a directory search share this exit.
	task->result = result;
	return result;
}

// Finds the next file or folder, or goes on with the task that the caller has given for them: one step finds, the next ones run the task until
// it ends. When nothing more is found the last task runs if supplied. The name that was found is in task->path, in place of the pattern. Returns 0
// while it goes on, then k_online_done, or an error, also one of the other tasks. If the task for a file ends with another success than
// k_online_done, that is returned once, too, and the search goes on with the next call.
// @retail 0x3c904d
HRESULT c_client::folder_find_step(s_folder_task *task)
{
	s_find_data found;
	HRESULT result = 0;
	if (!(task->flags & k_find_task_runs))
	{
		// the next name
		dword error;
		if (task->find == INVALID_HANDLE_VALUE)
		{
			task->find = FindFirstFileA(task->path, &found);
			if (task->find == INVALID_HANDLE_VALUE)
			{
				error = GetLastError();
				if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND)
				{
					result = HRESULT_FROM_WIN32(error);
					goto done;
				}
				goto no_more;
			}
		}
		else if (!FindNextFileA(task->find, &found))
		{
			error = GetLastError();
			if (error == ERROR_NO_MORE_FILES)
				goto no_more;
			result = HRESULT_FROM_WIN32(error);
			goto done;
		}
		// is it of the kind that is looked for? Then its name goes to the caller's task, which begins with the next step
		long folder = (found.attributes >> 4) & 1;       // k_file_is_folder
		if (!((folder && (task->flags & k_find_folders)) || (!folder && (task->flags & k_find_files))))
			goto done;
		task->size = strlen(found.name);
		if (task->size >= task->capacity)
		{
			result = k_e_insufficient_buffer;
			goto done;
		}
		strcpy(task->path, found.name);
		task->flags |= k_find_task_runs;
	}
	else
	{
		// the caller's task for the name that was found
		result = task_continue(task->found_task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto done;
		task->flags &= ~k_find_task_runs;
		if (result == k_online_done)
			result = 0;
	}
	goto done;
no_more:
	if (task->last_task != 0)
	{
		result = task_continue(task->last_task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto done;
	}
	result = k_online_done;
done:
	return result;
}

// Closes the search that is open, if any.
// @retail 0x3c916b
void c_client::folder_task_stop_search(s_folder_task *task)
{
	if (task->find != INVALID_HANDLE_VALUE)
	{
		CloseHandle(task->find);
		task->find = INVALID_HANDLE_VALUE;
	}
}

// Does the next step to make, delete or find (run function of the task). Sets the event each time if supplied.
// @retail 0x3c9186
HRESULT c_client::folder_task_run(s_folder_task *task)
{
	HRESULT result = 0;
	if (task->event != 0)
		SetEvent(task->event);
	switch (task->kind)
	{
	case k_folder_make:
		result = folder_make_step(task);
		break;
	case k_folder_delete:
		result = folder_delete_step(task);
		break;
	case k_folder_find:
		result = folder_find_step(task);
		break;
	}
	task->result = result;
	return result;
}

// Ends the search and frees the task (cleanup function of the task).
// @retail 0x3c91d4
void c_client::folder_task_close(s_folder_task *task)
{
	folder_task_stop_search(task);
	memory_free(task, k_tag_folder_task);
}

// Sets up a task to make a folder, delete a tree, or find files and folders. `kind` selects the operation.
// `size` is the length of the path. `capacity` is the room for it in bytes.
// k_folder_make ignores `capacity`. With k_make_without_last in `flags`, it cuts off the file name before the first step.
// k_folder_delete needs k_name_room bytes at `name`. It adds a trailing backslash if needed. Leave room for it in `path`.
// k_folder_find takes k_find_files or k_find_folders or both in `flags`. It runs `found_task` for each match and `last_task`
// at the end. `last_task` may be 0.
// Closing the task frees its memory. A task that is part of another record must not be closed: folder_task_stop_search ends its search.
// Returns 0, or E_FAIL if k_make_without_last is set for k_folder_make and the path has no backslash.
// @retail 0x3c91f1
HRESULT c_client::folder_task_init(long kind, char *path, dword size, dword capacity, char *name, long flags, void *found_task, void *last_task,
	void *event, s_folder_task *task)
{
	memset(task, 0, sizeof(*task));
	task->result = 0;
	task->find = INVALID_HANDLE_VALUE;
	task->kind = kind;
	task->path = path;
	task->capacity = capacity;
	task->name = name;
	task->flags = flags & k_caller_flags;
	task->found_task = found_task;
	task->size = size;
	task->length = size;
	task->position = size;
	task->last_task = last_task;
	task_init(task);
	task->run = &c_client::folder_task_run;
	task->cleanup = &c_client::folder_task_close;
	task->event = event;
	if (event != 0)
		SetEvent(event);
	switch (task->kind)
	{
	case k_folder_make:
		if (task->flags & k_make_without_last)
		{
			HRESULT result = path_cut_last(task->path, &task->position);
			if (FAILED(result))
				return result;
		}
		break;
	case k_folder_delete:
		if (path[size - 1] != '\\')
		{
			strcpy(path + task->length, "\\");
			task->length++;
			task->size++;
		}
		name[0] = 0;
		task->kept_folders.count = 0;
		task->kept_files.count = 0;
		break;
	}
	return 0;
}

// Lets the caller's task for a folder or a file go on; after its end the walk looks for the next one. Returns 0, or the error of that task.
__forceinline HRESULT continue_child(c_client *client, s_walk_task *task, void *child)
{
	HRESULT result = client->task_continue(child);
	if (result != 0)
	{
		if (FAILED(result))
		{
			task->result = result;
			return result;
		}
		task->state = k_walk_next;
	}
	return 0;
}

// Step 0: finds the next file or folder and puts its name and attributes into task->found; the step for the caller's task follows, if there is
// one. The path, and a second one if given, are then those of the found folder, or of the folder that the file is in; they go up again at
// the end of a folder. Each depth has a search of its own, which goes on then. Returns 0 or an error, which is then in task->result, too.
// @retail 0x3c92c3
HRESULT c_client::folder_walk_next(s_walk_task *task)
{
	HRESULT result;
	dword depth = task->depth;
	void **find = &task->finds[depth];
	dword error;

	// the next name in the present folder; without one the paths go up, and the next step looks there
	if (*find == INVALID_HANDLE_VALUE)
	{
		if (task->length + sizeof(k_all_files) >= task->capacity)
		{
			result = k_e_insufficient_buffer;
			goto failed;
		}
		START_SEARCH(task->path, task->length, *find, &task->found)
		if (*find == INVALID_HANDLE_VALUE)
		{
			error = GetLastError();
			if (error != ERROR_PATH_NOT_FOUND && error != ERROR_FILE_NOT_FOUND)
			{
				result = HRESULT_FROM_WIN32(error);
				goto failed;
			}
			goto up;
		}
	}
	else if (!FindNextFileA(*find, &task->found))
	{
		error = GetLastError();
		if (error == ERROR_NO_MORE_FILES)
		{
			CloseHandle(*find);
			*find = INVALID_HANDLE_VALUE;
			goto up;
		}
		result = HRESULT_FROM_WIN32(GetLastError());
		goto failed;
	}

	// a folder: the paths go down into it. Then its task or that for a file
	{
		dword length = strlen(task->found.name);
		if (task->found.attributes & k_file_is_folder)
		{
			ENTER_FOLDER(task->path, task->length, length);
			if (task->target != 0)
			{
				ENTER_FOLDER(task->target, task->target_length, length);
			}
			task->depth = depth + 1;
			if (task->folder_task != 0)
				task->state = k_walk_folder;
		}
		else if (task->file_task != 0)
			task->state = k_walk_file;
	}
	return 0;
failed:             // A search error stays with the task for the caller.
	task->result = result;
	return result;
up:                 // An empty or exhausted folder sends the walk up one level, or ends it at the root.
	if (depth == 0)
	{
		task->state = k_walk_end;
		return 0;
	}
	task->depth = depth - 1;
	LEAVE_FOLDER(task->path, task->length);
	if (task->target != 0)
	{
		LEAVE_FOLDER(task->target, task->target_length);
	}
	return 0;
}

// Step 1: runs the caller's task for a folder, whose path is complete now.
// @retail 0x3c94e8
HRESULT c_client::folder_walk_run_folder_task(s_walk_task *task)
{
	return continue_child(this, task, task->folder_task);
}

// Step 2: runs the caller's task for a file.
// @retail 0x3c950d
HRESULT c_client::folder_walk_run_file_task(s_walk_task *task)
{
	return continue_child(this, task, task->file_task);
}

// Closes the searches in the folders above the present one. As in the original the one in the present folder is left out, so that it stays
// open for good when a walk is given up in the middle.
// @retail 0x3c9532
void c_client::folder_walk_stop_search(s_walk_task *task)
{
	for (dword i = 0; i < task->depth; i++)
	{
		if (task->finds[i] != INVALID_HANDLE_VALUE)
		{
			CloseHandle(task->finds[i]);
			task->finds[i] = INVALID_HANDLE_VALUE;
		}
	}
}

// Step 3: ends the walk when the whole tree was gone through. Always returns 0; folder_walk_run then returns k_online_done.
// @retail 0x3c956b
HRESULT c_client::folder_walk_end(s_walk_task *task)
{
	folder_walk_stop_search(task);
	task->state = k_walk_done;
	return 0;
}

// Does the next step (run function of the task). Returns 0 while it goes on, then k_online_done, or an error. Sets the event each time
// if supplied, so that the next step follows at once.
// @retail 0x3c9583
HRESULT c_client::folder_walk_run(s_walk_task *task)
{
	HRESULT result = 0;
	if (task->event != 0)
		SetEvent(task->event);
	if (task->state < k_walk_done)
		result = (this->*g_online_folder_walk_steps[task->state])(task);
	else if (task->state != k_walk_done)
	{
		task->state = k_walk_done;
		task->result = E_NOTIMPL;
	}
	if (task->state == k_walk_done)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = k_online_done;
	}
	return result;
}

// Ends the searches, except that in the present folder (see folder_walk_stop_search), and frees the task (cleanup function of the task).
// @retail 0x3c95da
void c_client::folder_walk_close(s_walk_task *task)
{
	folder_walk_stop_search(task);
	memory_free(task, k_tag_folder_task);
}

// Fills in a task that goes through a tree of folders and runs other tasks for its files and folders; both may be 0. `path` ends with a
// backslash and has `capacity` bytes. `target` is 0 or a second path like it, which gets the same names. Always
// returns 0. Closing the task frees its memory; for one that is part of another record see folder_task_init. As in the original two limits are
// not tested, neither here nor by the walk: the depth of the tree, for which there is k_most_folder_depth, and whether a path has room for both
// the backslash and the zero after the name of a folder.
// @retail 0x3c95f7
HRESULT c_client::folder_walk_init(char *path, char *target, dword capacity, dword unused_walk_argument, void *folder_task, void *file_task, void *event, s_walk_task *task)
{
	memset(task, 0, sizeof(*task));
	task->length = strlen(path);
	task->path = path;
	if (target != 0)
	{
		task->target_length = strlen(target);
		task->target = target;
	}
	task->result = 0;
	task->state = k_walk_next;
	task->capacity = capacity;
	task->unused_walk_argument = unused_walk_argument;
	task->folder_task = folder_task;
	task->file_task = file_task;
	for (dword i = 0; i < k_most_folder_depth; i++)
		task->finds[i] = INVALID_HANDLE_VALUE;
	task->depth = 0;
	task_init(task);
	task->run = &c_client::folder_walk_run;
	task->cleanup = &c_client::folder_walk_close;
	task->event = event;
	if (event != 0)
		SetEvent(event);
	return 0;
}
