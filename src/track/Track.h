#ifndef LIVE_TRACK_H
#define LIVE_TRACK_H

#include "Edition.h"

enum { MAX_SECTIONS = 512, GRID_SIZE = 16, MODELS = 8 };
extern int numcars, selected_model;

// Rotate the set of paired drivers whenever the player changes model.
static inline int model_for( int driver )
{
    return (selected_model+driver) % MODELS;
}
struct CrossSection
{
    float distance, half_width, gravity, bank, turn, half_tangent;
    int center_grip, left_grip, right_grip;
};

struct FlightSection
{
    float height, pitch, roll, yaw, slope;
    int gap, moving;
    float run;
};

struct RacingLine
{
    float lane[4], speed, width, length;
    unsigned flags, left, right;
    float center[3], forward[3], lateral[3], shoulder[2];
};

extern int track_number, track_count;
extern struct CrossSection course[MAX_SECTIONS + 1];
extern struct FlightSection flight_path[MAX_SECTIONS];
extern struct RacingLine lines[MAX_SECTIONS];
extern char track_error[96];

// Check the speed and road flags at a moving joint.
int moving_departure( int ramp, int next, float speed );

// Load a track and its referenced texture banks without changing the race on failure.
int change_track( int number );

// Identify the branches where cars must use one of the lateral strips.
static inline int split_road( int section )
{
    return lines[section].width < 900 || (lines[section].flags & 0x20000);
}

// Run the TRACK5 flight regression without SDL.
int jump_check( void );

// Zero keeps the authored range. Car distances are in thousands of world units.
enum { MODEL_FULL, MODEL_SIMPLE, MODEL_SPRITE, MODEL_CHAIN, MODEL_MESH, MODEL_MODES };
enum { LAND_AUTO, LAND_ROWS, LAND_COLUMNS, LAND_ADAPT, LAND_FRONT, LAND_MODES };
struct RenderLimits
{
    int road, cars, scenery, model, threshold, hide_clouds, terrain_mode, light_uv;
    int affine, hide_buildings, hide_glass, hide_horizon, flat_walls, flat_land, flat_buildings, hide_shadows;
};

extern struct RenderLimits limits;
extern int race_scale;
extern int terrain_rows, terrain_width, terrain_active;

// Cycle one display option and return its short on-screen label.
const char *cycle_limit( int index );

// Describe the selected car representation.
const char *model_label( void );

// Return the start of the intermediate mesh band in thousands of camera units.
static inline int mesh_threshold( void )
{
    return limits.model == MODEL_CHAIN ? limits.threshold * 2 / 3 : limits.threshold;
}

extern int roof_uv, short_view, tour_check, bench_music;

#ifdef SPAN_STATS
extern int object_grid, face_overflow;

// Reset the per-object counters before a measured frame.
void start_objects( void );

// Write one measured frame to the object histogram log.
void finish_objects( int frame );
#endif

// Check steering, joins and airborne motion on TRACK5.
int check_motion( void );

// Run a complete race and check positions and service.
int test_session( void );

// Verify the solo race control path.
int check_solo( void );

// Reset the chase camera history.
void chase_reset( void );

// Select the wheel animation for the simulated car.
void wheel_pose( int driver, float distance, float speed );

// Set damage and motion for the current car's smoke trail.
void damage_pose( int driver, float health, float speed, int tick );

// Set the time step for the vertical camera transition.
void chase_interval( float seconds, int recovering );

// Cycle the two chase distances and both onboard views.
void chase_toggle( void );

// Temporarily look back while the driver holds the rear-view key.
void chase_rear( int active );

// Render the edited GSS replay and report the active camera record.
const unsigned char *show_intro_frame( int frame, int options, int *section, int *cut );

// Render the fixed reference view on TRACK5.
const unsigned char *intro_frame( int frame, int options, int *section );

// Read the engine speed of the driver followed by the intro.
float intro_rpm( int frame );

enum { INTRO_LAST = 1799, MAX_BENCH = 10, MAX_BENCH_CSV = 11, RACE_BENCH_CSV = 12 };
enum { BENCH_WARM = 5, BENCH_STRIDE = 10, BENCH_SAMPLES = (INTRO_LAST+1) / BENCH_STRIDE };

// Reproduce the same camera history in the timing and pixel-counting builds.
static inline int bench_frame( int sample, int stride )
{
    return sample < BENCH_WARM ? 1 + sample * 333 : stride / 2 + (sample-BENCH_WARM) * stride;
}


// Return a scaled route for the track selector.
int track_outline( int id, unsigned char points[][2] );

// Include height for the rotating course preview.
int track_preview( int id, unsigned char points[][2], short *altitude );


// Restore initial ramp phases at the start of a race.
void reset_ramps( void );

// Advance active track mechanisms on the physics timeline.
void advance_ramps( int milliseconds );

#endif
