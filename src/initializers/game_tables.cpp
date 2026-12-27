// Tables and records of the game that start-up code fills with constants: empty bounds, the input axes of the cameras, the engines of the
// multiplayer games, the modes of the headsets, the voice channels, the response of a projectile without one.
// @flags /O2 /arch:SSE
#include "initializers_lib.h"
#include "layout_checks.h"

#define k_highest_float 3.40282347e+38f

struct s_bounds3d { float x0, x1, y0, y1, z0, z1; };   // the lowest and the highest value of each axis
CHECK_SIZE(s_bounds3d, 0x18);
extern s_bounds3d g_math_empty_bounds;

// Bounds of nothing: each minimum is the largest number and each maximum the lowest, so that the first point sets both.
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

// how an input axis of the cameras is set up. Only initial_value is ever read
struct s_camera_axis_defaults           // 0x20 bytes
{
	long indices[3];                // 0x0: inputs, or NONE
	float scale;                    // 0xc
	float initial_value;            // 0x10
	float minimum, maximum;         // 0x14
	bool enabled;                   // 0x1c
};
CHECK_SIZE(s_camera_axis_defaults, 0x20);
extern s_camera_axis_defaults g_camera_axis_defaults_table[4];

#define AXIS(i) g_camera_axis_defaults_table[i]
#define SET_AXIS_INPUTS(i, first, second) \
	AXIS(i).indices[0] = first; AXIS(i).indices[1] = second; AXIS(i).indices[2] = k_none; \
	AXIS(i).scale = 0.075f; AXIS(i).initial_value = 0.0f;
#define SET_AXIS_WITHOUT_LIMITS(i, is_enabled) \
	AXIS(i).minimum = -k_highest_float; AXIS(i).maximum = k_highest_float; AXIS(i).enabled = is_enabled;

// The four input axes of the cameras. The inputs and the scale of the first one are finished at compile time.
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

// the kinds of multiplayer games; 0, 5 and 6 have no engine
#define k_engine_capture_the_flag 1
#define k_engine_slayer           2
#define k_engine_oddball          3
#define k_engine_king_of_the_hill 4
#define k_engine_juggernaut       7
#define k_engine_territories      8
#define k_engine_assault          9
#define k_engine_invalid          10
#define k_engine_count            11

struct s_game_engine;
extern s_game_engine *g_game_engine_ctf_assault, *g_kill_scoring_mode_engine, *g_ball_possession_mode_engine,
	*g_game_engine_hill, *g_juggernaut_game_engine, *g_territories_mode_engine;
extern s_game_engine *g_game_engine_table[k_engine_count];

// The engine of each kind of multiplayer game. Capture the flag and assault share one.
// @retail 0x378500
void set_game_engine_table()
{
	g_game_engine_table[k_engine_capture_the_flag] = g_game_engine_ctf_assault;
	g_game_engine_table[k_engine_slayer] = g_kill_scoring_mode_engine;
	g_game_engine_table[k_engine_oddball] = g_ball_possession_mode_engine;
	g_game_engine_table[k_engine_king_of_the_hill] = g_game_engine_hill;
	g_game_engine_table[k_engine_juggernaut] = g_juggernaut_game_engine;
	g_game_engine_table[k_engine_territories] = g_territories_mode_engine;
	g_game_engine_table[k_engine_assault] = g_game_engine_ctf_assault;
	g_game_engine_table[k_engine_invalid] = 0;
}

extern void *const g_inactive_mode, *const g_loopback_mode, *const g_chat_mode, *const g_mail_mode;   // the voice library's
extern void *g_voice_processing_mode_table[4];

// The voice library's modes for the four modes that the game knows for a headset: off, loopback (never chosen), chat, voice mail.
// @retail 0x3769f0
void set_voice_processing_mode_table()
{
	g_voice_processing_mode_table[0] = g_inactive_mode;
	g_voice_processing_mode_table[1] = g_loopback_mode;
	g_voice_processing_mode_table[2] = g_chat_mode;
	g_voice_processing_mode_table[3] = g_mail_mode;
}

struct s_voice_channel                  // 0x170 bytes
{
	bool active;                    // 0x0
	byte unknown_1[0x16f];          // the packets that wait
};
CHECK_SIZE(s_voice_channel, 0x170);
struct s_voice_channels
{
	bool initialized;               // 0x0
	byte unknown_1[3];
	s_voice_channel channels[16];   // 0x4, by player
};
CHECK_SIZE(s_voice_channels, 0x1704);
extern s_voice_channels g_voice_channels;

