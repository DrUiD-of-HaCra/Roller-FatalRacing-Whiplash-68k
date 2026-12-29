static int intro_number;
#include "Profile.h"
#include <proto/exec.h>
#include <proto/timer.h>
#include <stdlib.h>

struct Device *TimerBase;
static struct timerequest profile_timer;

// Release the profiler's own timer after SDL has stopped its audio callback.
static void close_profile_timer( void )
{
    CloseDevice( (struct IORequest *)&profile_timer );
    TimerBase = NULL;
}

// Shared SDL keeps its own timer private. ReadEClock needs a client handle.
static int open_profile_timer( void )
{
    if ( OpenDevice( TIMERNAME, UNIT_MICROHZ, (struct IORequest *)&profile_timer, 0 ) )
    {
        return 0;
    }
    TimerBase = profile_timer.tr_node.io_Device;
    if ( atexit( close_profile_timer ) )
    {
        close_profile_timer( );
        return 0;
    }
    return 1;
}

struct FrameStats perf;
int measuring;

static unsigned long frequency, mix_before, callback_before;
static unsigned long frame_serial, interval_frames, last_update, frame_begin;
static unsigned long previous_io, previous_start, frame_interval;
static int show_fps = 1;
static int show_profile, show_error, displayed_fps, bright, dark;
static FILE *recording;
static char csv_path[32], notice[60];
static Uint32 notice_start;

// Use the same mode name for the hotkey, profiler and CSV.
static const char *z_label( void )
{
#ifdef DEPTH16
    return "ZBUF Z16";
#else
    return z_mode == Z_OFF ? "ZBUF OFF" : (z_mode == Z_HYBRID ? "ZBUF HYBRID" : "ZBUF Z32");
#endif
}
static const char *metric_names[METRICS] = {
    "input", "physics", "ai", "collision", "audio", "camera", "prep", "commands", "sort", "scene",
    "sky", "road", "terrain", "props", "cars", "walls", "tex", "flat", "copy", "hud", "present", "overlay"
};
static unsigned long running_sum[METRICS+2], view[METRICS+2];
static unsigned long view_frames, view_polys, view_commands, sum_polys, sum_commands;
static int view_ready;

// Read the guest timer independently of the FPS sampling window.
unsigned long profile_time( void )
{
    struct EClockVal t;
    ReadEClock( &t );
    return t.ev_lo;
}

// Put a brief status message on the game surface in either video mode.
static void message( const char *text )
{
    snprintf( notice, sizeof( notice ), "%s", text );
    notice_start = SDL_GetTicks( );
}

// Convert EClock ticks to rounded microseconds without floating point formatting.
static unsigned long micros( unsigned long ticks )
{
    return (unsigned long)( (double)ticks * 1000000.0 / frequency + 0.5 );
}

// Close the logger at a frame boundary and preserve any write error.
static void stop_csv( void )
{
    if ( recording )
    {
        if ( fclose( recording ) != 0 )
        {
            show_error = 1;
        }
        recording = NULL;
        message( show_error ? "CSV WRITE ERROR" : "CSV SAVED" );
    }
    measuring = show_profile;
}

// Open a new log for every start, leaving earlier play sessions intact.
static void toggle_csv( void )
{
    static int next_log;
    if ( recording )
    {
        stop_csv( );
        return;
    }
    show_error = 0;
    while ( next_log < 1000 )
    {
        snprintf( csv_path, sizeof( csv_path ), "profile%03d.csv", next_log++ );
        FILE *old = fopen( csv_path, "rb" );
        if ( old )
        {
            fclose( old );
            continue;
        }
        recording = fopen( csv_path, "w" );
        break;
    }
    if ( !recording )
    {
        message( "CSV OPEN ERROR" );
        show_error = 1;
        return;
    }
    fprintf( recording, "frame,elapsed_ms,track,section,lap,fullscreen,fps,frame_us,interval_us,render_us,raster_us,steps,commands,tex_calls,flat_calls,mix_calls,mix_us,prev_csv_us" );
    for ( int i = 0; i < METRICS; ++i )
    {
        fprintf( recording, ",%s_us", metric_names[i] );
    }
    fprintf( recording, ",intro_frame,roof_uv,scene_rows,zbuf,road_sections,car_k,background_sections,car_lod,lod_k,clouds_off,mesh_k,terrain_rows,terrain_width,terrain_mode,land_uv_light,sprite_calls,mip_limit,mip_max,mip0,mip1,mip2,mip3,mip4,mip5,mip6,mip7,mip_bg,mip_walls,mip_road,mip_cars,seen_bg,seen_walls,seen_road,seen_cars\n" );
    if ( fflush( recording ) || ferror( recording ) )
    {
        show_error = 1;
        stop_csv( );
        return;
    }
    previous_io = 0;
    measuring = 1;
    message( csv_path );
}

