// The answers to our probes (probes.cpp), and the times and rates that come out of them. Begin with probe_receive_answer for
// consoles and probe_receive_channel_answer for servers; probe_fill_quality makes the results.
// @flags /O1 /Oi /Ob1
#include "xnet.h"
#include "layout_checks.h"

extern "C" long __stdcall MulDiv(long number, long numerator, long denominator);

struct s_channel_reply            // the answer to a probe through a channel; the fields are those of s_reply_message
{
	s_attribute header;
	s_block8 set_id;              // 0x4
	word target;                  // 0xc
	byte probe;                   // 0xe
	byte flags;                   // 0xf
	dword delay;                  // 0x10
	dword gap;                    // 0x14
	byte data[1];                 // 0x18
};
CHECK_SIZE(s_channel_reply, 0x1c);

enum                              // of the rates, in bits per second
{
	k_highest_result = 10000000,
	k_group_width = 5000,         // rates that lie closer together make a group
};

// Finds the set of probes with this id and stores it in `set`. False if there is none.
__forceinline bool find_set(const c_stack *stack, const s_block8 *id, s_probe_set *&set)
{
	for (set = stack->probe_sets; set != 0; set = set->next)
		if (memcmp(&set->id, id, sizeof(set->id)) == 0)
			break;
	return set != 0;
}

// Notes the answer to the second probe of a pair, unless it is there already. True if it is a new one and the first answer is there, too, so
// that the pair counts. The time there and back is measured from the start of the pair, so the gap between the two probes is taken off it,
// as is the time that the other side has waited and, if the first answer is there, the gap between the two answers. If the answers
// have changed places on the way, the pair never counts, because a first answer that comes later is ignored; but the time and the
// gap of the second one stay. Each counts if it is positive and any pair of this target is complete.
__forceinline bool note_second_answer(c_stack *stack, s_probe *probe, const int64 &now, const dword &delay, const dword &gap)
{
	if (probe->second_time != 0)
		return false;
	probe->second_time = now;
	probe->times[1] = stack->microseconds_between(&now, &probe->sent_time);
	probe->times[1] -= MIN(probe->times[1], delay);
	probe->up_gap = gap;
	probe->times[1] -= MIN(probe->times[1], probe->up_gap);
	if (probe->first_time == 0)
		return false;
	probe->down_gap = stack->microseconds_between(&now, &probe->first_time);
	probe->times[1] -= MIN(probe->times[1], probe->down_gap);
	return true;
}

// Notes the answer to the first probe of a pair, unless one of the two answers is there already.
__forceinline void note_first_answer(c_stack *stack, s_probe *probe, const int64 &now, const dword &delay)
{
	if (probe->first_time != 0 || probe->second_time != 0)
		return;
	probe->first_time = now;
	probe->times[0] = stack->microseconds_between(&now, &probe->sent_time);
	probe->times[0] -= MIN(probe->times[0], delay);
}

// Goes on after a complete pair: with the next pair, until enough of them have come or been sent; then it asks for the data, or
// the target is finished if there is none. `flags`: k_probe_... of the answer.
__forceinline void go_on_after_pair(c_stack *stack, s_probe_set *set, s_probe_target *target, const byte &flags)
{
	if (target->received < set->wanted_count && target->sent < set->probe_count)
		stack->probe_set_state(set, target, k_target_measuring);
	else
		stack->probe_set_state(set, target, flags & k_probe_no_data ? k_target_done : k_target_data);
	stack->probe_send_next(set);
}