// Marks the voice channels of all players as closed, and the whole as not started.
// @retail 0x3769c0
void construct_voice_channels()
{
	s_voice_channel *channel = g_voice_channels.channels;
	long count = 16;
	do
	{
		channel->active = false;
		channel++;
	} while (--count);          // a for loop with an index gives other code
	g_voice_channels.initialized = false;
}

struct s_numbered_record                // 0xc bytes
{
	long number;                    // 0x0: NONE until this code runs
	long unknown_4[2];              // zero
};
CHECK_SIZE(s_numbered_record, 0xc);
extern s_numbered_record g_numbered_records[4];
extern long g_next_record_number;           // begins with 250

// Gives four records the numbers 250 to 253. Nothing else in the executable uses them.
// @retail 0x376430
void set_numbered_records()
{
	for (long i = 0; i < 4; i++)
		g_numbered_records[i].number = g_next_record_number++;
}

#define k_effect_tag 'effe'

struct s_tag_reference { dword group; long index; };
CHECK_SIZE(s_tag_reference, 0x8);
struct s_bounds { float lower, upper; };
CHECK_SIZE(s_bounds, 0x8);
struct s_material_response              // 0x58 bytes
{
	word flags;                     // 0x0
	short response;                 // 0x2: 0 = it detonates
	s_tag_reference effect;         // 0x4
	long unknown_c;                 // 0xc
	short material_index;           // 0x10
	short unknown_12;
	struct                          // another response for some angles and speeds
	{
		short response;         // 0x14
		word flags;             // 0x16
		float chance;           // 0x18
		s_bounds angle;         // 0x1c
		s_bounds velocity;      // 0x24
		s_tag_reference effect; // 0x2c
	} potential;
	short scale_effects_by;         // 0x34
	short unknown_36;
	float angular_noise;            // 0x38
	float velocity_noise;           // 0x3c
	s_tag_reference other_effect;   // 0x40
	float initial_friction;         // 0x48
	float unknown_4c;
	float parallel_friction;        // 0x50
	float perpendicular_friction;   // 0x54
};
CHECK_SIZE(s_material_response, 0x58);
extern s_material_response g_projectile_impact_fallback;
extern short g_havok_default_material_index;

// What a projectile does when it hits a material for which its tag has no response: it detonates, without effects.
// @retail 0x376dd0
void construct_projectile_impact_fallback()
{
	g_projectile_impact_fallback.flags = 0;
	g_projectile_impact_fallback.response = 0;
	g_projectile_impact_fallback.effect.group = k_effect_tag;
	g_projectile_impact_fallback.effect.index = k_none;
	g_projectile_impact_fallback.unknown_c = 0;
	g_projectile_impact_fallback.material_index = g_havok_default_material_index;
	g_projectile_impact_fallback.unknown_12 = 0;
	g_projectile_impact_fallback.potential.response = 0;
	g_projectile_impact_fallback.potential.flags = 0;
	g_projectile_impact_fallback.potential.chance = 0.0f;
	g_projectile_impact_fallback.potential.angle.lower = 0.0f;
	g_projectile_impact_fallback.potential.angle.upper = 0.0f;
	g_projectile_impact_fallback.potential.velocity.lower = 0.0f;
	g_projectile_impact_fallback.potential.velocity.upper = 0.0f;
	g_projectile_impact_fallback.potential.effect.group = k_effect_tag;
	g_projectile_impact_fallback.potential.effect.index = k_none;
	g_projectile_impact_fallback.scale_effects_by = 0;
	g_projectile_impact_fallback.unknown_36 = 0;
	g_projectile_impact_fallback.angular_noise = 0.0f;
	g_projectile_impact_fallback.velocity_noise = 0.0f;
	g_projectile_impact_fallback.other_effect.group = k_effect_tag;
	g_projectile_impact_fallback.other_effect.index = k_none;
	g_projectile_impact_fallback.initial_friction = 0.0f;
	g_projectile_impact_fallback.unknown_4c = 0.0f;
	g_projectile_impact_fallback.parallel_friction = 0.0f;
	g_projectile_impact_fallback.perpendicular_friction = 0.0f;
}