// Refresh the title at most once per second during ordinary driving.
static void update_title( void )
{
    char caption[64];
    snprintf( caption, sizeof( caption ), "TRACK %02d  |  %d FPS", track_number, displayed_fps );
    SDL_WM_SetCaption( caption, "TRACK" );
}

// Discard partial timing windows when changing track or video mode.
static void reset_window( void )
{
    last_update = SDL_GetTicks( );
    previous_start = 0;
    interval_frames = 0;
    view_frames = 0;
    view_ready = 0;
    sum_polys = 0;
    sum_commands = 0;
    memset( running_sum, 0, sizeof( running_sum ) );
    displayed_fps = 0;
    update_title( );
}

// Start frame timing before event handling and sample asynchronous sound counters.
static void begin_frame( void )
{
    frame_begin = profile_time( );
    frame_interval = previous_start ? frame_begin - previous_start : 0;
    previous_start = frame_begin;
    mix_before = mix_total;
    callback_before = callbacks;
    memset( &perf, 0, sizeof( perf ) );
}

// Capture frame costs and flush the small CSV buffer about once per second.
static void finish_frame( int section, int lap, int fullscreen )
{
    static Uint32 flushed;
    unsigned long elapsed = profile_time( ) - frame_begin;
    unsigned long mix_ticks = mix_total - mix_before;
    unsigned long mix_count = callbacks - callback_before;
    Uint32 now = SDL_GetTicks( );
    Uint32 duration = now - last_update;
    ++interval_frames;
    ++frame_serial;
    if ( measuring )
    {
        ++view_frames;
        sum_polys += perf.textured + perf.flat;
        sum_commands += perf.commands;
        for ( int i = 0; i < METRICS; ++i )
        {
            running_sum[i] += perf.ticks[i];
        }
        running_sum[METRICS] += elapsed;
        running_sum[METRICS+1] += mix_ticks;
        if ( !view_ready || duration >= 1000 )
        {
            for ( int i = 0; i < METRICS + 2; ++i )
            {
                view[i] = micros( running_sum[i] ) / view_frames;
            }
            view_polys = sum_polys / view_frames;
            view_commands = sum_commands / view_frames;
            view_ready = 1;
        }
    }
    if ( duration >= 1000 )
    {
        displayed_fps = (1000*interval_frames+duration/2) / duration;
        update_title( );
        interval_frames = 0;
        last_update = now;
        view_frames = 0;
        sum_commands = 0;
        sum_polys = 0;
        memset( running_sum, 0, sizeof( running_sum ) );
    }
    if ( recording )
    {
        unsigned long io = profile_time( );
        unsigned long render = perf.ticks[CAMERA] + perf.ticks[PREP] + perf.ticks[SCENE];
        unsigned long raster = perf.ticks[TEX] + perf.ticks[FLAT];
        fprintf( recording, "%lu,%lu,%d,%d,%d,%d,%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu",
                 frame_serial, (unsigned long)now, track_number, section, lap, fullscreen, displayed_fps,
                 micros( elapsed ), micros( frame_interval ), micros( render ), micros( raster ),
                 perf.steps, perf.commands, perf.textured, perf.flat, mix_count, micros( mix_ticks ), previous_io );
        for ( int i = 0; i < METRICS; ++i )
        {
            fprintf( recording, ",%lu", micros( perf.ticks[i] ) );
        }
        fprintf( recording, ",%d,%d,%d,%s,%d,%d,%d,%s,%d,%d,%d,%d,%d,%d,%d,%lu,%d,%d", intro_number, roof_uv, half_rows ? 100 : 200,
                 z_label( ), limits.road, limits.cars, limits.scenery, model_label( ), limits.threshold, limits.hide_clouds,
                 limits.model == MODEL_MESH || limits.model == MODEL_CHAIN ? mesh_threshold( ) : 0, terrain_rows, terrain_width,
                 terrain_active, limits.light_uv, perf.sprite_calls, mip_limit, common_mip_width( ) );
        for ( int level = 0; level < 8; ++level )
        {
            fprintf( recording, ",%lu", perf.mip_faces[level] );
        }
        fprintf( recording, ",%d,%d,%d,%d,%u,%u,%u,%u\n",
                 mip_width[MIP_BG], mip_width[MIP_WALLS], mip_width[MIP_ROAD], mip_width[MIP_CARS],
                 perf.mip_seen[MIP_BG], perf.mip_seen[MIP_WALLS], perf.mip_seen[MIP_ROAD], perf.mip_seen[MIP_CARS] );
        if ( now - flushed >= 1000 )
        {
            flushed = now;
            if ( fflush( recording ) )
            {
                show_error = 1;
            }
        }
        if ( show_error || ferror( recording ) )
        {
            show_error = 1;
            stop_csv( );
        }
        previous_io = micros( profile_time( ) - io );
    }
}