// Takes the answer of a console to a probe and checks it; a bad one is ignored. An answer has either the data that the console
// wants to tell, with which its target is finished, or the times of one probe. The answer to the second probe completes a pair if
// the first one is there; then the target wants another pair, or the data, or is finished, and the set may send its next probe.
// @retail 0x3d87e6
void c_stack::probe_receive_answer(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	int64 now;
	read_time(&now);
	s_reply_message *message = (s_reply_message *)data;
	if (message->header.size < k_reply_head_size)
		return;
	// does the answer belong to a question that is still open?
	s_probe_set *set;
	if (!find_set(this, &message->set_id, set))
		return;
	if (message->target >= set->target_count)
		return;
	s_probe_target *target = &set->targets[message->target];
	if (target->state == k_target_new || target->state == k_target_done || target->in_channel != 0)
		return;
	dword with_data = message->flags & k_probe_has_data;
	if (set->probe_count == 0 && !with_data)
		return;
	if (message->padding > (with_data ? (long)sizeof(s_block8) - 1 : 0))
		return;
	// the data is filled up to whole blocks for the cipher; an answer with times has none
	dword secret_size = message->header.size - k_reply_head_size;
	dword data_size = secret_size - message->padding;
	if (!with_data)
	{
		if (secret_size > 0)
			return;
	}
	else if (message->padding > secret_size || secret_size % sizeof(s_block8) || data_size > (dword)parameters.probe_data_size * k_probe_data_unit)
		return;
	// is it signed with the key of that console? Then the data can be decrypted
	if (!hmac_is_right(target->key, sizeof(target->key), message, k_reply_signed_size, message->data, secret_size, message->digest, sizeof(message->digest)))
		return;
	if (secret_size > 0)
		cipher_run(0, target->cipher_key, sizeof(target->cipher_key), &message->set_id, message->data, secret_size);
	s_quality *result = &set->results.targets[message->target];

	if (with_data)
	{
		// the end: the console has said all
		result->flags |= k_quality_answered;
		if (message->flags & k_probe_refused)
			result->flags |= k_quality_refused;
		if (data_size > 0)
		{
			memcpy(target->data, message->data, data_size);
			result->flags |= k_quality_has_data;
		}
		probe_set_event(set);
		result->data = target->data;
		result->data_size = (word)data_size;
		probe_set_state(set, target, k_target_done);
	}
	else
	{
		// the times of one probe
		dword count = MIN(set->probe_count, target->sent);
		if (message->probe >= count)
			return;
		s_probe *probe = &target->probes[message->probe];
		if (message->flags & k_probe_second)
		{
			if (!note_second_answer(this, probe, now, message->delay, message->gap))
				return;
			// the pair is complete: the next probes go to where the answers come from
			target->address = address.value;
			target->port = port;
			target->received++;
			result->flags |= k_quality_answered;
			probe_set_event(set);
			result->received = (byte)target->received;
			go_on_after_pair(this, set, target, message->flags);
		}
		else
			note_first_answer(this, probe, now, message->delay);
	}
}

// Takes the answer of a server through its channel, as probe_receive_answer that of a console. With k_probe_large_packets it also
// works out a first result when half as many pairs are complete as are wanted (rounded down). The channel has checked and decrypted the
// message already.
// @retail 0x3d8bc0
void c_stack::probe_receive_channel_answer(s_packet *packet, s_channel *channel, void *data, dword size)
{
	int64 now;
	read_time(&now);
	s_channel_reply *message = (s_channel_reply *)data;
	if (message->header.size != size || size < k_channel_reply_head_size)
		return;
	// does the answer belong to a question that is still open?
	s_probe_set *set;
	if (!find_set(this, &message->set_id, set))
		return;
	if (message->target >= set->target_count)
		return;
	s_probe_target *target = &set->targets[message->target];
	if (target->in_channel == 0 || target->channel != channel || (target->state != k_target_measuring && target->state != k_target_data))
		return;
	byte flags = message->flags;
	dword with_data = flags & k_probe_has_data;
	dword probe_count = set->probe_count;
	if (probe_count == 0 && !with_data)
		return;
	dword data_size = size - k_channel_reply_head_size;
	if (!with_data)
	{
		if (data_size > 0)
			return;
	}
	else if (data_size > (dword)parameters.probe_data_size * k_probe_data_unit)
		return;
	// with data it ends the target, otherwise it is one of a pair of answers
	s_quality *result = &set->results.targets[message->target];
	if (with_data)
	{
		if (!(result->flags & k_quality_answered))
		{
			result->flags |= k_quality_answered;
			probe_set_event(set);
		}
		if (data_size > 0)
		{
			memcpy(target->data, message->data, data_size);
			result->flags |= k_quality_has_data;
		}
		if (message->flags & k_probe_refused)
			result->flags |= k_quality_refused;
		result->data = target->data;
		result->data_size = (word)data_size;
		probe_set_state(set, target, k_target_done);
	}
	else
	{
		dword count = MIN(probe_count, target->sent);
		if (message->probe >= count)
			return;
		s_probe *probe = &target->probes[message->probe];
		if (flags & k_probe_second)
		{
			if (!note_second_answer(this, probe, now, message->delay, message->gap))
				return;
			target->received++;
			if (!(result->flags & k_quality_answered))
			{
				result->flags |= k_quality_answered;
				probe_set_event(set);
			}
			result->received = (byte)target->received;
			if ((set->flags & k_probe_large_packets) && target->received == set->wanted_count / 2)
			{
				probe_fill_quality(set, target);
				result->flags |= k_quality_half;
				probe_set_event(set);
			}
			go_on_after_pair(this, set, target, message->flags);
		}
		else
			note_first_answer(this, probe, now, message->delay);
	}
}

