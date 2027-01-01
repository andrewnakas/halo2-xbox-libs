// Fills tables and records of the game with constants: empty bounds, the input axes of the cameras, the engines of the multiplayer games,
// the modes of the headsets, the voice channels, four records whose purpose is unknown, and what a projectile does by default when it hits
// something. Each function stands for itself; begin with set_game_engine_table.
// _cinit (src/xapilib/startup.cpp) calls these functions before the game starts, see initializers_lib.h.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

#define k_highest_float 3.40282347e+38f

struct s_bounds3d { float x0, x1, y0, y1, z0, z1; };   // a box: 0 the lowest, 1 the highest value of each axis
CHECK_SIZE(s_bounds3d, 0x18);
extern s_bounds3d g_math_empty_bounds;

// Sets the bounds of nothing: each minimum is the largest number and each maximum the lowest, so that the first point put into them sets
// both.
// @retail 0x376f00
void set_math_empty_bounds()
{
	g_math_empty_bounds.x0 = k_highest_float;
	g_math_empty_bounds.x1 = -k_highest_float;
	g_math_empty_bounds.y0 = k_highest_float;
	g_math_empty_bounds.y1 = -k_highest_float;
	g_math_empty_bounds.z0 = k_highest_float;
	g_math_empty_bounds.z1 = -k_highest_float;
}

// How an input axis of the cameras is set up. Only initial_value is ever read.
struct s_camera_axis_defaults           // 0x20 bytes
{
	long indices[3];                // 0x0: its inputs, or k_none. Which inputs the numbers mean is unknown
	float scale;                    // 0xc
	float initial_value;            // 0x10
	float minimum, maximum;         // 0x14, 0x18
	bool enabled;                   // 0x1c
};
CHECK_SIZE(s_camera_axis_defaults, 0x20);
extern s_camera_axis_defaults g_camera_axis_defaults_table[4];

#define AXIS(i) g_camera_axis_defaults_table[i]
// Gives axis `i` two inputs and the usual scale; it begins with 0.
#define SET_AXIS_INPUTS(i, first, second) \
	AXIS(i).indices[0] = first; AXIS(i).indices[1] = second; AXIS(i).indices[2] = k_none; \
	AXIS(i).scale = 0.075f; AXIS(i).initial_value = 0.0f;
// Lets axis `i` take any value.
#define SET_AXIS_WITHOUT_LIMITS(i, is_enabled) \
	AXIS(i).minimum = -k_highest_float; AXIS(i).maximum = k_highest_float; AXIS(i).enabled = is_enabled;

// Sets up the four input axes of the cameras. The inputs and the scale of the first one are finished at compile time.
// @retail 0x377420
void set_camera_axis_defaults_table()
{
	SET_AXIS_WITHOUT_LIMITS(0, true)
	SET_AXIS_INPUTS(1, 6, 7)
	SET_AXIS_WITHOUT_LIMITS(1, false)
	SET_AXIS_INPUTS(2, 1, 0)
	SET_AXIS_WITHOUT_LIMITS(2, true)
	SET_AXIS_INPUTS(3, 3, 2)
	SET_AXIS_WITHOUT_LIMITS(3, true)
}

// The kinds of multiplayer games: places in the table of engines. An engine is the object with the rules of one kind.
enum e_engine
{
	_engine_none,                   // no multiplayer game runs
	_engine_capture_the_flag,
	_engine_slayer,
	_engine_oddball,
	_engine_king_of_the_hill,
	_engine_juggernaut = 7,         // no kind has the number 5 or 6
	_engine_territories,
	_engine_assault,
	_engine_invalid,
	k_engine_count
};

struct s_game_engine;
extern s_game_engine *g_game_engine_ctf_assault, *g_kill_scoring_mode_engine, *g_ball_possession_mode_engine,
	*g_game_engine_hill, *g_juggernaut_game_engine, *g_territories_mode_engine;
extern s_game_engine *g_game_engine_table[k_engine_count];

// Sets the engine of each kind of multiplayer game. Capture the flag and assault share one.
// @retail 0x378500
void set_game_engine_table()
{
	g_game_engine_table[_engine_capture_the_flag] = g_game_engine_ctf_assault;
	g_game_engine_table[_engine_slayer] = g_kill_scoring_mode_engine;
	g_game_engine_table[_engine_oddball] = g_ball_possession_mode_engine;
	g_game_engine_table[_engine_king_of_the_hill] = g_game_engine_hill;
	g_game_engine_table[_engine_juggernaut] = g_juggernaut_game_engine;
	g_game_engine_table[_engine_territories] = g_territories_mode_engine;
	g_game_engine_table[_engine_assault] = g_game_engine_ctf_assault;
	g_game_engine_table[_engine_invalid] = 0;
}

// What the headset at a controller is used for.
enum e_headset_mode
{
	_headset_off,
	_headset_loopback,              // the players hear their own voice; the game never chooses it
	_headset_chat,
	_headset_voice_mail,
	k_headset_mode_count
};
#include "voice_modes.h"
extern void *g_voice_processing_mode_table[k_headset_mode_count];

// Sets which mode of the voice library belongs to each use of a headset.
// @retail 0x3769f0
void set_voice_processing_mode_table()
{
	g_voice_processing_mode_table[_headset_off] = g_inactive_mode;
	g_voice_processing_mode_table[_headset_loopback] = g_loopback_mode;
	g_voice_processing_mode_table[_headset_chat] = g_chat_mode;
	g_voice_processing_mode_table[_headset_voice_mail] = g_mail_mode;
}

