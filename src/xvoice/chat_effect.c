// Chat codec: the voice effect of a voice mask, and its two forms, that of the caller (with a check sum) and that of the encoder.
// @flags /O2
#include "chat_codec.h"

// Head of an effect: two constants, whose names are only a guess. Nothing compares them.
#define k_effect_kind 0x1811
#define k_effect_version 0x30100       // both numbers of `version`

// The check sum of an effect: the sum of its head.
static __forceinline dword voice_effect_sum_head(const s_voice_effect *effect)
{
	dword sum = effect->kind;
	int i;

	for (i = 0; i < 2; i++)
		sum += effect->version[i];
	return sum;
}

// Makes the effect for a mask and writes it in the caller's form, with its check sum. Returns 0, k_chat_codec_error_effect if
// `effect` is null, or k_chat_codec_error_mask if `mask` is. As in the original gain_change and the unnamed values get
// whatever the stack holds; the encoder finds gain_change itself and does not use the others.
// @retail 0x33bf10
word voice_effect_from_mask(s_voice_effect_block *effect, const s_voice_mask *mask)
{
	word result = 0;
	s_voice_effect local;

	if (effect == 0)
		result = k_chat_codec_error_effect;
	else if (mask == 0)
		result = k_chat_codec_error_mask;
	else
	{
		local.kind = k_effect_kind;
		*(dword *)&local.version = k_effect_version;
		voice_effect_set(mask, &local);
		voice_effect_export(&local, effect);
	}
	return result;
}

// Turns the values of a mask, each 0 to 1 or negative for "leave it", into those of the effect: the frequency times 0.5 to
// 3.5, the envelope read at 0.65 to 1.5 times the frequency, a robot at 50 to 500 Hz, and how much voicing is left when
// whispering, 0 to 1. Returns 0.
// @retail 0x33c8d0
word voice_effect_set(const s_voice_mask *mask, s_voice_effect *effect)
{
	float value;

	effect->pitch_factor = effect->envelope_scale = 1.0f;
	effect->is_changed = 0;
	effect->is_robot = 0;
	effect->is_whisper = 0;
	effect->whisper_voicing = 0.0f;
	effect->robot_frequency = 0.0f;
	effect->robot_factor = 0.0f;
	if (mask->pitch >= 0.0f)
	{
		effect->is_changed = 1;
		effect->pitch_factor = mask->pitch;
		value = effect->pitch_factor * 3.0f + 0.5f;
		if (value < 0.5f)
			value = 0.5f;
		else if (value > 3.5f)
			value = 3.5f;
		effect->pitch_factor = value;
	}
	if (mask->spectrum >= 0.0f)
	{
		effect->is_changed = 1;
		effect->envelope_scale = mask->spectrum;
		value = effect->envelope_scale * 0.85f + 0.65f;
		if (value < 0.65f)
			value = 0.65f;
		else if (value > 1.5f)
			value = 1.5f;
		effect->envelope_scale = value;
	}
	if (mask->robot >= 0.0f)
	{
		effect->robot_factor = 0.0f;
		effect->robot_frequency = mask->robot;
		value = effect->robot_frequency * 450.0f + 50.0f;
		if (value < 50.0f)
			value = 50.0f;
		else if (value > 500.0f)
			value = 500.0f;
		effect->robot_frequency = value;
		effect->is_robot = 1;
	}
	if (mask->whisper >= 0.0f)
	{
		effect->whisper_voicing = mask->whisper;
		effect->is_whisper = 1;
		value = effect->whisper_voicing;
		if (value < 0.0f)
			value = 0.0f;
		else if (value > 1.0f)
			value = 1.0f;
		effect->whisper_voicing = value;
	}
	return 0;
}

// Copies an effect without its head and gain_change. Returns 0.
// @retail 0x33ca60
word voice_effect_copy(s_voice_effect *to, const s_voice_effect *from)
{
	to->is_robot = from->is_robot;
	to->is_whisper = from->is_whisper;
	to->is_changed = from->is_changed;
	to->envelope_scale = from->envelope_scale;
	to->pitch_factor = from->pitch_factor;
	to->field_10 = from->field_10;
	to->field_20 = from->field_20;
	to->field_28 = from->field_28;
	to->field_24 = from->field_24;
	to->field_14 = from->field_14;
	to->field_18 = from->field_18;
	to->field_1c = from->field_1c;
	to->robot_frequency = from->robot_frequency;
	to->robot_factor = from->robot_factor;
	to->whisper_voicing = from->whisper_voicing;
	return 0;
}

// Writes an effect in the caller's form, with the sum of its head, by which voice_effect_import recognizes it. Returns 0.
// @retail 0x33cad0
word voice_effect_export(const s_voice_effect *from, s_voice_effect_block *to)
{
	to->kind = from->kind;
	to->check_sum = voice_effect_sum_head(from);
	*(dword *)&to->version = *(dword *)&from->version;
	to->pitch_factor = from->pitch_factor;
	to->field_10 = from->field_10;
	to->envelope_scale = from->envelope_scale;
	to->gain_change = from->gain_change;
	to->field_28 = from->field_20;
	to->field_30 = from->field_28;
	to->field_2c = from->field_24;
	to->field_1c = from->field_14;
	to->field_20 = from->field_18;
	to->field_24 = from->field_1c;
	to->is_changed = from->is_changed;
	to->is_robot = from->is_robot;
	to->is_whisper = from->is_whisper;
	to->whisper_voicing = from->whisper_voicing;
	to->robot_factor = from->robot_factor;
	to->robot_frequency = from->robot_frequency;
	return 0;
}

// Reads an effect from the caller's form. Returns 0, or k_chat_codec_error_check_sum if the sum is wrong; `to` is filled then,
// too. The sum covers only the head, not the values. An effect of zeros only is right, too, and changes nothing.
// @retail 0x33cb70
word voice_effect_import(const s_voice_effect_block *from, s_voice_effect *to)
{
	dword result = 0;

	to->kind = from->kind;
	to->check_sum = from->check_sum;
	*(dword *)&to->version = *(dword *)&from->version;
	to->pitch_factor = from->pitch_factor;
	to->field_10 = from->field_10;
	to->envelope_scale = from->envelope_scale;
	to->gain_change = from->gain_change;
	to->field_20 = from->field_28;
	to->field_28 = from->field_30;
	to->field_24 = from->field_2c;
	to->field_14 = from->field_1c;
	to->field_18 = from->field_20;
	to->field_1c = from->field_24;
	to->is_changed = from->is_changed;
	to->is_robot = from->is_robot;
	to->is_whisper = from->is_whisper;
	to->whisper_voicing = from->whisper_voicing;
	to->robot_factor = from->robot_factor;
	to->robot_frequency = from->robot_frequency;
	if (voice_effect_sum_head(to) != from->check_sum)
		result = k_chat_codec_error_check_sum;
	return (word)result;
}
