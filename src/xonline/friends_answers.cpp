// Online library: what the title does with friends: join, remove, answer requests and invitations, take invitations back, get the list.
// Each function but friends_message_removed is behind a public one of api.cpp (XOnlineFriends...) and stands for itself. The usual
// order: make a message with friends_new_message, send it with friends_send_message without waiting for the answer, change the list in
// memory, tell the title. friends_task must exist for that (FRIENDS_NOT_STARTED); it owns the message until the answer comes. An error
// of the server is not reported here: the task gets it.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

// answers to a friend request and to an invitation
#define REQUEST_NO 0
#define REQUEST_YES 1
#define REQUEST_BLOCK 2                      // no, and never again

// Keeps the invitation of a friend who plays another title in a file, for when that title is started. FRIENDS_SAME_TITLE if he
// plays this one, FRIENDS_NOT_STARTED if no friends task runs for the player; else what friends_save_invitation returns.
// @retail 0x3b5b90
HRESULT c_client::friends_join_game(long player, s_friend_entry *who)
{
	if (this == 0)
		return ONLINE_NOT_STARTED;
	if (friends_task != 0 && friends_task_exists(player))
	{
		if (who->title_id != title_id)
			return friends_save_invitation(player, who);
		return FRIENDS_SAME_TITLE;
	}
	return FRIENDS_NOT_STARTED;
}

// Listener of the messages, called for each one that comes or goes. When the invitation of a friend is removed his mark goes too,
// and the title is told. Always 0: the details of a message are not wanted.
// @retail 0x3b6554
HRESULT c_client::friends_message_removed(void *, long player, long removed, s_message *message)
{
	if (removed && message->type == MESSAGE_GAME_INVITE)
	{
		s_friends_list *list = players[player].friends;
		if (list != 0)
		{
			for (word i = 0; i < list->count; i++)
				if (list->entries[i].id == message->sender)
				{
					if (list->entries[i].state & FRIEND_INVITED_US)
					{
						list->entries[i].state &= ~FRIEND_INVITED_US;
						friends_sort(list);
						players[player].flags |= PLAYER_FRIENDS_CHANGED;
						function_2d61cb(players[player].task->event);
					}
					break;
				}
		}
	}
	return 0;
}

// Copies up to `count` friends of a player for the title and returns how many were copied; 0 also if no friends task runs.
// @retail 0x3b65f8
dword c_client::friends_get_latest(long player, dword count, s_friend *friends)
{
	if (this == 0)
		return 0;
	friends_copy(player, 0, &count, friends, 0, 0);
	return count;
}

// Tells the server that a friend is removed. In the list he only moves to the end, until the server confirms it. 1 if he is not in
// the list of a player for whom a friends task runs, else an error if the message cannot be sent; nothing is changed then.
// @retail 0x3b6d0e
HRESULT c_client::friends_remove(long player, const s_user_id *who)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_friends_message *body = 0;
	if (friends_task == 0)
	{
		result = FRIENDS_NOT_STARTED;
		goto done;
	}
	if (friends_task_exists(player) && friends_find(players[player].friends, who->id) == 0)
	{
		result = 1;
		goto done;
	}
	result = friends_new_message(PRESENCE_REMOVE_FRIEND, REQUEST_ONE_TARGET, &body);
	if (FAILED(result))
		goto done;
	body->user_id = players[player].user_id;
	body->target = who->id;
	result = friends_send_message(body, REQUEST_ONE_TARGET, ANSWER_ROOM, friends_task, PRESENCE_SERVER, 0);
	if (FAILED(result))
		goto done;
	if (friends_task_exists(player))
	{
		friends_remove_entry(players[player].friends, who->id, FRIEND_NO_VERSION);
		friends_sort(players[player].friends);
		players[player].flags |= PLAYER_FRIENDS_CHANGED;
		function_2d61cb(players[player].task->event);
	}
done:
	return result;
}