struct s_voice_channel                  // 0x170 bytes
{
	bool active;                    // 0x0: it takes speech
	byte pending_speech[0x16f];     // speech waiting to go out and its recipients
};
CHECK_SIZE(s_voice_channel, 0x170);
struct s_voice_channels
{
	bool initialized;               // 0x0: the voice chat has opened the channels
	byte pad_1[3];
	s_voice_channel channels[16];   // 0x4, by player
};
CHECK_SIZE(s_voice_channels, 0x1704);
extern s_voice_channels g_voice_channels;

// Marks the voice channels of all players as closed. They are opened when the voice chat starts.
// @retail 0x3769c0
void construct_voice_channels()
{
	s_voice_channel *channel = g_voice_channels.channels;
	for (long count = COUNT(g_voice_channels.channels); count != 0; count--, channel++)
		channel->active = false;
	g_voice_channels.initialized = false;
}

struct s_numbered_record                // 0xc bytes
{
	long number;                    // 0x0: 0 until this code runs
	long unused_4;                  // 0x4: always -1
	long unused_8;                  // 0x8: always 0
};
CHECK_SIZE(s_numbered_record, 0xc);
extern s_numbered_record g_numbered_records[4];
extern long g_next_record_number;        // begins with 250

// Gives four records the numbers 250 to 253. Nothing else in the executable refers to them.
// @retail 0x376430
void set_numbered_records()
{
	for (long i = 0; i < COUNT(g_numbered_records); i++)
		g_numbered_records[i].number = g_next_record_number++;
}

// A tag is one record of the game's data, for example the definition of a projectile. A reference names one by its kind, four letters, and
// its index, or k_none
struct s_tag_reference { dword group; long index; };
CHECK_SIZE(s_tag_reference, 0x8);
#define k_effect_tag 'effe'
#define SET_NO_EFFECT(reference) \
	reference.group = k_effect_tag; \
	reference.index = k_none

struct s_bounds { float lower, upper; };
CHECK_SIZE(s_bounds, 0x8);

enum e_response
{
	_response_detonate,
	_response_vanish,
	_response_pass_through,
	_response_attach,               // it sticks to what it has hit
	_response_bounce,
	_response_bounce_with_minimum_damage_afterward,
	_response_vanish_with_bounce_effects
};

enum { _scale_effects_by_damage, _scale_effects_by_angle };

// What a projectile does when it hits one kind of material.
struct s_material_response              // 0x58 bytes
{
	word flags;                     // 0x0
	short response;                 // 0x2: an e_response
	s_tag_reference effect;         // 0x4
	long unused_c;                  // 0xc: zero in the fallback response
	short material_index;           // 0x10: the material
	short unused_12;               // 0x12: zero in the fallback response
	struct                          // another response, taken by chance and for some angles and speeds only
	{
		short response;         // 0x14: an e_response
		word flags;             // 0x16: 1 only for a hit on a biped or vehicle, 2 only for any other
		float chance;           // 0x18: 0 never, 1 whenever the other tests pass
		s_bounds angle;         // 0x1c: between the path and the surface, in radians. An upper bound of 0 allows all
		s_bounds velocity;      // 0x24: in world units a second. The same
		s_tag_reference effect; // 0x2c
	} potential;
	short scale_effects_by;         // 0x34: what sets the strength of the effects, _scale_effects_by_damage or _scale_effects_by_angle
	short unused_36;               // 0x36: zero in the fallback response
	float angular_noise;            // 0x38: the most by which chance changes the angle, in radians
	float velocity_noise;           // 0x3c: the most by which chance changes the speed
	s_tag_reference other_effect;   // 0x40
	float initial_friction;         // 0x48: the part of the speed that is lost when it goes through an object
	float unused_4c;               // 0x4c: zero in the fallback response
	float parallel_friction;        // 0x50: the part that is lost along the surface when it bounces
	float perpendicular_friction;   // 0x54: the part that is lost toward the surface
};
CHECK_SIZE(s_material_response, 0x58);
extern s_material_response g_projectile_impact_fallback;
extern short g_havok_default_material_index;      // the game's own sources define it

// Sets what a projectile does when its tag has no response for the material that it hits, nor for a parent of that material: it
// detonates, and the response adds no effects.
// @retail 0x376dd0
void construct_projectile_impact_fallback()
{
	g_projectile_impact_fallback.flags = 0;
	g_projectile_impact_fallback.response = _response_detonate;
	SET_NO_EFFECT(g_projectile_impact_fallback.effect);
	g_projectile_impact_fallback.unused_c = 0;
	g_projectile_impact_fallback.material_index = g_havok_default_material_index;
	g_projectile_impact_fallback.unused_12 = 0;
	g_projectile_impact_fallback.potential.response = _response_detonate;
	g_projectile_impact_fallback.potential.flags = 0;
	g_projectile_impact_fallback.potential.chance = 0.0f;
	g_projectile_impact_fallback.potential.angle.lower = 0.0f;
	g_projectile_impact_fallback.potential.angle.upper = 0.0f;
	g_projectile_impact_fallback.potential.velocity.lower = 0.0f;
	g_projectile_impact_fallback.potential.velocity.upper = 0.0f;
	SET_NO_EFFECT(g_projectile_impact_fallback.potential.effect);
	g_projectile_impact_fallback.scale_effects_by = _scale_effects_by_damage;
	g_projectile_impact_fallback.unused_36 = 0;
	g_projectile_impact_fallback.angular_noise = 0.0f;
	g_projectile_impact_fallback.velocity_noise = 0.0f;
	SET_NO_EFFECT(g_projectile_impact_fallback.other_effect);
	g_projectile_impact_fallback.initial_friction = 0.0f;
	g_projectile_impact_fallback.unused_4c = 0.0f;
	g_projectile_impact_fallback.parallel_friction = 0.0f;
	g_projectile_impact_fallback.perpendicular_friction = 0.0f;
}