// Takes the answer of a console to our invitation: from now on the probes go to the address that it comes from. A bad answer is
// ignored.
// @retail 0x3d8af1
void c_stack::probe_receive_invitation(s_packet *packet, s_ip_address address, word port, void *data, dword size)
{
	s_invite_message *message = (s_invite_message *)data;
	s_probe_set *set;
	if (!find_set(this, &message->set_id, set))
		return;
	if (message->target >= set->target_count)
		return;
	s_probe_target *target = &set->targets[message->target];
	if (target->state != k_target_inviting || target->in_channel != 0 || memcmp(&target->key_id, &message->key_id, sizeof(target->key_id)) != 0)
		return;
	if (!hmac_is_right(target->key, sizeof(target->key), message, k_invite_signed_size, message + 1, message->size - sizeof(*message),
		message->digest, sizeof(message->digest)))
		return;
	target->address = address.value;
	target->port = port;
	if (target->sent < set->probe_count)
		probe_set_state(set, target, k_target_measuring);
	else
		probe_set_state(set, target, k_target_data);
	probe_send_next(set);
}

// Fills in the result of a target from what was measured so far: the shortest and the middle time there and back, in
// milliseconds, and the rates in both directions. Without a complete pair the times are k_time_unknown and the rates stay 0.
// @retail 0x3d7dae
void c_stack::probe_fill_quality(s_probe_set *set, s_probe_target *target)
{
	s_quality *result = &set->results.targets[target - set->targets];
	result->best_time = k_time_unknown;
	result->middle_time = k_time_unknown;
	if (target->received > 0)
	{
		// the positive times in microseconds, including those of incomplete pairs
		dword *out = set->sort_room;
		s_probe *probe = target->probes;
		dword probe_count = set->probe_count;
		for (dword i = 0; i < probe_count; i++, probe++)
		{
			if (probe->times[0] > 0)
				*out++ = probe->times[0];
			if (probe->times[1] > 0)
				*out++ = probe->times[1];
		}
		dword count = out - set->sort_room;
		if (count != 0)
		{
			if (count > 1)
				sort(set->sort_room, count);
			dword time = (median(set->sort_room, count) + 500) / 1000;    // rounds to milliseconds
			result->middle_time = (word)MIN(time, k_time_unknown);
			time = (set->sort_room[0] + 500) / 1000;
			result->best_time = (word)MIN(time, k_time_unknown);
		}
		result->up_rate = probe_rate(set, target, 0);
		result->down_rate = probe_rate(set, target, 1);
		if (result->up_rate > send_rate && send_rate > 0)
			result->up_rate = send_rate;
	}
}