// Takes back the user's invitations to his present session: those to the friends given, or all of them if the count is 0. Nothing
// is sent, and the result is 0, if none of them was invited or if `session` is not the session that he is in. To take back all of
// them works also while no friends task runs for the player; the next one then clears the marks when it is started. With an error
// the marks stay.
// @retail 0x3b6e23
HRESULT c_client::friends_withdraw_invitations(long player, qword session, dword count, const s_friend *friends)
{
	HRESULT result;
	dword i;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_friends_message *body = 0;
	if (friends_task != 0 && (count == 0 || friends_task_exists(player)))
	{
		if (memcmp(&players[player].session, &session, 8) != 0 || memcmp(&session, g_online_no_session, 8) == 0)
		{
			result = 0;
			goto done;
		}
		if (count != 0)
		{
			for (i = 0; i < count; i++)
			{
				s_friend_entry *found = friends_find(players[player].friends, friends[i].id);
				if (found != 0 && (found->state & FRIEND_SENT_INVITE))
					break;
			}
			if (i == count)
			{
				result = 0;
				goto done;
			}
		}
		else
		{
			s_friends_list *list = players[player].friends;
			if (list != 0)
			{
				for (i = 0; i < list->count; i++)
					if (list->entries[i].state & FRIEND_SENT_INVITE)
						break;
				if (i == list->count)
				{
					result = 0;
					goto done;
				}
			}
		}
		result = friends_new_message(PRESENCE_WITHDRAW_INVITATIONS, count * 8 + REQUEST_WITHDRAWAL, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].user_id;
		body->session = session;
		body->count = (word)count;
		{
			qword *targets = body->targets;
			for (i = 0; i < count; i++)
				targets[i] = friends[i].id;
		}
		result = friends_send_message(body, count * 8 + REQUEST_WITHDRAWAL, ANSWER_ROOM, friends_task, PRESENCE_SERVER, 0);
		if (FAILED(result))
			goto done;
		if (friends_task_exists(player))
		{
			if (count > 0)
			{
				for (i = 0; i < count; i++)
					friends_change_marks(players[player].friends, friends[i].id, FRIEND_OUR_INVITE_BITS, 0);
			}
			else
				friends_forget_our_invitations(players[player].friends);
			players[player].flags |= PLAYER_FRIENDS_CHANGED;
			function_2d61cb(players[player].task->event);
		}
		else
			players[player].flags |= PLAYER_INVITES_OVER;
	}
	else
		result = FRIENDS_NOT_STARTED;
done:
	return result;
}

// Answers a friend request: yes, no, or no and never again (REQUEST_..; another number is not caught, and the message is missing
// then). If a friends task runs for the player the list is asked first: FRIENDS_NO_SUCH_USER if the user is not in it,
// FRIENDS_OWN_REQUEST if it was the player who asked, 1 if there is no request. After a yes the entry changes only when the server
// has confirmed it.
// @retail 0x3b7003
HRESULT c_client::friends_answer_request(long player, const s_user_id *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_friends_message *body = 0;
	dword size = 0;
	if (friends_task == 0)
	{
		result = FRIENDS_NOT_STARTED;
		goto done;
	}
	if (friends_task_exists(player))
	{
		s_friend_entry *found = friends_find(players[player].friends, who->id);
		if (found == 0)
		{
			result = FRIENDS_NO_SUCH_USER;
			goto done;
		}
		if (found->state & FRIEND_ASKED_BY_US)
		{
			result = FRIENDS_OWN_REQUEST;
			goto done;
		}
		if (!(found->state & FRIEND_ASKS_US))
		{
			result = 1;
			goto done;
		}
	}
	switch (answer)
	{
	case REQUEST_NO:
	case REQUEST_BLOCK:
		size = REQUEST_REFUSAL;
		result = friends_new_message(PRESENCE_REFUSE_FRIEND, size, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].user_id;
		body->target = who->id;
		body->block = answer == REQUEST_BLOCK;
		break;
	case REQUEST_YES:
		size = REQUEST_ONE_TARGET;
		result = friends_new_message(PRESENCE_ACCEPT_FRIEND, size, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].user_id;
		body->target = who->id;
		break;
	}
	result = friends_send_message(body, size, ANSWER_ROOM, friends_task, PRESENCE_SERVER, 0);
	if (FAILED(result))
		goto done;
	if (friends_task_exists(player))
	{
		if (answer == REQUEST_YES)
			friends_sort(players[player].friends);
		else if (answer == REQUEST_NO || answer == REQUEST_BLOCK)
		{
			friends_remove_entry(players[player].friends, who->id, FRIEND_NO_VERSION);
			friends_sort(players[player].friends);
		}
		players[player].flags |= PLAYER_FRIENDS_CHANGED;
		function_2d61cb(players[player].task->event);
	}
done:
	return result;
}

