// Online library: what the title does with friends: join, remove, answer requests and invitations, take invitations back, get the list.
// Each function but friends_message_removed is behind a public one of api.cpp (XOnlineFriends...) and stands for itself. The usual
// order: make a message with friends_new_message, send it with friends_send_message without waiting for the answer, change the list in
// memory, tell the title. friends_task must exist for that (k_friends_not_started); it owns the message until the answer comes. An error
// of the server is not reported here: the task gets it.
// @flags /O1 /Oi
#include "xonline_lib.h"
#include "friends_small.cpp"

// answers to a friend request and to an invitation
#define k_request_no 0
#define k_request_yes 1
#define k_request_block 2                      // no, and never again

// Keeps the invitation of a friend who plays another title in a file, for when that title is started. k_friends_same_title if he
// plays this one, k_friends_not_started if no friends task runs for the player; else what friends_save_invitation returns.
// @retail 0x3b5b90
HRESULT c_client::friends_join_game(long player, s_friend_entry *who)
{
	if (this == 0)
		return k_online_not_started;
	if (friends_task != 0 && friends_task_exists(player))
	{
		if (who->title_id != title_id)
			return friends_save_invitation(player, who);
		return k_friends_same_title;
	}
	return k_friends_not_started;
}

// Listener of the messages, called for each one that comes or goes. When the invitation of a friend is removed his mark goes too,
// and the title is told. Always 0: the details of a message are not wanted.
// @retail 0x3b6554
HRESULT c_client::friends_message_removed(void *, long player, long removed, s_message *message)
{
	if (removed && message->type == k_message_game_invite)
	{
		s_friends_list *list = players[player].friends;
		if (list != 0)
		{
			for (word i = 0; i < list->count; i++)
				if (list->entries[i].id == message->sender)
				{
					if (list->entries[i].state & k_friend_invited_us)
					{
						list->entries[i].state &= ~k_friend_invited_us;
						friends_sort(list);
						players[player].flags |= k_player_friends_changed;
						SetEvent(players[player].task->event);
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
		return k_online_not_started;
	s_friends_message *body = 0;
	if (friends_task == 0)
	{
		result = k_friends_not_started;
		goto done;
	}
	if (friends_task_exists(player) && friends_find(players[player].friends, who->id) == 0)
	{
		result = 1;
		goto done;
	}
	result = friends_new_message(k_presence_remove_friend, k_request_one_target, &body);
	if (FAILED(result))
		goto done;
	body->user_id = players[player].user_id;
	body->target = who->id;
	result = friends_send_message(body, k_request_one_target, k_answer_room, friends_task, k_presence_server, 0);
	if (FAILED(result))
		goto done;
	if (friends_task_exists(player))
	{
		friends_remove_entry(players[player].friends, who->id, k_friend_no_version);
		friends_sort(players[player].friends);
		players[player].flags |= k_player_friends_changed;
		SetEvent(players[player].task->event);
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
		return k_online_not_started;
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
				if (found != 0 && (found->state & k_friend_sent_invite))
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
					if (list->entries[i].state & k_friend_sent_invite)
						break;
				if (i == list->count)
				{
					result = 0;
					goto done;
				}
			}
		}
		result = friends_new_message(k_presence_withdraw_invitations, count * 8 + k_request_withdrawal, &body);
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
		result = friends_send_message(body, count * 8 + k_request_withdrawal, k_answer_room, friends_task, k_presence_server, 0);
		if (FAILED(result))
			goto done;
		if (friends_task_exists(player))
		{
			if (count > 0)
			{
				for (i = 0; i < count; i++)
					friends_change_marks(players[player].friends, friends[i].id, k_friend_our_invite_bits, 0);
			}
			else
				friends_forget_our_invitations(players[player].friends);
			players[player].flags |= k_player_friends_changed;
			SetEvent(players[player].task->event);
		}
		else
			players[player].flags |= k_player_invites_over;
	}
	else
		result = k_friends_not_started;
done:
	return result;
}

// Answers a friend request: yes, no, or no and never again (k_request_..; another number is not caught, and the message is missing
// then). If a friends task runs for the player the list is asked first: k_friends_no_such_user if the user is not in it,
// k_friends_own_request if it was the player who asked, 1 if there is no request. After a yes the entry changes only when the server
// has confirmed it.
// @retail 0x3b7003
HRESULT c_client::friends_answer_request(long player, const s_user_id *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_friends_message *body = 0;
	dword size = 0;
	if (friends_task == 0)
	{
		result = k_friends_not_started;
		goto done;
	}
	if (friends_task_exists(player))
	{
		s_friend_entry *found = friends_find(players[player].friends, who->id);
		if (found == 0)
		{
			result = k_friends_no_such_user;
			goto done;
		}
		if (found->state & k_friend_asked_by_us)
		{
			result = k_friends_own_request;
			goto done;
		}
		if (!(found->state & k_friend_asks_us))
		{
			result = 1;
			goto done;
		}
	}
	switch (answer)
	{
	case k_request_no:
	case k_request_block:
		size = k_request_refusal;
		result = friends_new_message(k_presence_refuse_friend, size, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].user_id;
		body->target = who->id;
		body->block = answer == k_request_block;
		break;
	case k_request_yes:
		size = k_request_one_target;
		result = friends_new_message(k_presence_accept_friend, size, &body);
		if (FAILED(result))
			goto done;
		body->user_id = players[player].user_id;
		body->target = who->id;
		break;
	}
	result = friends_send_message(body, size, k_answer_room, friends_task, k_presence_server, 0);
	if (FAILED(result))
		goto done;
	if (friends_task_exists(player))
	{
		if (answer == k_request_yes)
			friends_sort(players[player].friends);
		else if (answer == k_request_no || answer == k_request_block)
		{
			friends_remove_entry(players[player].friends, who->id, k_friend_no_version);
			friends_sort(players[player].friends);
		}
		players[player].flags |= k_player_friends_changed;
		SetEvent(players[player].task->event);
	}
done:
	return result;
}

// Answers the invitation of a friend (k_invite_..); the third answer removes the friend. After a yes the user's own invitations are
// forgotten, and if the friend plays another title the invitation is kept in a file for that title. k_friends_no_such_user if the
// friend is not in the list. Nothing is sent, and the result is 0, if there is no invitation or if the friend is in another session
// than `who` says. If the file cannot be written the answer is not sent; its message is not freed then, as in the original. The list is
// changed before the answer is sent, and stays so if that fails. Another number than the three is not caught: it goes out with a value for
// the answer that nobody has set.
// @retail 0x3b71e4
HRESULT c_client::friends_answer_invitation(long player, s_friend_entry *who, long answer)
{
	HRESULT result;
	if (this == 0)
		return k_online_not_started;
	s_friends_message *reply = 0;
	s_friends_message *body = 0;
	if (friends_task != 0 && friends_task_exists(player))
	{
		s_friend_entry *found = friends_find(players[player].friends, who->id);
		if (found == 0)
		{
			result = k_friends_no_such_user;
			goto done;
		}
		if (answer == k_invite_remove)
		{
			result = friends_new_message(k_presence_remove_friend, k_request_one_target, &body);
			if (FAILED(result))
				goto done;
			body->user_id = players[player].user_id;
			body->target = who->id;
			result = friends_send_message(body, k_request_one_target, k_answer_room, friends_task, k_presence_server, 0);
			if (FAILED(result))
				goto done;
			if (friends_task_exists(player))
			{
				friends_remove_entry(players[player].friends, who->id, k_friend_no_version);
				friends_sort(players[player].friends);
				players[player].flags |= k_player_friends_changed;
				SetEvent(players[player].task->event);
			}
		}
		else if (found->state & k_friend_invited_us)
		{
			if (memcmp(&found->session, g_online_no_session, 8) == 0)
			{
				found->state &= ~k_friend_invited_us;
				result = 0;
			}
			else if (memcmp(&found->session, &who->session, 8) == 0)
			{
				result = friends_new_message(k_presence_answer_invitation, k_request_invite_answer, &reply);
				if (FAILED(result))
					goto done;
				reply->user_id = players[player].user_id;
				reply->target = who->id;
				reply->target_session = who->session;
				players[player].flags |= k_player_friends_changed;
				if (answer == k_invite_no)
				{
					reply->accepted = 0;
					friends_clear_invitation(players[player].friends, who->id, who->session);
				}
				else if (answer == k_invite_yes)
				{
					reply->accepted = 1;
					if (who->title_id != title_id || title_id == k_test_title)
					{
						result = friends_save_invitation(player, who);
						if (FAILED(result))
							goto done;
					}
					friends_clear_invitation(players[player].friends, who->id, who->session);
					friends_forget_our_invitations(players[player].friends);
					players[player].flags |= k_player_friends_changed;
					SetEvent(players[player].task->event);
				}
				result = friends_send_message(reply, k_request_invite_answer, k_answer_room, friends_task, k_presence_server, 0);
			}
			else
				result = 0;
		}
		else
			result = 0;
	}
	else
		result = k_friends_not_started;
done:
	return result;
}
