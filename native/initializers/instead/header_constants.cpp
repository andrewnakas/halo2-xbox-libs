//== #define k_sound_delay_per_unit
// The old compiler calculated this with the 53 bits of a double and rounded once. gcc does it with floats, before the program runs, whatever its options say.
#define k_sound_delay_per_unit ((double)k_meters_per_unit * 1000.0f / k_speed_of_sound)