// Print readable three by five pixel glyphs using the current palette.
static void label( SDL_Surface *screen, int x, int y, const char *text )
{
    if ( screen->w == 640 )
    {
        native_text( screen, x * 2, y * 2 - 1, text, 8, 12, bright, 1 );
        return;
    }
    static const char keys[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.-/";
    static const unsigned short glyphs[] = {
31599, 11415, 29671, 29647, 23497, 31183, 31215, 29257, 31727, 31695, 11245, 27566, 14627, 27502, 31143, 31140, 14699, 23533, 29847, 4714, 23469, 18727, 24557, 24573, 11114, 27556, 11131, 27565, 14478, 29842, 23407, 23402, 23421, 23213, 23186, 29351, 2, 448, 4772
    };
    for ( ; *text && x + 3 < 320; ++text )
    {
        int c = *text;
        if ( c >= 'a' && c <= 'z' )
        {
            c -= 32;
        }
        const char *at = strchr( keys, c );
        int bits = at ? glyphs[at-keys] : 0;
        for ( int row = 0; row < 5; ++row )
        {
            unsigned char *dst = ui_line( screen, y + row ) + x;
            for ( int col = 0; col < 4; ++col )
            {
                dst[col] = col < 3 && (bits&(1<<(14-row*3-col))) ? bright : dark;
            }
        }
        x += 4;
    }
}

// Draw frame-rate and optional timing columns in the locked 320 by 200 buffer.
static void draw_profile( SDL_Surface *screen, int aga, const char *driver )
{
    char buf[64];
    snprintf( buf, sizeof( buf ), " T%02d %3s %3d FPS %s ", track_number, driver, displayed_fps, recording ? "REC" : "   " );
    if ( show_fps )
    {
        label( screen, 229, 3, buf );
    }
    else if ( recording )
    {
        label( screen, 300, 3, " REC " );
    }
    if ( show_profile )
    {
        video_box( screen, 163, 12, 156, 139, dark );
        snprintf( buf, sizeof( buf ), "FRAME %lu.%02lu MS  CMD %lu  POLY %lu", view[METRICS]/1000, view[METRICS]%1000/10, view_commands, view_polys );
        label( screen, 167, 16, buf );
        for ( int i = 0; i <= METRICS; ++i )
        {
            unsigned long us = view[i == METRICS ? METRICS + 1 : i];
            snprintf( buf, sizeof( buf ), "%-9s %3lu.%02lu", i == METRICS ? "MIX" : metric_names[i], us/1000, us%1000/10 );
            label( screen, i < 12 ? 167 : 243, 25 + (i%12)*7, buf );
        }
        label( screen, 167, 111, recording ? csv_path : "F2 CSV OFF" );
        label( screen, 243, 111, z_label( ) );
        snprintf( buf, sizeof( buf ), "ROAD %d CARS %dK BG %d CLOUDS %s", limits.road, limits.cars,
                  limits.scenery, limits.hide_clouds ? "OFF" : "AUTO" );
        label( screen, 167, 119, buf );
        if ( limits.model == MODEL_FULL )
        {
            snprintf( buf, sizeof( buf ), "FULL  SPRITES OFF" );
        }
        else if ( limits.model == MODEL_SPRITE )
        {
            snprintf( buf, sizeof( buf ), "SPRITE %dK  CALLS %lu", limits.threshold, perf.sprite_calls );
        }
        else if ( limits.model == MODEL_CHAIN )
        {
            snprintf( buf, sizeof( buf ), "M25 %dK SPR %dK CALLS %lu", mesh_threshold( ), limits.threshold, perf.sprite_calls );
        }
        else
        {
            snprintf( buf, sizeof( buf ), "CAR LOD %s %dK  0 AUTO", model_label( ), limits.threshold );
        }
        label( screen, 167, 127, buf );
        const char *uv = limits.light_uv ? "LITE" : "UV";
        if ( terrain_active == LAND_ADAPT || terrain_active == LAND_FRONT )
        {
            snprintf( buf, sizeof( buf ), "%s %s", terrain_active == LAND_ADAPT ? "ADAPT" : "FRONT", uv );
        }
        else
        {
            snprintf( buf, sizeof( buf ), "%dX%d %s", terrain_width, terrain_rows, uv );
        }
        label( screen, 268, 127, buf );
        snprintf( buf, sizeof( buf ), "9 MIP %d %s  0 ALL  SHIFT CTRL 1-4", mip_limit,
                  !mips_ready( ) ? "NA" : mip_limit ? "ON" : "OFF" );
        label( screen, 167, 135, buf );
        snprintf( buf, sizeof( buf ), "BG %d WALL %d ROAD %d CARS %d",
                  mip_width[MIP_BG], mip_width[MIP_WALLS], mip_width[MIP_ROAD], mip_width[MIP_CARS] );
        label( screen, 167, 143, buf );
    }
    if ( *notice && SDL_GetTicks( ) - notice_start < 2000 )
    {
        int x = aga ? 72 : 4;
        label( screen, x, 190, notice );
    }
}
