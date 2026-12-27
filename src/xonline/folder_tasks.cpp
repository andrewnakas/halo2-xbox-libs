// Online library: tasks that make or delete a folder, find files, or walk through a tree of folders. Two kinds of tasks:
//   folder_task_init   makes one folder with all that lead to it, deletes a tree, or finds files; folder_task_run does one step
//   folder_walk_init   goes through a tree and runs other tasks for what it finds; folder_walk_run does one step
// Each step makes, deletes or finds one thing, so that the caller is never held up for long. The paths belong to the caller and are changed
// while the task runs.
// @flags /O1 /Oi
#include "xonline_lib.h"

extern "C"
{
	int __stdcall CreateDirectoryA(const char *, void *);
	int __stdcall RemoveDirectoryA(const char *);
}

#define TAG_FOLDER_TASK 0xd
#define NAME_ROOM 0x200                  // bytes that the caller has to give for s_folder_task.name
#define ALL_FILES "*.*"
#define MOST_DEPTH 128                   // of a tree: s_walk_task.finds; nothing checks it

// s_folder_task.flags; the caller gives the lower half, also MAKE_WITHOUT_LAST
#define MAKE_FROM_HERE 0x80000000        // a part of the path that exists is found; the rest is made
#define DELETE_EMPTY 0x40000000          // everything in the folder is gone, now the folder itself
#define FIND_FILES 1
#define FIND_FOLDERS 2
#define FIND_TASK_RUNS 0x20000000        // the task for the last one is at work
#define CALLER_FLAGS 0xffff

// s_walk_task.state, the place in g_online_folder_walk_steps
#define WALK_NEXT 0
#define WALK_FOLDER 1                    // the task for a folder is at work
#define WALK_FILE 2                      // the task for a file is at work
#define WALK_END 3
#define WALK_DONE 4

typedef HRESULT (c_client::*walk_state)(s_walk_task *);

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

// The way back: puts the backslash in again, so that the path has one part more. `end` is the length of the whole path. Returns 1 if it is
// complete now, 0 if more parts follow, E_FAIL if it was complete before.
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

// Goes back to a part of the path that exists, one part in each step, then makes one folder after the other. Returns 0 while it goes on,
// then ONLINE_DONE or an error: E_FILE_EXISTS if a file has the name of the folder, E_INVALID_DATA if no part of the path exists.
// @retail 0x3c8c26
HRESULT c_client::folder_make_step(s_folder_task *task)
{
	HRESULT result = 0;
	if (!(task->flags & MAKE_FROM_HERE))
	{
		s_file_attributes attributes;
		if (!GetFileAttributesExA(task->path, 0, &attributes))
		{
			dword error = GetLastError();
			if (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND)
			{
				if (task->position == 0)
				{
					result = E_INVALID_DATA;
					goto done;
				}
				result = path_cut_last(task->path, &task->position);
				goto done;
			}
			if (strlen(task->path) != 2 || task->path[1] != ':')     // a drive alone counts as there
			{
				result = HRESULT_FROM_WIN32(error);
				goto done;
			}
		}
		else if (!(attributes.attributes & FILE_IS_FOLDER))
		{
			result = E_FILE_EXISTS;
			goto done;
		}
		task->flags |= MAKE_FROM_HERE;
	}
	if (task->flags & MAKE_FROM_HERE)
	{
		result = path_add_next(task->path, task->size, &task->position);
		if (FAILED(result))
			goto done;
		if (result == 1)
		{
			if (task->flags & MAKE_WITHOUT_LAST)
			{
				result = ONLINE_DONE;
				goto done;
			}
			result = 0;
		}
		if (!CreateDirectoryA(task->path, 0))
		{
			result = HRESULT_FROM_WIN32(GetLastError());
			goto done;
		}
		// As in the original never true: result is 0 here. Without MAKE_WITHOUT_LAST the task makes the folder but then ends with E_FAIL in
		// the next step. Nothing in the library starts it so.
		if (result == 1)
			result = ONLINE_DONE;
	}
done:
	task->result = result;
	return result;
}

// 1 if a name is in the list, else 0; upper and lower case are the same.
// @retail 0x3c8d39
long c_client::folder_is_in_list(const s_name_list *list, const char *name)
{
	for (dword i = 0; i < list->count; i++)
		if (_stricmp(name, list->names[i]) == 0)
			return 1;
	return 0;
}