// Answers the invitation of a friend (INVITE_..); the third answer removes the friend. After a yes the user's own invitations are
// forgotten, and if the friend plays another title the invitation is kept in a file for that title. FRIENDS_NO_SUCH_USER if the
// friend is not in the list. Nothing is sent, and the result is 0, if there is no invitation or if the friend is in another session
// than `who` says. If the file cannot be written the answer is not sent; its message is not freed then, as in the original.
// @retail 0x3b71e4
HRESULT c_client::friends_answer_invitation(long player, s_friend_entry *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return ONLINE_NOT_STARTED;
	s_friends_message *reply = 0;
	s_friends_message *body = 0;
	if (friends_task != 0 && friends_task_exists(player))
	{
		s_friend_entry *found = friends_find(players[player].friends, who->id);
		if (found == 0)
		{
			result = FRIENDS_NO_SUCH_USER;
			goto done;
		}
		if (answer == INVITE_REMOVE)
		{
			result = friends_new_message(PRESENCE_REMOVE_FRIEND, REQUEST_ONE_TARGET, &body);
			if (FAILED(result))
				goto done;
			body->user_id = players[player].user_id;
			body->target = who->id;
			result = friends_send_message(body, REQUEST_ONE_TARGET, ANSWER_ROOM, friends_task, PRESENCE_SERVER, 0);
			if (FAILED(result))
				goto done;
			if (friends_task_exists(player))
			{
				friends_remove_entry(players[player].friends, who->id, FRIEND_NO_VERSION);
				friends_sort(players[player].friends);
				players[player].flags |= PLAYER_FRIENDS_CHANGED;
				function_2d61cb(players[player].task->event);
			}
		}
		else if (found->state & FRIEND_INVITED_US)
		{
			if (memcmp(&found->session, g_online_no_session, 8) == 0)
			{
				found->state &= ~FRIEND_INVITED_US;
				result = 0;
			}
			else if (memcmp(&found->session, &who->session, 8) == 0)
			{
				result = friends_new_message(PRESENCE_ANSWER_INVITATION, REQUEST_INVITE_ANSWER, &reply);
				if (FAILED(result))
					goto done;
				reply->user_id = players[player].user_id;
				reply->target = who->id;
				reply->target_session = who->session;
				players[player].flags |= PLAYER_FRIENDS_CHANGED;
				if (answer == INVITE_NO)
				{
					reply->accepted = 0;
					friends_clear_invitation(players[player].friends, who->id, who->session);
				}
				else if (answer == INVITE_YES)
				{
					reply->accepted = 1;
					if (who->title_id != title_id || title_id == TEST_TITLE)
					{
						result = friends_save_invitation(player, who);
						if (FAILED(result))
							goto done;
					}
					friends_clear_invitation(players[player].friends, who->id, who->session);
					friends_forget_our_invitations(players[player].friends);
					players[player].flags |= PLAYER_FRIENDS_CHANGED;
					function_2d61cb(players[player].task->event);
				}
				result = friends_send_message(reply, REQUEST_INVITE_ANSWER, ANSWER_ROOM, friends_task, PRESENCE_SERVER, 0);
			}
			else
				result = 0;
		}
		else
			result = 0;
	}
	else
		result = FRIENDS_NOT_STARTED;
done:
	return result;
}