// Gives the rate to a target, or with `down` the rate back, in bits per second. Each pair of packets gives a value: the size of
// the second one over the gap between arrivals. Only positive gaps count. One or two rates give the median. More go into
// groups of values that lie close together, and the group counts whose mean is nearest to all the others. As in the original it
// is not checked whether any pair has such a time: if the other side reports a gap of 0 for all of them, the rate is made of a
// number that is left in `sort_room` and the one in front of it.
// @retail 0x3d72ec
dword c_stack::probe_rate(s_probe_set *set, s_probe_target *target, long down)
{
	// a rate for each pair
	dword bits;    // of the second packet of a pair
	s_probe *probes = target->probes;
	dword probe_count = set->probe_count;
	dword *out = set->sort_room;
	if (target->in_channel != 0)
		bits = down ? WIRE_BITS(k_channel_answer_size) : WIRE_BITS(k_channel_probe_size);
	else
		bits = down ? WIRE_BITS(k_answer_packet_size) : WIRE_BITS(k_probe_packet_size);
	for (dword i = 0; i < probe_count; i++)
	{
		dword gap = down ? probes[i].down_gap : probes[i].up_gap;
		if (gap > 0)
		{
			dword sent_bits = bits;
			if (!down && (set->flags & k_probe_large_packets) && target->in_channel != 0 && (i & 1))
				sent_bits += k_large_probe_extra * 8;
			dword rate = MulDiv(sent_bits, k_second_microseconds, gap);
			*out++ = MIN(rate, k_highest_result);
		}
	}

	dword count = out - set->sort_room;
	dword *rates = set->sort_room;
	sort(rates, count);
	if (count <= 2)
		return median(rates, count);

	// the groups, and the mean value of each
	s_probe_group *group = set->groups - 1;
	dword group_count = 0;
	dword limit = 0;
	for (dword i = 0; i < count; i++, rates++)
	{
		dword value = *rates;
		if (value >= limit)
		{
			if (group_count > 0)
				group->value /= group->count;
			group++;
			group_count++;
			group->distance = 0;
			group->value = value;
			group->count = 1;
			limit = value + k_group_width;
		}
		else
		{
			group->value += value;
			group->count++;
		}
	}
	group->value /= group->count;
	s_probe_group *groups = set->groups;
	if (group_count == 1)
		return groups->value;

	// the distance of each group: from its mean to the mean of each other group, once for each value in that one. The group with the smallest
	// distance counts; if there are several, the median of their means
	qword best = (qword)-1;
	for (dword i = 0; i < group_count; i++)
	{
		dword value = groups[i].value;
		for (dword j = 0; j < group_count; j++)
		{
			dword difference = value > groups[j].value ? value - groups[j].value : groups[j].value - value;
			groups[i].distance += (qword)difference * groups[j].count;
		}
		if (best > groups[i].distance)
			best = groups[i].distance;
	}
	dword *means_end = set->sort_room;
	group = groups;
	for (dword i = 0; i < group_count; i++, group++)
		if (group->distance == best)
			*means_end++ = group->value;
	return median(set->sort_room, means_end - set->sort_room);
}

// Gives the median of sorted numbers: the one in the middle, for an even count the mean of the two in the middle. There must be
// at least one.
// @retail 0x3d724b
dword c_stack::median(const dword *numbers, dword count)
{
	const dword *middle = numbers + count / 2;
	if (count & 1)
		return *middle;
	return (middle[-1] + middle[0]) / 2;
}

// Sorts numbers, the smallest first: a shell sort, which first sorts numbers that lie `gap` places apart, in the last pass all. As in the
// original a pass with a larger gap only takes the numbers at its multiples and leaves those between them where they are; the last one, with a
// gap of 1, puts everything right.
// @retail 0x3d726d
void c_stack::sort(dword *numbers, long count)
{
	long gap;
	for (gap = 1; gap <= count / 9; gap = gap * 3 + 1)
		;
	for (; gap > 0; gap /= 3)
		for (long i = gap; i < count; i += gap)
		{
			dword value = numbers[i];
			long j = i;
			while (j >= gap && numbers[j - gap] > value)
			{
				numbers[j] = numbers[j - gap];
				j -= gap;
			}
			numbers[j] = value;
		}
}