// Deletes one file of a tree, or a folder that has become empty. First the files of a folder go, and the first folder in it is kept in
// task->name; then the task goes down into that one. When a folder is gone it tries to remove the one above, and looks through that once
// more if it is not empty. Returns 0 while it goes on, then ONLINE_DONE, or an error; a folder that is not there is none.
// @retail 0x3c8d6f
HRESULT c_client::folder_delete_step(s_folder_task *task)
{
	s_find_data found;
	HRESULT result = 0;
	dword error;
	if (task->flags & DELETE_EMPTY)
	{
		if (!RemoveDirectoryA(task->path))
		{
			error = GetLastError();
			if (error == ERROR_DIR_NOT_EMPTY)
			{
				task->path[task->length] = '\\';
				task->length++;
				task->path[task->length] = 0;
				task->flags &= ~DELETE_EMPTY;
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
			result = ONLINE_DONE;
		}
		else
		{
			result = path_cut_last(task->path, &task->length);
		}
	}
	else
	{
		if (task->find == INVALID_HANDLE)
		{
			if (task->length + 4 >= task->capacity)
			{
				result = E_BUFFER_TOO_SMALL;
				goto done;
			}
			strcpy(task->path + task->length, ALL_FILES);
			task->find = FindFirstFileA(task->path, &found);
			task->path[task->length] = 0;
			if (task->find == INVALID_HANDLE)
			{
				error = GetLastError();
				if (error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND)
				{
					task->length--;
					task->path[task->length] = 0;
					task->flags |= DELETE_EMPTY;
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
				task->find = INVALID_HANDLE;
				if (task->name[0] == 0)          // no folder in it: it is empty now
				{
					task->length--;
					task->path[task->length] = 0;
					task->flags |= DELETE_EMPTY;
					goto done;
				}
				else if (strlen(task->name) + task->length >= task->capacity)
				{
					result = E_BUFFER_TOO_SMALL;
					goto done;
				}
				else
				{
					strcpy(task->path + task->length, task->name);
					task->length += task->name_length;
					task->path[task->length] = '\\';
					task->length++;
					task->path[task->length] = 0;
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
		if (found.attributes & FILE_IS_FOLDER)
		{
			if (task->name[0] == 0)
			{
				task->name_length = strlen(found.name);
				if (task->length + task->name_length >= task->capacity)
				{
					result = E_BUFFER_TOO_SMALL;
					goto done;
				}
				// The whole path stands there only to be looked for in the list.
				lstrcpynA(task->name, task->path, NAME_ROOM);
				task->name[task->length] = '\\';
				if (task->length + strlen(found.name) + 1 >= NAME_ROOM)
				{
					result = E_BUFFER_TOO_SMALL;
					goto done;
				}
				strcpy(task->name + task->length + 1, found.name);
				if (folder_is_in_list(&task->kept_folders, task->name))
					task->name[0] = 0;
				else
					lstrcpynA(task->name, found.name, NAME_ROOM);
			}
		}
		else if (strlen(found.name) + task->length >= task->capacity)
		{
			result = E_BUFFER_TOO_SMALL;
		}
		else
		{
			strcpy(task->path + task->length, found.name);
			if (!folder_is_in_list(&task->kept_files, task->path) && !DeleteFileA(task->path))
			{
				result = HRESULT_FROM_WIN32(GetLastError());
			}
			else
				task->path[task->length] = 0;
		}
	}
done:
out:
	task->result = result;
	return result;
}

// Finds the next file or folder and runs a task for it; at the end it runs a last one. The name that was found stands in task->path, in place
// of the pattern. Returns 0 while it goes on, then ONLINE_DONE, or an error, also one of the other tasks.
// @retail 0x3c904d
HRESULT c_client::folder_find_step(s_folder_task *task)
{
	s_find_data found;
	HRESULT result = 0;
	if (!(task->flags & FIND_TASK_RUNS))
	{
		dword error;
		if (task->find == INVALID_HANDLE)
		{
			task->find = FindFirstFileA(task->path, &found);
			if (task->find == INVALID_HANDLE)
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
			{
no_more:
				if (task->last_task != 0)
				{
					result = task_continue(task->last_task);
					if (result == 0)
						goto done;
					if (FAILED(result))
						goto done;
				}
				result = ONLINE_DONE;
				goto done;
			}
			result = HRESULT_FROM_WIN32(error);
			goto done;
		}
		long folder = (found.attributes >> 4) & 1;       // FILE_IS_FOLDER
		if (!((folder && (task->flags & FIND_FOLDERS)) || (!folder && (task->flags & FIND_FILES))))
			goto done;
		task->size = strlen(found.name);
		if (task->size >= task->capacity)
		{
			result = E_BUFFER_TOO_SMALL;
			goto done;
		}
		strcpy(task->path, found.name);
		task->flags |= FIND_TASK_RUNS;
	}
	else
	{
		result = task_continue(task->found_task);
		if (result == 0)
			goto done;
		if (FAILED(result))
			goto done;
		task->flags &= ~FIND_TASK_RUNS;
		if (result == ONLINE_DONE)
			result = 0;
	}
done:
	return result;
}

// Closes the search that is open, if any.
// @retail 0x3c916b
void c_client::folder_task_stop_search(s_folder_task *task)
{
	if (task->find != INVALID_HANDLE)
	{
		CloseHandle(task->find);
		task->find = INVALID_HANDLE;
	}
}

// Run: does the next step: make, delete or find. Sets the event each time, so that the next step follows at once.
// @retail 0x3c9186
HRESULT c_client::folder_task_run(s_folder_task *task)
{
	HRESULT result = 0;
	if (task->event != 0)
		function_2d61cb(task->event);
	switch (task->kind)
	{
	case FOLDER_MAKE:
		result = folder_make_step(task);
		break;
	case FOLDER_DELETE:
		result = folder_delete_step(task);
		break;
	case FOLDER_FIND:
		result = folder_find_step(task);
		break;
	}
	task->result = result;
	return result;
}

// Clean-up: ends the search and frees the task.
// @retail 0x3c91d4
void c_client::folder_task_close(s_folder_task *task)
{
	folder_task_stop_search(task);
	memory_free(task, TAG_FOLDER_TASK);
}

// Fills in a task that makes a folder, deletes one with everything in it, or finds files (`kind` is FOLDER_..). `size` is the length of the
// path, `capacity` the room for it, which FOLDER_MAKE does not need. `name` is used by FOLDER_DELETE only: NAME_ROOM bytes. The two tasks are
// for FOLDER_FIND: for each file, and for the end; the last may be 0. Returns 0, or E_FAIL if the path has no backslash but should have one.
// @retail 0x3c91f1
HRESULT c_client::folder_task_init(long kind, char *path, dword size, dword capacity, char *name, long flags, void *found_task, void *last_task, void *event, s_folder_task *task)
{
	memset(task, 0, sizeof(*task));
	task->result = 0;
	task->find = INVALID_HANDLE;
	task->kind = kind;
	task->path = path;
	task->capacity = capacity;
	task->name = name;
	task->flags = flags & CALLER_FLAGS;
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
		function_2d61cb(event);
	switch (task->kind)
	{
	case FOLDER_MAKE:
		if (task->flags & MAKE_WITHOUT_LAST)
		{
			HRESULT result = path_cut_last(task->path, &task->position);
			if (FAILED(result))
				return result;
		}
		break;
	case FOLDER_DELETE:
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

// Step 0: the next file or folder; it stands in task->found. The path, and a second one if given, go down into each folder and up again at
// its end. Returns 0 or an error, which is then in task->result, too.
// @retail 0x3c92c3
HRESULT c_client::folder_walk_next(s_walk_task *task)
{
	HRESULT result;
	dword depth = task->depth;
	void **find = &task->finds[depth];
	dword error;
	if (*find == INVALID_HANDLE)
	{
		if (task->length + 4 >= task->capacity)
		{
			result = E_BUFFER_TOO_SMALL;
			goto failed;
		}
		strcpy(task->path + task->length, ALL_FILES);
		*find = FindFirstFileA(task->path, &task->found);
		task->path[task->length] = 0;
		if (*find == INVALID_HANDLE)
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
			*find = INVALID_HANDLE;
up:
			if (depth == 0)
			{
				task->state = WALK_END;
				return 0;
			}
			task->depth = depth - 1;
			task->length--;
			task->path[task->length] = 0;
			result = path_cut_last(task->path, &task->length);
			if (FAILED(result))
				goto failed;
			task->path[task->length] = '\\';
			task->length++;
			task->path[task->length] = 0;
			if (task->target != 0)
			{
				task->target_length--;
				task->target[task->target_length] = 0;
				result = path_cut_last(task->target, &task->target_length);
				if (FAILED(result))
					goto failed;
				task->target[task->target_length] = '\\';
				task->target_length++;
				task->target[task->target_length] = 0;
			}
			return 0;
		}
		result = HRESULT_FROM_WIN32(GetLastError());
		goto failed;
	}
	{
		dword length = strlen(task->found.name);
		if (task->found.attributes & FILE_IS_FOLDER)
		{
			if (task->length + length >= task->capacity)
			{
				result = E_BUFFER_TOO_SMALL;
				goto failed;
			}
			strcpy(task->path + task->length, task->found.name);
			task->length += length;
			task->path[task->length] = '\\';
			task->length++;
			task->path[task->length] = 0;
			if (task->target != 0)
			{
				if (task->target_length + length >= task->capacity)
				{
					result = E_BUFFER_TOO_SMALL;
					goto failed;
				}
				strcpy(task->target + task->target_length, task->found.name);
				task->target_length += length;
				task->target[task->target_length] = '\\';
				task->target_length++;
				task->target[task->target_length] = 0;
			}
			task->depth = depth + 1;
			if (task->folder_task != 0)
				task->state = WALK_FOLDER;
		}
		else if (task->file_task != 0)
			task->state = WALK_FILE;
	}
	return 0;
failed:
	task->result = result;
	return result;
}

// Step 1: runs the caller's task for a folder, whose path is complete now.
// @retail 0x3c94e8
HRESULT c_client::folder_walk_run_folder_task(s_walk_task *task)
{
	HRESULT result = task_continue(task->folder_task);
	if (result != 0)
	{
		if (FAILED(result))
		{
			task->result = result;
			return result;
		}
		task->state = WALK_NEXT;
	}
	return 0;
}

// Step 2: runs the caller's task for a file.
// @retail 0x3c950d
HRESULT c_client::folder_walk_run_file_task(s_walk_task *task)
{
	HRESULT result = task_continue(task->file_task);
	if (result != 0)
	{
		if (FAILED(result))
		{
			task->result = result;
			return result;
		}
		task->state = WALK_NEXT;
	}
	return 0;
}

// Closes the searches in the folders above the present one. As in the original that in the present folder is left out: it stays open when a
// walk is given up in the middle.
// @retail 0x3c9532
void c_client::folder_walk_stop_search(s_walk_task *task)
{
	for (dword i = 0; i < task->depth; i++)
	{
		if (task->finds[i] != INVALID_HANDLE)
		{
			CloseHandle(task->finds[i]);
			task->finds[i] = INVALID_HANDLE;
		}
	}
}

// Step 3: the tree is through.
// @retail 0x3c956b
HRESULT c_client::folder_walk_end(s_walk_task *task)
{
	folder_walk_stop_search(task);
	task->state = WALK_DONE;
	return 0;
}

// Run: does the next step. Returns 0 while it goes on, then ONLINE_DONE, or an error. Sets the event each time, so that the next step follows
// at once.
// @retail 0x3c9583
HRESULT c_client::folder_walk_run(s_walk_task *task)
{
	HRESULT result = 0;
	if (task->event != 0)
		function_2d61cb(task->event);
	if (task->state < WALK_DONE)
		result = (this->*g_online_folder_walk_steps[task->state])(task);
	else if (task->state != WALK_DONE)
	{
		task->state = WALK_DONE;
		task->result = E_NOTIMPL;
	}
	if (task->state == WALK_DONE)
	{
		result = task->result;
		if (SUCCEEDED(result))
			result = ONLINE_DONE;
	}
	return result;
}

// Clean-up: ends the searches and frees the task.
// @retail 0x3c95da
void c_client::folder_walk_close(s_walk_task *task)
{
	folder_walk_stop_search(task);
	memory_free(task, TAG_FOLDER_TASK);
}

// Fills in a task that goes through a tree of folders and runs other tasks for its files and folders; both may be 0. `path` ends with a
// backslash and has `capacity` bytes. `target` is 0 or a second path of that size, which gets the same names. `field_28` is only kept. Always
// returns 0.
// @retail 0x3c95f7
HRESULT c_client::folder_walk_init(char *path, char *target, dword capacity, dword field_28, void *folder_task, void *file_task, void *event, s_walk_task *task)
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
	task->state = WALK_NEXT;
	task->capacity = capacity;
	task->field_28 = field_28;
	task->folder_task = folder_task;
	task->file_task = file_task;
	for (dword i = 0; i < MOST_DEPTH; i++)
		task->finds[i] = INVALID_HANDLE;
	task->depth = 0;
	task_init(task);
	task->run = &c_client::folder_walk_run;
	task->cleanup = &c_client::folder_walk_close;
	task->event = event;
	if (event != 0)
		function_2d61cb(event);
	return 0;
}
