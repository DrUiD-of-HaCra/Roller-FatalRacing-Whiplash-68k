#include <SDL/SDL.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <stdio.h>
#include <stdint.h>
#include "Profile.h"
#include "Track.h"
#include "ZBuffer.h"
static volatile unsigned long mix_total;
extern int half_rows, start_full;
#include "engine.h"
#include "motor.h"
#include <math.h>

#include <string.h>

// Check the resident library opened by the GCC import stub before using SDL.
int check_sdl_runtime( void )
{
    extern void *SDL12RTGBase;
    const struct Library *library = SDL12RTGBase;
    if ( library && (library->lib_Version > 1 || (library->lib_Version == 1 && library->lib_Revision >= 10)) )
    {
        const SDL_version *linked = SDL_Linked_Version( );
        printf( "SDL %u.%u.%u  SDL12RTG.library %u.%u\n",
                (unsigned)linked->major, (unsigned)linked->minor, (unsigned)linked->patch,
                (unsigned)library->lib_Version, (unsigned)library->lib_Revision );
        return 1;
    }
    puts( "Install SDL12RTG.library 1.10 or later in LIBS: and restart the Amiga." );
    return 0;
}

// Render one scene using the shared 68k pipeline.
extern const unsigned char *drive_frame( float position, float lane, float motion, int mask, int textured );

// Draw text with the original high-resolution font and fixed layout metrics.
static void native_text( SDL_Surface *screen, int x, int y, const char *text, int step, int height, int ink, int opaque );

// Fill a rectangle using the logical 320 by 200 layout.
static void video_box( SDL_Surface *screen, int x, int y, int w, int h, int color );

static unsigned char scan_row[201];
static int aga_pages;
static int packed_hud, sprite_active, sprite_reset, sprite_option = 1;
static Uint8 sprite_pixels[320*200], sprite_pens[256];
static SDL_Color sprite_colors[256];
static unsigned short pairs[256];

// Upload changed rows of the compact panel to allocated DMA channels.
extern void upload_panel( const Uint8 *pixels, int changed );

// Map a physical HUD line to its own row in the packed AGA surface.
static inline Uint8 *ui_line( SDL_Surface *screen, int y )
{
    int row = packed_hud ? scan_row[y] : y;
    return (Uint8 *)screen->pixels + row * screen->pitch;
}

#include "Profiler.inc"
#define sections track_count

#include "Driving.inc"

#include "DrivingTests.inc"

#include "Race.inc"

// Force an off-centre player impact and verify yaw reaches the simulation.
static int check_player_impact( void )
{
    struct Race test;
    restart( &test );
    test.speed = 10000;
    motor_set_speed( &test.motor, test.speed );
    test.rival_distance[0] = 900;
    test.lanes[0] = 250;
    test.grid[1].forward = 4000;
    race_tick( &test, 0.01f, 0, 0, 0 );
    int spin = test.motor.car.iJumpMomentum;
    if ( test.contacts != 1 || !spin || test.motor.car.fHealth >= 100 )
    {
        return 0;
    }
    race_tick( &test, 0.02f, 0, 0, 0 );
    return abs( test.motor.car.iJumpMomentum ) < abs( spin ) && test.contacts == 1 && test.motor.yaw_step != 0;
}

#include "JumpTest.inc"

struct PanelSprite
{
    int w, h;
    const unsigned char *data;
};

#include "UI.inc"

// Expand a pixel from one of the low-resolution DOS instrument sprites.
static void ui_pixel( SDL_Surface *screen, int x, int y, int color )
{
    if ( (unsigned)x >= 320 || (unsigned)y >= 200 )
    {
        return;
    }
    int scale = screen->w / 320;
    Uint8 *dst = ui_line( screen, y * scale ) + x * scale;
    dst[0] = color;
    if ( scale == 2 )
    {
        dst[1] = dst[screen->pitch] = dst[screen->pitch+1] = color;
    }
}

// Paint a transparent indexed panel block into the locked SDL surface.
static void panel_block( SDL_Surface *screen, int index, int left, int top )
{
    const struct PanelSprite *art = &position_art[index];
    for ( int y = 0; y < art->h; ++y )
    {
        for ( int x = 0; x < art->w; ++x )
        {
            unsigned char pixel = art->data[y*art->w+x];
            if ( pixel )
            {
                ui_pixel( screen, left + x, top + y, pixel );
            }
        }
    }
}

// Transfer the airborne transform to the player mesh.
extern void flight_pose( int index, int airborne, float lift, float pitch, float roll, float heading );

// Update brake lamps and body lean.
extern void race_effects( int brake, float dust, float heading, float lean );

// Reset skid history and temporary effects at a new start.
extern void clear_marks( void );

// Send wheel slip and impact duration to the renderer.
extern void tire_effects( int slide, float impact );

#include "Tour.inc"

// Start a race or restore the initial state for replay.
static void start_grid( struct Race *race, int replay );

#include "Trials.inc"
#include "Tape.inc"

// Fill an indexed rectangle in physical pixels.
static void pixel_box( SDL_Surface *screen, int x, int y, int w, int h, int color )
{
    for ( int i = 0; i < h; ++i )
    {
        memset( ui_line( screen, y + i ) + x, color, w );
    }
}

// Scale menu and HUD coordinates independently of the race viewport.
static void video_box( SDL_Surface *screen, int x, int y, int w, int h, int color )
{
    int scale = screen->w / 320;
    pixel_box( screen, x * scale, y * scale, w * scale, h * scale, color );
}

#include "Session.inc"
#include "Menu.inc"
#include "Pad.inc"
#include "PadTests.inc"
#include "SoloTests.inc"
#include "RaceSound.inc"

// Recreate the indexed surface and reapply the palette after changing video modes.
static SDL_Surface *indexed_mode( int full, SDL_Color *colors )
{
    Uint32 flags = SDL_SWSURFACE | (full ? SDL_FULLSCREEN : 0);
    if ( aga_pages )
    {
        flags |= SDL_DOUBLEBUF;
    }
    SDL_Surface *s = SDL_SetVideoMode( 320, 200, 8, flags );
    if ( !s || s->w != 320 || s->h != 200 || s->format->BitsPerPixel != 8 )
    {
        return NULL;
    }
    if ( aga_pages )
    {
        printf( "AGA pages=%d\n", (s->flags & SDL_DOUBLEBUF) ? 2 : 1 );
    }
    SDL_SetColors( s, colors, 0, 256 );
    SDL_ShowCursor( SDL_DISABLE );
    return s;
}

// Discard GL objects while SDL still owns the old context.
extern void end_direct( void );

// Bind the SDK entry points and prepare GL resources.
extern int open_direct( void );

// Composite the palette overlay and swap once.
extern void present_direct( const unsigned char *pixels, int pitch, int intro, int sample );

// Invalidate cached names before replacing the context.
extern void invalidate_tiles( void );

// Allocate a native raster and depth buffer for the software race only.
extern unsigned char *resize_raster( int width, int height );

int gpu_active;
int video_width = 320, video_height = 200;
static SDL_Surface *output;
static unsigned char *race_image;
static int requested_gl = -1;
static int explicit_size, explicit_renderer, force_aga, quark_active;
int aga_crop;
static int aga_series, aga_choice = -1, aga_photo, aga_frames = 24, aga_steps, aga_late, aga_last = 9;
static int aga_live = 1;
static int aga_zoom, aga_native, aga_billboards, aga_minimal;
static int aga_was_small;
static int aga_copper, scan_active, scan_proof;
static int scan_style, aga_panel = 1, small_partial;
static int double_mode = -1;
static const Uint8 *double_frame;
static int bands_valid;
static unsigned long band_rows;

// Invalidate the direct bitmap cache after SDL draws the starting lights.
extern void invalidate_double( void );

// Submit scene rows directly to the visible planar bitmap.
extern int present_double( const Uint8 *frame, const Uint8 *rows, int stride, int delta );

// Begin the measured block histogram.
extern void reset_double_stats( void );

// Write the block histogram to the benchmark log.
extern void print_double_stats( void );

// Activate vertical line repetition on the current AGA viewport.
extern int start_scan( SDL_Surface *s, int repeat, const unsigned char *rows, const Uint8 *pens );

// Remove line repetition before releasing the SDL display.
extern void stop_scan( void );

static unsigned long aga_present;
static const char *aga_names[] = { "full", "double", "sprint", "low16", "road16", "road5", "road1", "flat16", "flat5", "flat1" };
static int start_menu, menu_test, front_test, opening;
static SDL_Surface *canvas;

// Remove video options before the original track and benchmark parser runs.
void choose_renderer( int *argc, const char **argv )
{
    int keep = 1;
    for ( int i = 1; i < *argc; ++i )
    {
        const char *arg = argv[i];
        if ( !strcmp( arg, "zoom2" ) || !strcmp( arg, "copper" ) || !strcmp( arg, "copper4" ) )
        {
            aga_copper = strcmp( arg, "zoom2" ) != 0;
            aga_zoom = 1;
            aga_native = strcmp( arg, "copper4" ) != 0;
        }
        else if ( !strcmp( arg, "agapanel=0" ) || !strcmp( arg, "agapanel=1" ) || !strcmp( arg, "agapanel=2" ) )
        {
            aga_panel = arg[9] - '0';
        }
        else if ( !strcmp( arg, "hwhud" ) || !strcmp( arg, "softhud" ) )
        {
            sprite_option = !strcmp( arg, "hwhud" );
        }
        else if ( !strcmp( arg, "agac2p=0" ) || !strcmp( arg, "agac2p=1" ) || !strcmp( arg, "agac2p=2" ) )
        {
            double_mode = arg[7] - '0';
        }
        else if ( !strcmp( arg, "native160" ) )
        {
            aga_native = 1;
        }
        else if ( !strcmp( arg, "sprites" ) )
        {
            aga_billboards = 1;
        }
        else if ( !strcmp( arg, "minimal" ) )
        {
            aga_minimal = 1;
        }
        else if ( !strcmp( arg, "aga" ) )
        {
            force_aga = 1;
        }
        else if ( !strcmp( arg, "agaseries" ) )
        {
            aga_series = 1;
            aga_choice = 4;
        }
        else if ( !strcmp( arg, "agafixed" ) )
        {
            aga_live = 0;
        }
        else if ( !strcmp( arg, "agacheck" ) )
        {
            aga_frames = 90;
        }
        else if ( !strcmp( arg, "scanproof" ) )
        {
            scan_proof = 1;
            aga_photo = 1;
        }
        else if ( !strcmp( arg, "agashot" ) )
        {
            aga_photo = 1;
        }
        else if ( !strncmp( arg, "aga=", 4 ) && arg[4] >= '0' && arg[4] <= '9' && !arg[5] )
        {
            aga_choice = arg[4] - '0';
            aga_frames = 45;
        }
        else if ( !strcmp( arg, "opening" ) || !strcmp( arg, "attract" ) )
        {
            opening = !strcmp( arg, "opening" ) ? 1 : 2;
            start_menu = 1;
        }
        else if ( !strcmp( arg, "frontcheck" ) )
        {
            start_menu = 1;
            front_test = 1;
        }
        else if ( !strcmp( arg, "menu" ) )
        {
            start_menu = 1;
        }
        else if ( !strcmp( arg, "menucheck" ) )
        {
            menu_test = 1;
        }
        else if ( !strcmp( arg, "software" ) || !strcmp( arg, "opengl" ) || !strcmp( arg, "auto" ) )
        {
            explicit_renderer = 1;
            requested_gl = !strcmp( arg, "auto" ) ? -1 : !strcmp( arg, "opengl" );
        }
        else if ( !strcmp( arg, "640" ) || !strcmp( arg, "640x400" ) )
        {
            explicit_size = 1;
            video_width = 640;
            video_height = 400;
        }
        else if ( !strcmp( arg, "800" ) || !strcmp( arg, "800x600" ) )
        {
            explicit_size = 1;
            video_width = 800;
            video_height = 600;
        }
        else if ( !strcmp( arg, "320" ) || !strcmp( arg, "320x200" ) )
        {
            explicit_size = 1;
            video_width = 320;
            video_height = 200;
        }
        else
        {
            argv[keep++] = arg;
        }
    }
    *argc = keep;
    argv[keep] = NULL;
}

// Enlarge an indexed sky, intro or keyed HUD without filtering palette indices.
void expand_layer( unsigned char *dst, const unsigned char *src, int pitch, int keyed, int doubled )
{
    int lines = video_height / 200;
    for ( int y = 0; y < 200; ++y )
    {
        const unsigned char *row = src + (doubled ? y&~1 : y) * pitch;
        unsigned char *first = dst;
        for ( int x = 0; x < 320; ++x )
        {
            unsigned char c = row[x];
            int repeat = video_width == 640 ? 2 : 3 - (x&1);
            if ( !keyed || c != 253 )
            {
                dst[0] = c;
                dst[1] = c;
                if ( repeat == 3 )
                {
                    dst[2] = c;
                }
                for ( int j = 1; keyed && j < lines; ++j )
                {
                    memcpy( dst + j * video_width, dst, repeat );
                }
            }
            dst += repeat;
        }
        for ( int j = 1; j < lines; ++j )
        {
            if ( !keyed )
            {
                memcpy( dst, first, video_width );
            }
            dst += video_width;
        }
    }
}

// Keep the viewport live and convert only changed lines in its four margins.
static void present_small( SDL_Surface *screen )
{
    static const SDL_Rect margins[] = {
        { 224, 3, 96, 30 }, { 0, 134, 96, 60 }, { 256, 167, 64, 30 }, { 64, 190, 192, 5 }
    };
    static Uint8 shadow[96*30 + 80*60 + 64*30 + 192*5];
    Uint8 *old = shadow;
    SDL_Rect dirty[5] = { { 64, 50, 192, 100 } };
    int count = 1;
    for ( int i = 0; i < 4; ++i )
    {
        SDL_Rect area = margins[i];
        // The aligned map rectangle includes 16 pixels of the moving viewport.
        int width = i == 1 ? 80 : area.w;
        int first = area.h;
        int last = -1;
        Uint8 *src = ui_line( screen, area.y ) + area.x;
        for ( int y = 0; y < area.h; ++y )
        {
            if ( !aga_was_small || memcmp( old, src, width ) )
            {
                memcpy( old, src, width );
                if ( first > y )
                {
                    first = y;
                }
                last = y;
            }
            old += width;
            src += screen->pitch;
        }
        if ( last >= first )
        {
            area.y += first;
            area.h = last - first + 1;
            dirty[count++] = area;
        }
    }
    if ( aga_was_small )
    {
        SDL_UpdateRects( screen, count, dirty );
    }
    else
    {
        SDL_UpdateRect( screen, 0, 0, 320, 200 );
    }
}

// Expand one row into an SDL surface for overlays, screenshots or the fallback path.
static void expand_scene_row( SDL_Surface *screen, int row, const Uint8 *src )
{
    Uint16 *dst = (Uint16 *)( (Uint8 *)screen->pixels + row * screen->pitch );
    for ( int x = 0; x < 160; ++x )
    {
        dst[x] = pairs[src[x]];
    }
}

// Fill all rows omitted by the direct converter on transition to SDL.
static void restore_scene_rows( SDL_Surface *screen )
{
    for ( int y = 0; y < 200; y += scan_active )
    {
        if ( scan_row[y+scan_active] == scan_row[y] + 1 )
        {
            expand_scene_row( screen, scan_row[y], double_frame + (50+y/2) * 320 + 80 );
        }
    }
}

// Group successive native scanlines into full-width SDL updates.
static void present_bands( SDL_Surface *screen )
{
    SDL_Rect bands[51];
    int count = 0;
    for ( int y = 0; y < 200; y += scan_active )
    {
        int row = scan_row[y];
        int n = scan_row[y+scan_active] - row;
        if ( n > 1 )
        {
            if ( count && bands[count-1].y + bands[count-1].h == row )
            {
                bands[count-1].h += n;
            }
            else
            {
                bands[count++] = (SDL_Rect){ 0, row, 320, n };
            }
        }
    }
    if ( sprite_active && double_mode == 2 )
    {
        static Uint8 shadow[24][320];
        int slot = 0;
        int used = 0;
        for ( int i = 0; i < count; ++i )
        {
            SDL_Rect area = bands[i];
            int first = area.h;
            int last = -1;
            for ( int y = 0; y < area.h; ++y, ++slot )
            {
                const Uint8 *src = ui_line( screen, area.y + y );
                if ( slot < 24 )
                {
                    if ( bands_valid && !memcmp( src, shadow[slot], 320 ) )
                    {
                        continue;
                    }
                    memcpy( shadow[slot], src, 320 );
                }
                if ( first > y )
                {
                    first = y;
                }
                last = y;
            }
            if ( last >= first )
            {
                area.y += first;
                area.h = last - first + 1;
                bands[used++] = area;
            }
        }
        bands_valid = 1;
        count = used;
    }
    for ( int i = 0; i < count; ++i )
    {
        band_rows += bands[i].h;
    }
    if ( count )
    {
        SDL_UpdateRects( screen, count, bands );
    }
}

// Read packed indices from a byte surface. The pitch need not be word-aligned.
static inline int clear_hud_block( const Uint8 *row )
{
#ifdef __GNUC__
    typedef Uint32 HudWord __attribute__(( __may_alias__ ));
    if ( (uintptr_t)row & 3 )
    {
        return 0;
    }
    const HudWord *words = (const HudWord *)row;
#else
    Uint32 words[4];
    memcpy( words, row, sizeof( words ) );
#endif
    return words[0] == 0xfdfdfdfdU && words[1] == 0xfdfdfdfdU &&
           words[2] == 0xfdfdfdfdU && words[3] == 0xfdfdfdfdU;
}

// Keep the native race pixels wherever the 640-wide HUD uses index 253.
static void compose_hud( Uint8 *dst, const Uint8 *row, const Uint8 *base )
{
    for ( int x = 0; x < 640; x += 16 )
    {
        if ( clear_hud_block( row + x ) )
        {
            memcpy( dst + x, base + x, 16 );
        }
        else
        {
            for ( int i = x; i < x + 16; ++i )
            {
                dst[i] = row[i] == 253 ? base[i] : row[i];
            }
        }
    }
}

// Map four source pixels to five at 800 wide. Each output pixel has its own background.
static void compose_wide_hud( Uint8 *dst, const Uint8 *row, const Uint8 *base )
{
    for ( int x = 0; x < 640; x += 16 )
    {
        if ( clear_hud_block( row + x ) )
        {
            memcpy( dst, base, 20 );
            dst += 20;
            base += 20;
        }
        else
        {
            for ( int i = x; i < x + 16; i += 4 )
            {
                dst[0] = row[i] == 253 ? base[0] : row[i];
                dst[1] = row[i] == 253 ? base[1] : row[i];
                dst[2] = row[i+1] == 253 ? base[2] : row[i+1];
                dst[3] = row[i+2] == 253 ? base[3] : row[i+2];
                dst[4] = row[i+3] == 253 ? base[4] : row[i+3];
                dst += 5;
                base += 5;
            }
        }
    }
}

// Scale opaque frontend rows with the same 4-to-5 mapping, including palette index 253.
static void expand_wide_menu( Uint8 *dst, const Uint8 *row )
{
    for ( int x = 0; x < 640; x += 4 )
    {
        dst[0] = row[x];
        dst[1] = row[x];
        dst[2] = row[x+1];
        dst[3] = row[x+2];
        dst[4] = row[x+3];
        dst += 5;
    }
}

// Composite at the original HUD coordinates over the native software image.
static int present_indexed( SDL_Surface *screen, int intro )
{
    if ( !output )
    {
        if ( aga_pages && (screen->flags & SDL_DOUBLEBUF) )
        {
            // The AGA driver converts to the hidden bitmap and swaps only complete frames.
            if ( SDL_Flip( screen ) < 0 )
            {
                // An obscured screen cannot be swapped until it becomes visible.
                SDL_Delay( 10 );
            }
            return 1;
        }
        if ( scan_active )
        {
            if ( double_frame && present_double( double_frame, scan_row, scan_active, double_mode == 2 ) )
            {
                present_bands( screen );
            }
            else
            {
                bands_valid = 0;
                if ( double_frame )
                {
                    if ( SDL_LockSurface( screen ) < 0 )
                    {
                        return 0;
                    }
                    restore_scene_rows( screen );
                    SDL_UnlockSurface( screen );
                }
                SDL_UpdateRect( screen, 0, 0, 320, scan_row[200] );
            }
        }
        else if ( small_partial )
        {
            present_small( screen );
        }
        else
        {
            SDL_UpdateRect( screen, 0, 0, screen->w, screen->h );
        }
        aga_was_small = small_partial;
        return 1;
    }
    if ( !intro && half_rows )
    {
        for ( int y = 0; y < video_height; y += 2 )
        {
            unsigned char *row = race_image + y * video_width;
            memcpy( row + video_width, row, video_width );
        }
    }
    if ( screen->w == 320 )
    {
        expand_layer( race_image, screen->pixels, screen->pitch, !intro, 0 );
    }
    if ( SDL_LockSurface( output ) < 0 )
    {
        return 0;
    }
    for ( int y = 0; y < video_height; ++y )
    {
        unsigned char *dst = (unsigned char *)output->pixels + y * output->pitch;
        if ( screen->w == 320 )
        {
            memcpy( dst, race_image + y * video_width, video_width );
        }
        else
        {
            const unsigned char *row = (unsigned char *)screen->pixels + (y*400/video_height) * screen->pitch;
            if ( !intro )
            {
                const unsigned char *base = race_image + y * video_width;
                if ( video_width == 640 )
                {
                    compose_hud( dst, row, base );
                }
                else
                {
                    compose_wide_hud( dst, row, base );
                }
            }
            else if ( video_width == 640 )
            {
                memcpy( dst, row, 640 );
            }
            else
            {
                expand_wide_menu( dst, row );
            }
        }
    }
    SDL_UnlockSurface( output );
    SDL_UpdateRect( output, 0, 0, 0, 0 );
    return 1;
}

// Free only the scratch surface. SDL owns the display and context.
static void close_direct_display( void )
{
    stop_scan( );
    sprite_active = 0;
    scan_active = 0;
    if ( gpu_active )
    {
        end_direct( );
        invalidate_tiles( );
        gpu_active = 0;
    }
    if ( output )
    {
        resize_raster( 0, 0 );
        output = NULL;
        race_image = NULL;
    }
    if ( canvas )
    {
        SDL_FreeSurface( canvas );
        canvas = NULL;
    }
}

// Request an SDL context and bind all GL calls again after a mode change.
static SDL_Surface *gl_mode( int full, SDL_Color *colors )
{
    if ( SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 16 ) < 0 ||
         SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 ) < 0 )
    {
        return NULL;
    }
    SDL_Surface *video = SDL_SetVideoMode( video_width, video_height, 16, SDL_OPENGL | (full ? SDL_FULLSCREEN : 0) );
    if ( !video )
    {
        return NULL;
    }
    if ( !(video->flags & SDL_OPENGL) || video->w != video_width || video->h != video_height )
    {
        SDL_SetError( "Unexpected SDL_OPENGL surface size" );
        return NULL;
    }
    canvas = SDL_CreateRGBSurface( 0, 320, 200, 8, 0, 0, 0, 0 );
    if ( !canvas || !open_direct( ) )
    {
        return NULL;
    }
    gpu_active = 1;
    quark_active = 0;
    struct Library *driver = OpenLibrary( "minigl.library", 0 );
    if ( driver )
    {
        const char *name = (const char *)driver->lib_IdString;
        if ( name )
        {
            quark_active = strstr( name, "QuarkTex NG" ) != NULL;
            printf( "Driver=%.80s\n", name );
        }
        CloseLibrary( driver );
    }
    canvas->flags |= video->flags & SDL_FULLSCREEN;
    SDL_SetColors( canvas, colors, 0, 256 );
    SDL_ShowCursor( SDL_DISABLE );
    return canvas;
}

// Keep software independent of GL and let only auto recover transparently.
static SDL_Surface *video_mode( int full, SDL_Color *colors )
{
    close_direct_display( );
    if ( video_width != 320 )
    {
        printf( "Mode=%dx%d\n", video_width, video_height );
    }
    if ( requested_gl )
    {
        SDL_ClearError( );
        if ( gl_mode( full, colors ) )
        {
            puts( "Renderer=opengl" );
            return canvas;
        }
        printf( "OpenGL unavailable: %s\n", SDL_GetError( ) );
        close_direct_display( );
        if ( requested_gl > 0 )
        {
            return NULL;
        }
    }
    if ( video_width != 320 )
    {
        output = SDL_SetVideoMode( video_width, video_height, 8, SDL_SWSURFACE | (full ? SDL_FULLSCREEN : 0) );
        // Intuition can reject a larger client area at the previous window origin.
        if ( !output && !full )
        {
            printf( "Reopening RTG window: %s\n", SDL_GetError( ) );
            char backend[32];
            if ( SDL_VideoDriverName( backend, sizeof( backend ) ) && SDL_VideoInit( backend, 0 ) == 0 )
            {
                output = SDL_SetVideoMode( video_width, video_height, 8, SDL_SWSURFACE );
            }
        }
        if ( !output || output->w != video_width || output->h != video_height || output->format->BitsPerPixel != 8 )
        {
            printf( "Indexed mode failed %dx%d %s\n", output ? output->w : 0, output ? output->h : 0, SDL_GetError( ) );
            return NULL;
        }
        race_image = resize_raster( video_width, video_height );
        canvas = SDL_CreateRGBSurface( 0, 320, 200, 8, 0, 0, 0, 0 );
        if ( !race_image || !canvas )
        {
            printf( "Cannot allocate raster %dx%d\n", video_width, video_height );
            close_direct_display( );
            return NULL;
        }
        canvas->flags |= output->flags & SDL_FULLSCREEN;
        SDL_SetColors( output, colors, 0, 256 );
        SDL_SetColors( canvas, colors, 0, 256 );
        SDL_ShowCursor( SDL_DISABLE );
        puts( "Renderer=software" );
        return canvas;
    }
    SDL_Surface *screen = indexed_mode( full, colors );
    if ( screen )
    {
        puts( "Renderer=software" );
    }
    return screen;
}

#include "DisplayTests.inc"
#include "Video.inc"
#include "Drivers.inc"
#include "Front.inc"
#include "Detail.inc"
#include "FrontTests.inc"

// Swap indexed colors when moving between the race and the DOS menus.
extern void front_palette( const SDL_Color *colors );
#include "VideoTests.inc"
#include "Opening.inc"

// Read the original palette and identify high-contrast ink and background indices.
static int palette( SDL_Color *colors )
{
    unsigned char pal[768];
    FILE *input = fopen( "PALETTE.PAL", "rb" );
    if ( !input )
    {
        return 0;
    }
    int ok = fread( pal, 1, sizeof( pal ), input ) == sizeof( pal );
    fclose( input );
    if ( !ok )
    {
        return 0;
    }
    int lo = 1000, hi = -1;
    for ( int i = 0; i < 256; ++i )
    {
        colors[i].r = pal[i*3] * 255 / 63;
        colors[i].g = pal[i*3+1] * 255 / 63;
        colors[i].b = pal[i*3+2] * 255 / 63;
        colors[i].unused = 0;
        int v = colors[i].r + colors[i].g + colors[i].b;
        if ( v > hi )
        {
            hi = v;
            bright = i;
        }
        if ( v < lo )
        {
            lo = v;
            dark = i;
        }
    }
    return 1;
}

// Swap the compact HUD colors into the sprite bank while preserving the original RGB image.
static int sprite_palette( const SDL_Color *colors )
{
    const Uint8 indices[] = { dark, bright, 144, 152, 160, 168, 176, 184, 192, 200, 231, 125, 243 };
    for ( int i = 0; i < 256; ++i )
    {
        sprite_pens[i] = i;
    }
    for ( int i = 0; i < 13; ++i )
    {
        int pen = indices[i];
        if ( (pen >= 16 && pen < 32) || pen == 1 || sprite_pens[pen] != pen )
        {
            return 0;
        }
        sprite_pens[17+i] = pen;
        sprite_pens[pen] = 17 + i;
    }
    for ( int i = 0; i < 256; ++i )
    {
        sprite_colors[i] = colors[sprite_pens[i]];
    }
    return 1;
}

// Draw the existing compact panel and map in their native coordinates for sprite DMA.
static void draw_sprite_panel( const struct Race *race )
{
    static SDL_Surface layer;
    layer.w = layer.pitch = 320;
    layer.h = 200;
    layer.pixels = sprite_pixels;
    int changed = compact_panel( &layer, race );
    changed |= sprite_map( &layer, race );
    if ( changed )
    {
        upload_panel( sprite_pixels, changed );
    }
    sprite_reset = 0;
}

// Include DMA pixels in the reference image used for emulator validation.
static void composite_capture( SDL_Surface *screen )
{
    for ( int y = 0; y < 200; ++y )
    {
        Uint8 *dst = ui_line( screen, y );
        for ( int x = 0; x < 320; ++x )
        {
            Uint8 pixel = sprite_pixels[y*320+x];
            if ( pixel != 1 )
            {
                dst[x] = sprite_pens[pixel];
            }
        }
    }
}

enum
{
    SCAN_COMPACT = 1, SCAN_FULL = 2, SCAN_LIGHTS = 4, SCAN_STATUS = 8, SCAN_MESSAGE = 16, SCAN_SPRITES = 32
};

// Reserve a distinct bitmap row for every line touched by the overlay.
static void build_scan_rows( int repeat, int style )
{
    int row = 0;
    int previous = 0;
    for ( int y = 0; y < 200; ++y )
    {
        int native = y >= 3 && y <= 7;
        if ( style & SCAN_COMPACT )
        {
            native |= (y >= 12 && y <= 32 && ((y-12)&7) < 5) ||
                      (y >= map_top && y <= map_bottom) || (y >= 167 && y <= 196);
        }
        if ( style & SCAN_FULL )
        {
            native |= y < 57 || y >= 120;
        }
        if ( style & SCAN_LIGHTS )
        {
            native |= y >= 50 && y < 80;
        }
        if ( style & SCAN_STATUS )
        {
            native |= y >= 166 && y <= 185;
        }
        if ( style & SCAN_MESSAGE )
        {
            native |= y >= 65 && y <= 69;
        }
        native |= y >= 190 && y <= 194;
        // The start lights fill identical rows 50 through 59, even in 2x4.
        int light_edge = (style & SCAN_SPRITES) && y == 50;
        if ( y && (native || previous || light_edge || y % repeat == 0) )
        {
            ++row;
        }
        scan_row[y] = row;
        previous = native;
    }
    scan_row[200] = row + 1;
}

// Restore the visible scanlines in a diagnostic capture after presentation.
static void expand_scan_capture( SDL_Surface *screen )
{
    Uint8 *pixels = screen->pixels;
    for ( int y = 199; y >= 0; --y )
    {
        if ( scan_row[y] != y )
        {
            memcpy( pixels + y * screen->pitch, pixels + scan_row[y] * screen->pitch, 320 );
        }
    }
}

// Play the selected track or run a fixed-step replay and profile live frames.
int drive_display( int replay, int preset, int audio )
{
    struct RaceMenu menu = { 0 };
    struct VideoPanel video = { 0 };
    int renderer_test = replay == 42;
    int video_test = replay == 41 || renderer_test;
    const char *video_path = video_test || tour_check || front_test ? "qaVideo.cfg" : "Video.cfg";
    if ( video_test )
    {
        replay = 0;
    }
    int pad_test = replay == 40;
    if ( pad_test )
    {
        replay = 0;
    }
    int front = load_front( );
    int current_palette = -1;
    char saved_pilot[sizeof( pilot )];
    if ( get_record( "Driver.dat", saved_pilot, sizeof( saved_pilot ) ) && saved_pilot[0] && !saved_pilot[12] )
    {
        memcpy( pilot, saved_pilot, sizeof( pilot ) );
    }
    int show_titles = 1;
    int pause_tape = 0;
    int records_open = 0;
    int replay_slot = 0;
    int source_slot = -1;
    int practice = 0;
    int advance_tape = 0;
    read_times( "TrialTimes.dat" );
    if ( replay == 4 && !preset && !front_test )
    {
        load_settings( );
        if ( read_video( video_path, &video.draft ) )
        {
            saved_options = apply_video( video.draft.value );
            if ( !explicit_renderer )
            {
                requested_gl = video.draft.value[RENDERER_ROW] - 1;
            }
            if ( !explicit_size )
            {
                int size = video.draft.value[SIZE_ROW];
                video_width = widths[size];
                video_height = heights[size];
                start_full = video.draft.value[FULLSCREEN_ROW];
            }
        }
    }
    int max_test = replay == MAX_BENCH || replay == MAX_BENCH_CSV;
    int log_test = replay == MAX_BENCH_CSV || replay == RACE_BENCH_CSV;
    if ( replay == RACE_BENCH_CSV )
    {
        replay = 8;
    }
    if ( max_test )
    {
        replay = 7;
        half_rows = 0;
        short_view = 0;
        roof_uv = 1;
        music_enabled = 1;
    }
    int speed_test = replay == 7 || replay == 8;
    int sample_intro = replay == 7;
    music_enabled |= bench_music;
    enum { WARM = BENCH_WARM, INTRO_SAMPLES = BENCH_SAMPLES };
#ifdef TOUR_BENCH
    enum { RACE_SAMPLES = 1000 };
#else
    enum { RACE_SAMPLES = 45 };
#endif
    const int samples = aga_choice >= 0 ? aga_frames : max_test ? INTRO_SAMPLES : (sample_intro ? 45 : RACE_SAMPLES);
    const int stride = max_test ? BENCH_STRIDE : 40;
    Uint32 durations[RACE_SAMPLES > INTRO_SAMPLES ? RACE_SAMPLES : INTRO_SAMPLES];
    if ( replay == 8 )
    {
        replay = 9;
    }
    int intro_test = replay == 5;
    struct RenderLimits initial_limits = limits;
    int initial_terrain = limits.terrain_mode;
    int check_mips = intro_test && !mip_limit && common_mip_width( ) == 128 && mips_ready( );
    int intro_bench = replay == 6;
    int paused = replay == 4 && preset > 0;
    intro_number = replay >= 4 && replay < 9 ? (paused ? preset : 1) : 0;
    unsigned intro_time = 0;
    unsigned carry_ms = 0;
    if ( intro_number )
    {
        replay = 0;
    }
    int test = replay == 2;
    int timed = replay == 3;
    Uint32 split[10] = { 0 };
    SDL_Color colors[256];
    if ( !open_profile_timer( ) )
    {
        puts( "Could not initialise timer.device for ReadEClock" );
        return 20;
    }
    if ( !palette( colors ) || SDL_Init( SDL_INIT_VIDEO ) < 0 )
    {
        printf( "Palette or video error %s\n", SDL_GetError( ) );
        return 20;
    }
    driver_menu = !replay && !video_test && !tour_check && !front_test && !menu_test &&
                  !pad_test && !intro_test && !intro_bench && !speed_test;
    int use_profile = driver_menu && !explicit_renderer && !explicit_size && aga_choice < 0;
    SDL_Surface *screen = NULL;
    initial_video = video_snapshot( NULL, half_rows * 2 + short_view, saved_options );
    if ( use_profile )
    {
        int choice = DRIVER_AUTO;
        if ( force_aga )
        {
            choice = DRIVER_AGA;
        }
        else if ( !get_record( "VideoDriver.cfg", &choice, sizeof( choice ) ) || (unsigned)choice >= DRIVER_COUNT )
        {
            choice = DRIVER_AUTO;
        }
        struct DriverProfile profile;
        int driver;
        screen = select_driver( choice, &driver, &profile, NULL, colors );
        if ( !screen && choice != DRIVER_AUTO )
        {
            choice = DRIVER_AUTO;
            screen = select_driver( choice, &driver, &profile, NULL, colors );
        }
        if ( screen )
        {
            selected_driver = choice;
            saved_options = restore_driver( &profile, driver );
        }
        else
        {
            close_direct_display( );
            SDL_Quit( );
            return 20;
        }
    }
    else
    {
        screen = video_mode( speed_test || start_full, colors );
    }
    if ( !screen && start_full && !speed_test )
    {
        screen = video_mode( 0, colors );
    }
    if ( !screen && !speed_test && !explicit_size && video_width != 320 )
    {
        video_width = 320;
        video_height = 200;
        screen = video_mode( 0, colors );
    }
    if ( !screen && !explicit_renderer && requested_gl > 0 && !speed_test )
    {
        requested_gl = -1;
        screen = video_mode( 0, colors );
    }
    int started_gpu = gpu_active;
    struct EClockVal stamp;
    frequency = ReadEClock( &stamp );
    if ( !screen || !frequency )
    {
        close_direct_display( );
        SDL_Quit( );
        return 20;
    }
    if ( speed_test && !(screen->flags&SDL_FULLSCREEN) )
    {
        close_direct_display( );
        SDL_Quit( );
        return 20;
    }
    SDL_Joystick *pad = !replay && !intro_test && !intro_bench && !speed_test ? open_pad( ) : NULL;
    unsigned previous_pad = 0;
    char driver[40] = { 0 };
    SDL_VideoDriverName( driver, sizeof( driver ) );
    if ( !use_profile )
    {
        active_driver = !strcmp( driver, "AGA" ) ? DRIVER_AGA : gpu_active ? DRIVER_GL : DRIVER_RTG;
        selected_driver = active_driver;
        if ( driver_menu )
        {
            requested_gl = gpu_active ? 1 : 0;
        }
    }
    printf( "driver=%s w=%d h=%d bpp=%d full=%d clock=%lu\n", driver, screen->w, screen->h,
            screen->format->BitsPerPixel, !!(screen->flags&SDL_FULLSCREEN), frequency );
    fflush( stdout );
    int sound = audio && start_engine( );
    struct Race race;
    start_grid( &race, replay );
    int flags = saved_options >> 3, mask = saved_options & 3, textured = (saved_options>>2) & 1;
    int running = 1, failed = 0, sample = 0, switches = 0;
    unsigned long visited = 0;
    float dust = 0;
    reset_window( );
    if ( replay == 1 || intro_bench || intro_test || log_test )
    {
        toggle_csv( );
    }
    int pointer_visible = 0;
    Uint32 previous = SDL_GetTicks( );
    Uint32 wall_start = previous;
    if ( opening && intro_number )
    {
        running = opening != 1 || opening_sequence( screen, pad, sound ) >= 0;
        if ( running )
        {
            int status = attract_sequence( screen, pad, sound, colors, 0 );
            failed |= menu_test && status != 0;
            running = status != -1;
            previous_pad = pad_state( pad );
        }
        previous = SDL_GetTicks( );
        reset_window( );
    }
    if ( start_menu )
    {
        post_pad( SDLK_F10 );
    }
    Uint32 last_input = previous;
    int request_intro = 0, attract_runs = 0;
    while ( running )
    {
        if ( !sample && aga_choice >= 0 )
        {
            int m = aga_choice;
            int tiny = m >= 4;
            int basic = m >= 3;
            numcars = m == 6 || m == 9 ? 1 : (m == 5 || m == 8 ? 5 : 16);
            half_rows = m != 0 && !aga_native;
            short_view = m >= 2 ? 2 : 0;
            view_size = tiny ? 0 : 4;
            limits.road = basic ? 12 : 0;
            limits.cars = basic ? 12 : 0;
            limits.scenery = basic ? 12 : 0;
            limits.threshold = aga_billboards ? 1 : (basic ? 6 : 12);
            limits.hide_buildings = limits.hide_glass = limits.hide_horizon = basic;
            limits.hide_shadows = limits.hide_clouds = limits.affine = basic;
            limits.flat_walls = limits.flat_buildings = limits.flat_land = basic;
            name_mode = basic ? 0 : 1;
            panel_hidden = basic && (!tiny || !aga_panel);
            if ( tiny )
            {
                compact_hud = aga_panel != 2;
            }
            preset = m >= 7 ? 11 : (basic ? 15 : 63);
            if ( aga_billboards )
            {
                preset |= 16;
            }
            if ( aga_minimal )
            {
                preset &= ~3;
            }
            mask = preset & 3;
            textured = (preset>>2) & 1;
            flags = preset >> 3;
            start_grid( &race, replay );
            chase_reset( );
            carry_ms = 0;
            aga_steps = 0;
            aga_late = 0;
            aga_present = 0;
            aga_was_small = 0;
            previous = SDL_GetTicks( );
        }
        if ( !sample && driver_menu )
        {
            report_driver( "Startup", flags );
        }
        int home = menu.open && intro_number && !video.open && !records_open && !pause_page && page == HOME_PAGE;
        if ( !home )
        {
            last_input = SDL_GetTicks( );
        }
        if ( menu_test && sample == 2 && attract_runs == 1 )
        {
            last_input = SDL_GetTicks( ) - 30000;
        }
        if ( home && (request_intro || SDL_GetTicks( ) - last_input >= 30000) )
        {
            int status = attract_sequence( screen, pad, sound, colors, menu_test );
            if ( menu_test )
            {
                failed |= status != 1 || request_intro != (attract_runs == 0);
                ++attract_runs;
            }
            running = status != -1;
            current_palette = -1;
            previous_pad = pad_state( pad );
            previous = SDL_GetTicks( );
            last_input = previous;
            request_intro = 0;
            reset_window( );
            continue;
        }
        request_intro = 0;
        if ( test )
        {
            test_events( sample );
        }
        if ( intro_test )
        {
#ifdef SWITCHABLE_Z
            if ( sample == 1 || sample == 2 || sample == 6 )
            {
                test_key( SDLK_z, KMOD_NONE );
            }
            if ( sample == 3 || sample == 4 || sample == 7 || sample == 8 )
            {
                test_key( SDLK_z, KMOD_LSHIFT );
            }
#endif
            if ( check_mips && (sample == 1 || sample == 2) )
            {
                test_key( sample == 1 ? SDLK_9 : SDLK_0, KMOD_NONE );
            }
            if ( check_mips && sample == 3 )
            {
                for ( int i = 0; i < 7; ++i )
                {
                    test_key( SDLK_9, KMOD_NONE );
                }
            }
            if ( check_mips && sample >= 4 && sample <= 7 )
            {
                test_key( (SDLKey)( SDLK_1 + sample - 4 ), KMOD_LSHIFT );
            }
            if ( check_mips && sample == 8 )
            {
                for ( int i = 0; i < MIP_GROUPS; ++i )
                {
                    test_key( (SDLKey)( SDLK_1 + i ), KMOD_LCTRL );
                }
                test_key( SDLK_9, KMOD_NONE );
            }
            if ( sample == 1 || sample == 6 )
            {
                // Test the same row, column and adaptive modes from either starting order.
                if ( initial_terrain == LAND_FRONT )
                {
                    test_key( SDLK_7, KMOD_NONE );
                }
                for ( int key = SDLK_1; key <= SDLK_8; ++key )
                {
                    test_key( (SDLKey)( key ), KMOD_NONE );
                }
            }
            if ( sample == 2 || sample == 7 )
            {
                test_key( SDLK_7, KMOD_NONE );
                test_key( SDLK_4, KMOD_NONE );
            }
            if ( sample == 3 || sample == 7 )
            {
                test_key( SDLK_4, KMOD_NONE );
                test_key( SDLK_7, KMOD_NONE );
            }
            if ( sample == 4 || sample == 8 )
            {
                const int presses[] = { 3, 4, 3, 2, 6, 1, initial_terrain == LAND_FRONT ? 1 : 2, 1 };
                for ( int key = 0; key < 8; ++key )
                {
                    for ( int i = 0; i < presses[key]; ++i )
                    {
                        test_key( (SDLKey)( SDLK_1 + key ), KMOD_NONE );
                    }
                }
            }
            switch ( sample )
            {
                case 1:
                case 4:
                    test_key( SDLK_F11, KMOD_NONE );
                    test_key( SDLK_p, KMOD_NONE );
                    test_key( SDLK_SPACE, KMOD_NONE );
                    break;
                case 2:
                    test_key( SDLK_RIGHT, KMOD_NONE );
                    break;
                case 3:
                    test_key( SDLK_LEFT, KMOD_NONE );
                    break;
                case 5:
                    test_key( SDLK_HOME, KMOD_NONE );
                    break;
                case 6:
                    test_key( SDLK_RETURN, KMOD_NONE );
                    break;
                case 8:
                    test_key( SDLK_F3, KMOD_NONE );
                    break;
                case 10:
                    test_key( SDLK_i, KMOD_NONE );
                    break;
                case 12:
                    test_key( SDLK_F10, KMOD_NONE );
                    test_key( SDLK_F2, KMOD_NONE );
                    break;
                case 13:
                    test_key( SDLK_DOWN, KMOD_NONE );
                    test_key( SDLK_RIGHT, KMOD_NONE );
                    test_key( SDLK_DOWN, KMOD_NONE );
                    test_key( SDLK_LEFT, KMOD_NONE );
                    test_key( SDLK_LEFT, KMOD_NONE );
                    break;
                case 14:
                    test_key( SDLK_RETURN, KMOD_NONE );
                    break;
                case 15:
                case 16:
                case 17:
                    test_key( SDLK_F3, KMOD_NONE );
                    break;
                case 18:
                    test_key( SDLK_F7, KMOD_NONE );
                    test_key( SDLK_F8, KMOD_NONE );
                    test_key( SDLK_F9, KMOD_NONE );
                    break;
                case 19:
                    test_key( SDLK_F10, KMOD_NONE );
                    test_key( SDLK_ESCAPE, KMOD_NONE );
                    break;
                case 20:
                    test_key( SDLK_i, KMOD_NONE );
                    break;
                case 22:
                case 27:
                    test_key( SDLK_F10, KMOD_NONE );
                    test_key( SDLK_F2, KMOD_NONE );
                    break;
                case 23:
                case 28:
                    for ( int i = 0; i < 3; ++i )
                    {
                        test_key( SDLK_DOWN, KMOD_NONE );
                    }
                    test_key( sample == 23 ? SDLK_RIGHT : SDLK_LEFT, KMOD_NONE );
                    if ( sample == 28 )
                    {
                        test_key( SDLK_LEFT, KMOD_NONE );
                    }
                    if ( sample == 23 )
                    {
                        test_key( SDLK_DOWN, KMOD_NONE );
                        test_key( SDLK_DOWN, KMOD_NONE );
                        test_key( SDLK_RIGHT, KMOD_NONE );
                    }
                    break;
                case 24:
                case 29:
                    test_key( SDLK_RETURN, KMOD_NONE );
                    break;
                case 25:
                    race.finish[0] = 100;
                    race.complete = 1;
                    break;
                case 26:
                    test_key( SDLK_SPACE, KMOD_NONE );
                    break;
                case 30:
                    break;
                case 31:
                    test_key( SDLK_k, KMOD_NONE );
                    test_key( SDLK_n, KMOD_NONE );
                    break;
                case 32:
                    test_key( SDLK_F10, KMOD_NONE );
                    test_key( SDLK_F2, KMOD_NONE );
                    test_key( SDLK_RETURN, KMOD_NONE );
                    test_key( SDLK_j, KMOD_NONE );
                    break;
                case 34:
                case 35:
                    test_key( SDLK_g, KMOD_NONE );
                    break;
                case 21:
                    intro_number = 36;
                    intro_time = 0;
                    previous = SDL_GetTicks( );
                    break;
            }
        }
        if ( sample_intro )
        {
            intro_number = bench_frame( sample, stride );
        }
        begin_frame( );
        unsigned long input_start = frame_begin;
        int target = track_number;
        int change_mode = 0;
        int commit_video = 0;
        if ( front_test )
        {
            front_sequence( sample, &race );
        }
        if ( menu_test && sample > 0 && sample < 7 )
        {
            static const SDLKey commands[] = { SDLK_F11, SDLK_s, SDLK_ESCAPE, SDLK_TAB, SDLK_ESCAPE, SDLK_RETURN };
            test_key( commands[sample-1], KMOD_NONE );
        }
        if ( renderer_test )
        {
            renderer_sequence( sample );
        }
        else if ( video_test )
        {
            video_sequence( sample );
        }
        SDL_Event event;
        unsigned held = pad_state( pad );
        if ( pad_test )
        {
            held = pad_sample( sample );
            if ( sample == 1 )
            {
                test_key( SDLK_F2, KMOD_NONE );
            }
            if ( sample == 6 || sample == 7 )
            {
                test_key( SDLK_TAB, KMOD_NONE );
            }
            if ( sample == 26 )
            {
                test_key( SDLK_n, KMOD_NONE );
            }
            if ( sample == 27 )
            {
                test_key( SDLK_j, KMOD_NONE );
                test_key( SDLK_TAB, KMOD_NONE );
            }
            if ( sample == 28 )
            {
                test_key( SDLK_PERIOD, KMOD_NONE );
            }
            if ( sample == 29 )
            {
                test_key( SDLK_HOME, KMOD_NONE );
            }
            if ( sample == 30 )
            {
                test_key( SDLK_d, KMOD_NONE );
            }
        }
        post_pad( pad_command( held & ~previous_pad, menu.open, intro_number, race.complete ) );
        previous_pad = held;
        while ( SDL_PollEvent( &event ) )
        {
            if ( event.type == SDL_KEYDOWN || event.type == SDL_MOUSEBUTTONDOWN ||
                 event.type == SDL_JOYBUTTONDOWN || event.type == SDL_MOUSEMOTION )
            {
                last_input = SDL_GetTicks( );
            }
            if ( home && event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F11 )
            {
                request_intro = 1;
                continue;
            }
            if ( intro_test && event.type == SDL_KEYDOWN && event.key.which != TEST_KEYBOARD &&
                 event.key.keysym.sym != SDLK_ESCAPE )
            {
                continue;
            }
            if ( max_test || log_test )
            {
                if ( event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) )
                {
                    running = 0;
                    failed = 1;
                }
                continue;
            }
            if ( menu.open && !records_open && !video.open && event.type == SDL_MOUSEBUTTONDOWN &&
                 event.button.button == SDL_BUTTON_LEFT )
            {
                int x = event.button.x * 320 / video_width;
                int y = event.button.y * 200 / video_height;
                SDLKey command = SDLK_UNKNOWN;
                if ( pause_page )
                {
                    if ( pause_page == PAUSE_MAIN && x >= 48 && x < 272 && y >= 48 && y < 160 )
                    {
                        pause_row = (y-48) / 16;
                        command = SDLK_RETURN;
                    }
                }
                else if ( front && page != QUICK_PAGE )
                {
                    command = front_click( &menu, x, y );
                }
                else if ( x >= 24 && x < 104 && y >= 175 && y < 193 )
                {
                    command = SDLK_s;
                }
                if ( command == SDLK_UNKNOWN )
                {
                    continue;
                }
                event.type = SDL_KEYDOWN;
                event.key.keysym.sym = command;
            }
            if ( video.open && (event.type == SDL_MOUSEMOTION || event.type == SDL_MOUSEBUTTONDOWN ||
                                event.type == SDL_MOUSEBUTTONUP) )
            {
                SDLKey command = SDLK_UNKNOWN;
                if ( video.open == 2 )
                {
                    if ( event.type == SDL_MOUSEBUTTONDOWN )
                    {
                        int y = event.button.y * 200 / video_height;
                        if ( event.button.button == SDL_BUTTON_RIGHT )
                        {
                            command = SDLK_ESCAPE;
                        }
                        else if ( y >= 23 && y < 193 && event.button.button == SDL_BUTTON_LEFT )
                        {
                            video.selection = (y-23) / 10;
                            command = SDLK_RETURN;
                        }
                    }
                }
                else
                {
                    command = video_pointer( &video, &event );
                }
                if ( command == SDLK_UNKNOWN )
                {
                    continue;
                }
                event.type = SDL_KEYDOWN;
                event.key.keysym.sym = command;
            }
            if ( event.type == SDL_KEYDOWN && !replay && !intro_bench )
            {
                SDLKey key = event.key.keysym.sym;
                if ( video.open )
                {
                    if ( video.open == 2 )
                    {
                        key = detail_key( &video, key );
                        if ( key == SDLK_UNKNOWN )
                        {
                            continue;
                        }
                    }
                    if ( key == SDLK_ESCAPE || key == SDLK_F10 )
                    {
                        video.open = 0;
                    }
                    else if ( key == SDLK_RETURN || key == SDLK_KP_ENTER )
                    {
                        commit_video = 1;
                        change_mode = requested_gl != video.draft.value[RENDERER_ROW] - 1 ||
                                      widths[video.draft.value[SIZE_ROW]] != video_width ||
                                      video.draft.value[FULLSCREEN_ROW] != !!(screen->flags&SDL_FULLSCREEN);
                        break;
                    }
                    else
                    {
                        video_key( &video, key );
                    }
                    continue;
                }
                if ( menu.open && pause_page == PAUSE_MAIN && key == SDLK_F2 )
                {
                    pause_page = 0;
                }
                if ( menu.open && pause_page )
                {
                    key = pause_key( &menu, key, &running );
                    if ( key == SDLK_END )
                    {
                        if ( track_number != 5 && !change_track( 5 ) )
                        {
                            message( track_error );
                            continue;
                        }
                        pause_page = 0;
                        page = HOME_PAGE;
                        choice = START_CHOICE;
                        playback = 0;
                        practice = 0;
                        cup = (struct Cup){ 0 };
                        intro_number = 1;
                        intro_time = 0;
                        paused = 0;
                        start_grid( &race, 0 );
                        continue;
                    }
                    if ( key == SDLK_UNKNOWN )
                    {
                        continue;
                    }
                }
                else if ( front && menu.open && !records_open )
                {
                    key = front_key( &menu, key, &running );
                    if ( key == SDLK_UNKNOWN )
                    {
                        continue;
                    }
                }
                if ( menu.open && !records_open && (key == SDLK_s || key == SDLK_g) )
                {
                    video = (struct VideoPanel){ .open = key == SDLK_g ? 2 : 1 };
                    driver_notice = NULL;
                    video.driver = selected_driver;
                    video.aga = driver_menu && active_driver == DRIVER_AGA && video_width == 320;
                    video.row = video_first( &video, 0 );
                    video.scale = aga_layout( );
                    video.draft = video_snapshot( screen, menu.quality, mask + 4 * textured + 8 * flags );
                    continue;
                }
                if ( menu.open && (key == SDLK_TAB || (records_open && key == SDLK_ESCAPE)) )
                {
                    records_open ^= 1;
                    continue;
                }
                if ( records_open && key != SDLK_F10 )
                {
                    continue;
                }
                if ( key == SDLK_F10 || key == SDLK_ESCAPE )
                {
                    records_open = 0;
                    menu.open = !menu.open;
                    pause_page = menu.open && !intro_number && !race.complete && key == SDLK_ESCAPE ? PAUSE_MAIN : 0;
                    pause_row = 0;
                    if ( menu.open )
                    {
                        page = HOME_PAGE;
                        choice = START_CHOICE;
                        menu = (struct RaceMenu){ 1, 0, track_number, selected_model, numcars == 1 ? 5 : numcars,
                                                  numcars == 1 ? MODE_COUNT : 0, half_rows * 2 + short_view, music_enabled, effects_level, music_level };
                    }
                    if ( sound )
                    {
                        SDL_LockAudio( );
                        menu_audio = menu.open;
                        SDL_UnlockAudio( );
                    }
                    previous = SDL_GetTicks( );
                    continue;
                }
                if ( menu.open )
                {
                    if ( menu_input( &menu, key ) )
                    {
                        if ( !apply_menu( &menu ) )
                        {
                            continue;
                        }
                        source_slot = -1;
                        practice = 0;
                        target = track_number;
                        carry_ms = 0;
                        intro_number = 0;
                        start_grid( &race, 0 );
                        dust = 0;
                        if ( sound )
                        {
                            SDL_LockAudio( );
                            menu_audio = 0;
                            SDL_UnlockAudio( );
                        }
                        previous = SDL_GetTicks( );
                    }
                    continue;
                }
            }
            if ( event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) )
            {
                running = 0;
            }
            if ( event.type != SDL_KEYDOWN )
            {
                continue;
            }
            SDLKey pressed = event.key.keysym.sym;
            if ( !intro_number && cup.series && (pressed == SDLK_F5 || pressed == SDLK_F6 ||
                 pressed == SDLK_F7 || pressed == SDLK_F8 || pressed == SDLK_i || pressed == SDLK_j) )
            {
                message( "CUP ACTIVE   F10 MENU" );
                continue;
            }
            if ( playback && (pressed == SDLK_F5 || pressed == SDLK_F6 || pressed == SDLK_F7 ||
                 pressed == SDLK_F8 || pressed == SDLK_i) )
            {
                playback = 0;
            }
            switch ( event.key.keysym.sym )
            {
                case SDLK_1:
                case SDLK_2:
                case SDLK_3:
                case SDLK_4:
                case SDLK_5:
                case SDLK_6:
                case SDLK_7:
                case SDLK_8:
                case SDLK_9:
                case SDLK_0:
                    if ( !speed_test && !intro_bench && !replay )
                    {
                        int modifiers = event.key.keysym.mod;
                        if ( pressed >= SDLK_1 && pressed <= SDLK_4 && (modifiers&(KMOD_SHIFT|KMOD_CTRL)) )
                        {
                            message( cycle_mip_width( pressed - SDLK_1, modifiers & KMOD_CTRL ) );
                        }
                        else
                        {
                            message( cycle_limit( pressed - SDLK_0 ) );
                        }
                        reset_window( );
                        frame_interval = 0;
                    }
                    break;
                case SDLK_LEFTBRACKET:
                case SDLK_RIGHTBRACKET:
                {
                    replay_slot = (replay_slot + (pressed == SDLK_LEFTBRACKET ? 3 : 1)) % 4;
                    char slot_name[32];
                    snprintf( slot_name, sizeof( slot_name ), "REPLAY SLOT %d", replay_slot + 1 );
                    message( slot_name );
                    break;
                }
                case SDLK_d:
                    if ( playback && pause_tape && !race.complete )
                    {
                        branch_tape( );
                        practice = 1;
                        pause_tape = 0;
                        replay_slot = free_replay_slot( source_slot );
                        message( replay_slot == source_slot ? "SLOTS FULL   SELECT SLOT" : "PRACTICE   N SAVES TO FREE SLOT" );
                        previous = SDL_GetTicks( );
                    }
                    break;
                case SDLK_TAB:
                    if ( playback )
                    {
                        pause_tape ^= 1;
                        advance_tape = 0;
                    }
                    break;
                case SDLK_PERIOD:
                    if ( playback && pause_tape )
                    {
                        advance_tape = 1;
                    }
                    break;
                case SDLK_q:
                case SDLK_e:
                case SDLK_a:
                    if ( !playback && !intro_number && !race.complete && !replay )
                    {
                        manual = pressed != SDLK_a;
                        shift_request = (pressed == SDLK_e) - (pressed == SDLK_q);
                        message( manual ? "MANUAL   Q DOWN   E UP" : "AUTOMATIC" );
                    }
                    break;
                case SDLK_m:
                    music_enabled ^= 1;
                    message( music_enabled ? "MUSIC ON" : "MUSIC OFF" );
                    break;
                case SDLK_k:
                    if ( counted && !saved_round )
                    {
                        saved_round = checkpoint( &cup, tour_check ? "qaTourA.sav" : "TourA.sav", tour_check ? "qaTourB.sav" : "TourB.sav" );
                    }
                    video.draft = video_snapshot( screen, half_rows * 2 + short_view, mask + 4 * textured + 8 * flags );
                    int options = mask + 4 * textured + 8 * flags;
                    struct DriverProfile profile = capture_driver( screen, options );
                    int saved = driver_menu ? save_driver( &profile, active_driver, selected_driver ) :
                                put_record( video_path, &video.draft, sizeof( video.draft ) );
                    message( save_settings( options ) && saved ? "CONFIG SAVED" : "CONFIG WRITE FAILED" );
                    break;
                case SDLK_n:
                    if ( practice && replay_slot == source_slot )
                    {
                        message( "ORIGINAL REPLAY   CHOOSE ANOTHER SLOT" );
                    }
                    else if ( !intro_number && !playback )
                    {
                        message( save_tape( pad_test ? "qaPad.rpl" : tour_check ? "qaTour.rpl" : replay_path( replay_slot ) ) ? "REPLAY SAVED" : "NO REPLAY SAVED" );
                    }
                    break;
                case SDLK_j:
                    if ( !load_tape( pad_test ? "qaPad.rpl" : tour_check ? "qaTour.rpl" : replay_path( replay_slot ) ) )
                    {
                        message( "REPLAY LOAD FAILED" );
                        break;
                    }
                    if ( tape.track != track_number && !change_track( tape.track ) )
                    {
                        playback = 0;
                        tape_begin( );
                        message( track_error );
                        break;
                    }
                    source_slot = replay_slot;
                    playback = 1;
                    pause_tape = 0;
                    advance_tape = 0;
                    intro_number = 0;
                    target = track_number;
                    numcars = tape.grid;
                    selected_model = tape.model;
                    start_grid( &race, 0 );
                    dust = 0;
                    carry_ms = 0;
                    previous = SDL_GetTicks( );
                    break;
                case SDLK_F1:
                    show_profile = !show_profile;
                    measuring = show_profile || recording;
                    break;
                case SDLK_F2:
                    toggle_csv( );
                    break;
                case SDLK_i:
                    if ( !replay && !intro_bench )
                    {
                        target = 5;
                        intro_number = 1;
                        paused = 0;
                        intro_time = 0;
                        previous = SDL_GetTicks( );
                    }
                    break;
                case SDLK_h:
                    if ( intro_number )
                    {
                        show_titles ^= 1;
                    }
                    else
                    {
                        compact_hud ^= 1;
                    }
                    break;
                case SDLK_HOME:
                    if ( playback )
                    {
                        start_grid( &race, 0 );
                        carry_ms = 0;
                        previous = SDL_GetTicks( );
                    }
                    if ( intro_number && !intro_bench )
                    {
                        intro_number = 1;
                        intro_time = 0;
                        previous = SDL_GetTicks( );
                    }
                    break;
                case SDLK_LEFT:
                case SDLK_RIGHT:
                    if ( intro_number && !intro_bench )
                    {
                        paused = 1;
                        int step = event.key.keysym.sym == SDLK_LEFT ? -1 : 1;
                        intro_number = (intro_number-1+INTRO_LAST+step) % INTRO_LAST + 1;
                    }
                    break;
                case SDLK_F3:
                    if ( !intro_number )
                    {
                        chase_toggle( );
                    }
                    break;
                case SDLK_BACKSPACE:
                    if ( !intro_number && !race.complete && !race.countdown )
                    {
                        rescue = !playback;
                    }
                    break;
                case SDLK_g:
                    if ( !intro_number )
                    {
                        set_quality( short_view == 2 ? 0 : 4 );
                        message( short_view == 2 ? "SPRINT" : "FULL VIEW" );
                    }
                    break;
                case SDLK_F11:
                    if ( short_view == 2 )
                    {
                        short_view = 1;
                    }
                    half_rows ^= 1;
                    message( half_rows ? "320x100 DOUBLE" : "320x200" );
                    break;
                case SDLK_F9:
                    if ( !intro_number )
                    {
                        short_view = !short_view;
                        message( short_view ? "SHORT VIEW" : "FULL VIEW" );
                    }
                    break;
                case SDLK_F7:
                case SDLK_F8:
                    if ( intro_bench )
                    {
                        break;
                    }
                    if ( event.key.keysym.sym == SDLK_F7 )
                    {
                        selected_model = (selected_model+1) % MODELS;
                    }
                    else
                    {
                        numcars = numcars == 5 ? 8 : numcars == 8 ? GRID_SIZE : numcars == GRID_SIZE ? 2 : 5;
                    }
                    intro_number = 0;
                    start_grid( &race, replay );
                    dust = 0;
                    previous = SDL_GetTicks( );
                    break;
                case SDLK_F5:
                    if ( intro_bench )
                    {
                        break;
                    }
#ifdef WHIPLASH_DEMO
                    target = FIRST_TRACK;
#else
                    target = (target+22) % 24 + 1;
#endif
                    break;
                case SDLK_F6:
                    if ( intro_bench )
                    {
                        break;
                    }
#ifdef WHIPLASH_DEMO
                    target = FIRST_TRACK;
#else
                    target = target % 24 + 1;
#endif
                    break;
                case SDLK_UP:
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    if ( front && !intro_number && race.complete && pressed != SDLK_UP )
                    {
                        podium = (podium+1) % (counted ? 3 : 2);
                        break;
                    }
                    if ( event.key.keysym.sym != SDLK_UP && ((event.key.keysym.mod|SDL_GetModState( ))&KMOD_ALT) )
                    {
                        change_mode = 1;
                    }
                    else if ( intro_number && !intro_bench )
                    {
                        intro_number = 0;
                        start_grid( &race, replay );
                        dust = 0;
                        previous = SDL_GetTicks( );
                    }
                    break;
                case SDLK_F4:
                    change_mode = 1;
                    break;
#ifdef SWITCHABLE_Z
                case SDLK_z:
                    if ( !speed_test && !intro_bench && !replay )
                    {
                        if ( event.key.keysym.mod & KMOD_SHIFT )
                        {
                            z_mode = z_mode == Z_HYBRID ? Z_FULL : Z_HYBRID;
                        }
                        else
                        {
                            z_mode = z_mode == Z_OFF ? Z_FULL : Z_OFF;
                        }
                        reset_window( );
                        frame_interval = 0;
                        message( z_label( ) );
                    }
                    break;
#endif
                case SDLK_p:
                    roof_uv ^= 1;
                    message( roof_uv ? "ROOF UV SPAN" : "ROOF UV OFF" );
                    break;
                case SDLK_l:
                    mask ^= 1;
                    break;
                case SDLK_r:
                    mask ^= 2;
                    break;
                case SDLK_t:
                    textured ^= 1;
                    break;
                case SDLK_c:
                    flags ^= 1;
                    break;
                case SDLK_b:
                    flags ^= 2;
                    break;
                case SDLK_o:
                    flags ^= 4;
                    break;
                case SDLK_SPACE:
                    if ( intro_number )
                    {
                        paused = !paused && !intro_bench;
                        previous = SDL_GetTicks( );
                        break;
                    }
                    if ( counted )
                    {
                        if ( cup.round == 8 || !saved_round )
                        {
                            message( saved_round ? "CUP COMPLETE   F10 MENU" : "PRESS K TO RETRY SAVE" );
                            break;
                        }
                        int next = (cup.series-1) * 8 + cup.round + 1;
                        if ( !change_track( next ) )
                        {
                            message( track_error );
                            break;
                        }
                        target = track_number;
                    }
                    playback = 0;
                    practice = 0;
                    start_grid( &race, replay );
                    previous = SDL_GetTicks( );
                    carry_ms = 0;
                    dust = 0;
                    break;
                default:
                    break;
            }
        }
        if ( !running )
        {
            break;
        }
        end_stage( INPUT, input_start );
        if ( commit_video && driver_menu && video.driver != selected_driver )
        {
            int old_driver = active_driver;
            int options = mask + 4 * textured + 8 * flags;
            struct DriverProfile prior = capture_driver( screen, options );
            struct DriverProfile next;
            int destination;
            screen = select_driver( video.driver, &destination, &next, &prior, colors );
            if ( screen )
            {
                int saved = old_driver == destination ||
                            put_record( profile_path( old_driver ), &prior, sizeof( prior ) );
                selected_driver = video.driver;
                int bits = restore_driver( &next, destination );
                mask = bits & 3;
                textured = (bits>>2) & 1;
                flags = bits >> 3;
                menu.quality = half_rows * 2 + short_view;
                saved &= save_driver( &next, active_driver, selected_driver );
                video.open = 0;
                message( saved ? "VIDEO DRIVER SAVED" : "VIDEO WRITE FAILED" );
                report_driver( "Switched", flags );
            }
            else
            {
                screen = open_driver( old_driver, &prior, colors );
                if ( !screen )
                {
                    puts( "Could not restore the previous screen" );
                    failed = 1;
                    break;
                }
                restore_driver( &prior, old_driver );
                video.driver = selected_driver;
                driver_notice = " DRIVER UNAVAILABLE   PREVIOUS DISPLAY RESTORED ";
                report_driver( "Restored", flags );
            }
            commit_video = 0;
            change_mode = 0;
            pointer_visible = 0;
            current_palette = -1;
            menu_palette = -1;
            reset_window( );
            previous = SDL_GetTicks( );
            begin_frame( );
        }
        // Copper line repetition requires a single bitmap. Reopen on crossing this boundary.
        int next_pages = aga_pages;
        if ( commit_video && native_cpu( active_driver ) )
        {
            int scale_changed = video.aga && video.open == 1 && video.scale != aga_layout( );
            int native_view = scale_changed ? video.scale == FULL_1X1 :
                              video.draft.value[VIEW_ROW] == 4 && !aga_zoom;
            next_pages = native_view && video.draft.value[SIZE_ROW] == 0;
            change_mode |= next_pages != aga_pages;
        }
        if ( target != track_number || change_mode )
        {
            if ( target != track_number )
            {
                if ( change_track( target ) )
                {
                    if ( target != 5 )
                    {
                        intro_number = 0;
                    }
                    start_grid( &race, replay );
                    dust = 0;
                }
                else
                {
                    message( track_error );
                    failed |= test;
                }
            }
            if ( change_mode )
            {
                int old_full = !!(screen->flags&SDL_FULLSCREEN);
                int old_width = video_width, old_height = video_height, old_gl = requested_gl;
                int full = !old_full;
                if ( commit_video )
                {
                    int size = video.draft.value[SIZE_ROW];
                    requested_gl = video.draft.value[RENDERER_ROW] - 1;
                    video_width = widths[size];
                    video_height = heights[size];
                    full = video.draft.value[FULLSCREEN_ROW];
                }
                int previous_pages = aga_pages;
                aga_pages = next_pages;
                screen = video_mode( full, colors );
                if ( !screen || !!(screen->flags&SDL_FULLSCREEN) != full )
                {
                    printf( "Video rejected full=%d flags=%d error=%s\n", full, screen ? !!(screen->flags&SDL_FULLSCREEN) : -1, SDL_GetError( ) );
                    message( "VIDEO MODE UNAVAILABLE" );
                    commit_video = 0;
                    video.open = 0;
                    video_width = old_width;
                    video_height = old_height;
                    requested_gl = old_gl;
                    aga_pages = previous_pages;
                    screen = video_mode( old_full, colors );
                    failed |= test || video_test;
                }
                else
                {
                    ++switches;
                }
                if ( !screen )
                {
                    failed = 1;
                    break;
                }
            }
            current_palette = -1;
            reset_window( );
            previous = last_update;
            begin_frame( );
        }
        if ( commit_video )
        {
            int change_scale = video.aga && video.open == 1 && video.scale != aga_layout( );
            int keep_sampling = video.aga && menu.quality == video.draft.value[QUALITY_ROW];
            int old_lod = limits.threshold;
            int old_half = half_rows;
            int old_short = short_view;
            int bits = apply_video( video.draft.value );
            if ( keep_sampling )
            {
                half_rows = old_half;
                short_view = old_short;
            }
            if ( video.aga && old_lod == 1 && !video.draft.value[FAR_ROW] )
            {
                limits.threshold = old_lod;
            }
            mask = bits & 3;
            textured = (bits>>2) & 1;
            flags = bits >> 3;
            menu.quality = video.draft.value[QUALITY_ROW];
            if ( change_scale )
            {
                apply_aga_layout( &menu, video.scale );
                video.draft.value[VIEW_ROW] = view_size;
                video.draft.value[QUALITY_ROW] = menu.quality;
            }
            video.open = 0;
            int saved;
            if ( driver_menu )
            {
                struct DriverProfile profile = capture_driver( screen, bits );
                saved = save_driver( &profile, active_driver, selected_driver );
                report_driver( saved ? "Saved" : "WriteFailed", flags );
            }
            else
            {
                saved = put_record( video_path, &video.draft, sizeof( video.draft ) );
            }
            message( saved ? "VIDEO SAVED" : "VIDEO WRITE FAILED" );
            previous = SDL_GetTicks( );
        }
        Uint32 now = SDL_GetTicks( );
        if ( !replay && !intro_test && !intro_bench && !speed_test )
        {
            chase_rear( !intro_number && !menu.open && SDL_GetKeyState( NULL )[SDLK_v] );
        }
        if ( !menu.open && intro_number && !paused && !intro_bench && !sample_intro )
        {
            intro_time += (now-previous) * 36;
            intro_number = (intro_number-1+intro_time/1000) % INTRO_LAST + 1;
            intro_time %= 1000;
        }
        unsigned elapsed_ms = now - previous;
        if ( elapsed_ms > 500 )
        {
            elapsed_ms = 500;
        }
        if ( tour_check && sample == 30 )
        {
            elapsed_ms = 80;
        }
        if ( pad_test )
        {
            elapsed_ms = 500;
        }
        int fixed_step = replay && !(aga_choice >= 0 && aga_live);
        float dt = fixed_step ? 0.04f : elapsed_ms * 0.001f;
        previous = now;
        unsigned long keys_start = begin_stage( );
        Uint8 *keys = SDL_GetKeyState( NULL );
        int throttle = keys[SDLK_UP] || (held & (PAD_UP|RED));
        int brake = keys[SDLK_DOWN] || (held & (PAD_DOWN|BLUE));
        int steer = (keys[SDLK_RIGHT] || (held & PAD_RIGHT)) - (keys[SDLK_LEFT] || (held & PAD_LEFT));
        end_stage( INPUT, keys_start );
        int starting = race.countdown > 0;
        int previous_lap = race.lap;
        int service = race.service;
        int lives = race.lives;
        int gear = race.motor.car.byGearAyMax;
        int damaged = race.motor.car.fHealth < 100;
        int landed = race.flight.landings;
        int impacts = race.contacts + race.barriers + race.flight.landings;
        unsigned long physics = begin_stage( );
        carry_ms = intro_number || menu.open ? 0 : carry_ms + (fixed_step ? 40 : elapsed_ms);
        if ( playback && pause_tape )
        {
            carry_ms = !menu.open && advance_tape ? 10 : 0;
            advance_tape = 0;
        }
        int steps = carry_ms / 10;
        carry_ms %= 10;
        if ( sample >= WARM )
        {
            aga_steps += steps;
            aga_late += elapsed_ms >= 500;
        }
        for ( int step = 0; step < steps; ++step )
        {
            if ( replay )
            {
                int section = (int)( course_position( lap_distance( race.distance ) ) );
                float aim = course[section].turn * 0.5f - race.lane / 5500;
                float error = wrap_heading( aim - race.heading ) - 0.12f * race.steering;
                steer = (error>0.025f) - (error<-0.025f);
                brake = track_number == 5 && section >= 130 && section < 154 && race.speed > 13000;
                throttle = !brake;
            }
            if ( replay )
            {
                race_tick( &race, 0.01f, throttle, brake, steer );
            }
            else if ( !race.complete )
            {
                int laps = race.crossed[0];
                if ( numcars == 1 && (rescue || race.disabled || race.motor.car.fHealth <= 0) )
                {
                    trial_invalid = 1;
                }
                input_tick( &race, &throttle, &brake, &steer );
                if ( numcars == 1 && !practice && !playback && race.crossed[0] > laps )
                {
                    if ( trial_invalid )
                    {
                        message( "RECOVERY   NO RECORD" );
                    }
                    else
                    {
                        int result = save_lap( "TrialTimes.dat", track_number, selected_model, race.last );
                        if ( result )
                        {
                            message( result > 0 ? "NEW LAP RECORD" : "RECORD WRITE FAILED" );
                            previous = SDL_GetTicks( );
                        }
                    }
                    trial_invalid = 0;
                }
            }
        }
        end_stage( PHYSICS, physics );
        if ( cup.series && !counted && race.finish[0] )
        {
            score_round( &cup, &race );
            counted = 1;
            saved_round = checkpoint( &cup, tour_check ? "qaTourA.sav" : "TourA.sav", tour_check ? "qaTourB.sav" : "TourB.sav" );
        }
        if ( sound )
        {
            int song = menu.open ? 6 : intro_number ? 5 : 1 + (track_number-1) % 4;
            if ( !menu.open && !intro_number && race.complete )
            {
                song = counted && cup.round == 8 ? (standing( &cup, 0 ) == 1 ? 8 : 9) : 7;
            }
            if ( !music_enabled )
            {
                song = 0;
            }
            if ( song != song_id )
            {
                if ( !select_song( song ) )
                {
                    music_enabled = 0;
                    select_song( 0 );
                    message( "MUSIC FILE UNAVAILABLE" );
                }
                previous = SDL_GetTicks( );
            }
        }
        if ( !menu.open )
        {
            dust -= dt;
        }
        if ( impacts != race.contacts + race.barriers + race.flight.landings )
        {
            dust = 0.8f;
        }
        for ( int i = 0; i < numcars; ++i )
        {
            const struct Flight *pose = i ? &race.rivals[i-1] : &race.flight;
            damage_pose( i, i ? race.grid[i].health : race.motor.car.fHealth,
                         i ? race.grid[i].forward : race.speed, (int)( race.elapsed * 36 ) );
            wheel_pose( i, i ? race.rival_distance[i-1] : race.distance, i ? race.grid[i].forward : race.speed );
            flight_pose( i, pose->airborne || pose->recovery > 0, pose->lift, pose->pitch, pose->roll, race.grid[i].heading );
        }
        int slide = !intro_number && !race.flight.airborne && !race.complete && race.speed > 3600 &&
                    (brake || abs( race.motor.slip ) > 425);
        tire_effects( slide, dust - 0.45f );
        race_effects( brake, dust, race.heading, race.lean );
        int options = replay && preset >= 0 ? preset : mask + 4 * textured + 8 * flags;
        const unsigned char *frame;
        float position;
        if ( !race.complete )
        {
            podium = 0;
        }
        int scene = !front ? 0 : menu.open ? (!video.open && !records_open && !pause_page && page != QUICK_PAGE) :
                    (!intro_number && race.complete && podium < 2 && !playback && !replay ? 2 + podium : 0);
        int pointer = menu.open && !records_open;
        if ( pointer != pointer_visible )
        {
            SDL_ShowCursor( pointer ? SDL_ENABLE : SDL_DISABLE );
            pointer_visible = pointer;
        }
        aga_crop = (driver_menu ? active_driver == DRIVER_AGA : aga_choice >= 4) && !scene && !menu.open && !intro_number && !race.complete && video_width == 320 && !gpu_active && view_size == 0;
        int names = !panel_hidden && name_mode && name_mode != 2 && (flags & 1);
        int status = practice || playback || numcars == 1 || cup.series;
        int fixed_hud = !show_profile && !names && !counted;
        small_partial = aga_crop && !aga_zoom && fixed_hud && (panel_hidden || compact_hud) && !status;
        int repeat = aga_copper && aga_crop && fixed_hud ? (half_rows ? 4 : 2) : 0;
        int style = 0;
        if ( repeat )
        {
            if ( !panel_hidden )
            {
                prepare_map( );
                style = compact_hud ? SCAN_COMPACT | (track_number<<8) : SCAN_FULL;
                if ( compact_hud && sprite_option && !status )
                {
                    style = SCAN_SPRITES | SCAN_MESSAGE | (track_number<<8);
                }
            }
            if ( race.countdown > 0 && !(style & SCAN_SPRITES) )
            {
                style |= SCAN_LIGHTS;
            }
            else if ( race.elapsed < 1 || race.service || race.disabled > 0 || race.lives <= 0 )
            {
                style |= SCAN_MESSAGE;
            }
            if ( status )
            {
                style |= SCAN_STATUS;
            }
        }
        if ( scan_active && (scan_active != repeat || scan_style != style) )
        {
            stop_scan( );
            scan_active = 0;
            if ( sprite_active )
            {
                sprite_active = 0;
                current_palette = -1;
            }
        }
        if ( repeat && !scan_active )
        {
            bands_valid = 0;
            scan_style = style;
            build_scan_rows( repeat, style );
            if ( style & SCAN_SPRITES )
            {
                sprite_active = sprite_palette( colors ) && start_scan( screen, repeat, scan_row, sprite_pens );
                if ( sprite_active )
                {
                    current_palette = -1;
                    sprite_reset = 1;
                    memset( sprite_pixels, 1, sizeof( sprite_pixels ) );
                    puts( "SpriteHUD=on" );
                }
                else
                {
                    sprite_option = 0;
                    scan_style = SCAN_COMPACT | (track_number<<8);
                    if ( race.countdown > 0 )
                    {
                        scan_style |= SCAN_LIGHTS;
                    }
                    else if ( race.elapsed < 1 || race.service || race.disabled > 0 || race.lives <= 0 )
                    {
                        scan_style |= SCAN_MESSAGE;
                    }
                    build_scan_rows( repeat, scan_style );
                    puts( "SpriteHUD=unavailable fallback=software" );
                }
            }
            scan_active = (sprite_active || start_scan( screen, repeat, scan_row, NULL )) ? repeat : 0;
            if ( !scan_active )
            {
                puts( "Copper=unavailable fallback=zoom2" );
                aga_copper = 0;
            }
        }
        // Keep the displayed frame's palette until the next AGA frame is ready.
        int late_palette = aga_pages && (screen->flags & SDL_DOUBLEBUF);
        if ( !late_palette && scene != current_palette )
        {
            SDL_Color *active = scene ? desk_colors[scene-1] : (sprite_active ? sprite_colors : colors);
            SDL_SetColors( screen, active, 0, 256 );
            if ( output )
            {
                SDL_SetColors( output, active, 0, 256 );
            }
            if ( gpu_active )
            {
                front_palette( active );
            }
            current_palette = scene;
        }
        if ( scene )
        {
            position = 0;
            frame = desk[scene-1];
        }
        else if ( intro_number )
        {
            int section;
            int cut;
            frame = intro_bench || sample_intro || intro_test ? intro_frame( intro_number, options, &section ) :
                    show_intro_frame( intro_number, options, &section, &cut );
            if ( !frame )
            {
                puts( "Cannot load INTRO6" );
                failed = 1;
                break;
            }
            position = section;
        }
        else
        {
            race_scale = 4 + view_size;
            race_grid( race.positions, race.lanes, options >> 3 );
            position = course_position( lap_distance( race.distance ) );
            chase_interval( menu.open ? 0 : dt, race.flight.recovery > 0 );
#ifdef SPAN_STATS
            if ( object_grid && sample >= WARM )
            {
                start_objects( );
            }
#endif
            frame = drive_frame( position, race.lane, 0, options & 3, (options >> 2) & 1 );
#ifdef SPAN_STATS
            if ( object_grid && sample >= WARM )
            {
                finish_objects( sample );
            }
#endif
        }
        if ( sound )
        {
            unsigned long engine_start = begin_stage( );
            float rpm = intro_number ? intro_rpm( intro_number ) : race.motor.car.fRPMRatio;
            race_sound( &race, previous_lap, service, lives, gear, damaged && race.service && race.motor.car.fHealth >= 100 );
            engine_state( !intro_number && race.complete ? 0 : rpm, intro_number || replay || throttle,
                          impacts != race.contacts + race.barriers + race.flight.landings, slide,
                          landed != race.flight.landings, starting && !race.countdown, race.impact_side );
            end_stage( ENGINE, engine_start );
        }
        unsigned long copy = begin_stage( );
        double_frame = NULL;
        if ( sample == WARM && aga_choice >= 0 )
        {
            band_rows = 0;
            reset_double_stats( );
        }
        SDL_Surface *shown = front && (scene || menu.open || !intro_number) ? menu_target( screen ) : screen;
        if ( shown == menu640 && menu_palette != scene )
        {
            SDL_SetColors( shown, scene ? desk_colors[scene-1] : colors, 0, 256 );
            menu_palette = scene;
        }
        if ( SDL_LockSurface( shown ) < 0 )
        {
            failed = 1;
            break;
        }
        if ( scene )
        {
            // The frontend fills the entire selected surface.
        }
        else if ( (gpu_active || output) && !intro_number )
        {
            memset( shown->pixels, 253, shown->pitch * shown->h );
        }
        else if ( aga_crop && aga_zoom )
        {
            if ( !pairs[1] || pairs[17] != (sprite_active ? sprite_pens[17] : 17) * 257 )
            {
                for ( int x = 0; x < 256; ++x )
                {
                    pairs[x] = (sprite_active ? sprite_pens[x] : x) * 257;
                }
            }
            if ( double_mode < 0 )
            {
                double_mode = (SysBase->AttnFlags & AFF_68040) ? 2 : 0;
            }
            if ( sprite_active && race.countdown > 0 )
            {
                invalidate_double( );
            }
            else if ( scan_active && double_mode && !(shown->flags & SDL_HWSURFACE) )
            {
                double_frame = frame;
            }
            int stride = half_rows ? 4 : 2;
            for ( int y = 0; y < 200; y += stride )
            {
                int first = scan_active ? scan_row[y] : y;
                int last = scan_active ? scan_row[y+stride] : y + stride;
                if ( double_frame && last == first + 1 )
                {
                    continue;
                }
                Uint8 *base = shown->pixels;
                Uint8 *dst = base + first * shown->pitch;
                expand_scene_row( shown, first, frame + (50+y/2) * 320 + 80 );
                for ( int row = first + 1; row < last; ++row )
                {
                    memcpy( base + row * shown->pitch, dst, 320 );
                }
            }
        }
        else if ( aga_crop )
        {
            if ( !small_partial || !aga_was_small )
            {
                memset( shown->pixels, dark, shown->h * shown->pitch );
            }
            else
            {
                pixel_box( shown, 224, 0, 96, 36, dark );
                pixel_box( shown, 0, 132, 80, 64, dark );
                pixel_box( shown, 256, 164, 64, 36, dark );
                pixel_box( shown, 64, 190, 192, 5, dark );
            }
            for ( int y = 50; y < 150; ++y )
            {
                unsigned char *dst = (unsigned char *)shown->pixels + y * shown->pitch + 80;
                memcpy( dst, frame + (half_rows ? y & ~1 : y) * 320 + 80, 160 );
            }
        }
        else if ( shown == menu640 )
        {
            for ( int y = 0; y < 200; ++y )
            {
                Uint8 *row = (Uint8 *)shown->pixels + y * 2 * shown->pitch;
                const Uint8 *src = frame + (half_rows ? y & ~1 : y) * 320;
                for ( int x = 0; x < 320; ++x )
                {
                    row[x*2] = row[x*2+1] = src[x];
                }
                memcpy( row + shown->pitch, row, 640 );
            }
        }
        else if ( half_rows )
        {
            for ( int y = 0; y < 200; y += 2 )
            {
                unsigned char *dst = (unsigned char *)screen->pixels + y * screen->pitch;
                memcpy( dst, frame + y * 320, 320 );
                memcpy( dst + screen->pitch, frame + y * 320, 320 );
            }
        }
        else if ( screen->pitch == 320 )
        {
            memcpy( screen->pixels, frame, 64000 );
        }
        else
        {
            for ( int y = 0; y < 200; ++y )
            {
                memcpy( (unsigned char *)screen->pixels + y * screen->pitch, frame + y * 320, 320 );
            }
        }
        if ( !aga_crop && !scene && !intro_number && view_size < 4 )
        {
            int dx = (4-view_size) * 20;
            int dy = (200-25*race_scale) / 2;
            video_box( shown, 0, 0, 320, dy, dark );
            video_box( shown, 0, dy + 25 * race_scale, 320, 200-dy-25*race_scale, dark );
            video_box( shown, 0, dy, dx, 25 * race_scale, dark );
            video_box( shown, 320 - dx, dy, dx, 25 * race_scale, dark );
        }
        end_stage( COPY, copy );
        unsigned long hud_start = begin_stage( );
        int original_bright = bright;
        int original_dark = dark;
        if ( sprite_active )
        {
            draw_sprite_panel( &race );
            bright = sprite_pens[bright];
            dark = sprite_pens[dark];
        }
        packed_hud = scan_active;
        if ( scene == 1 )
        {
            front_screen( shown, &menu );
        }
        else if ( scene )
        {
            finish_screen( shown, &race );
        }
        else if ( menu.open )
        {
            if ( video.open == 2 )
            {
                draw_detail( shown, &video );
            }
            else if ( video.open )
            {
                draw_video( shown, &video );
            }
            else if ( pause_page )
            {
                draw_pause( shown, &menu );
            }
            else if ( records_open )
            {
                record_board( shown );
            }
            else
            {
                race_menu( shown, &menu );
            }
        }
        else if ( intro_number )
        {
            if ( !paused && show_titles && !intro_bench )
            {
                attract_title( shown, intro_number );
            }
            char info[48];
            snprintf( info, sizeof( info ), " INTRO6 %04d %s ", intro_number, paused ? "PAUSE" : "ENTER DRIVE" );
            if ( paused || show_profile )
            {
                label( shown, 3, 3, info );
            }
        }
        else
        {
            if ( counted )
            {
                standings( shown );
            }
            else
            {
                hud( shown, &race );
                if ( !sprite_active && !race.complete && (aga_crop || (!replay && !speed_test)) && !panel_hidden )
                {
                    circuit_hud( shown, &race, flags & 1 );
                }
                int inset = aga_crop || active_driver == DRIVER_AGA;
                if ( practice && !playback )
                {
                    label( shown, inset ? 72 : 8, 166, " PRACTICE   RECORDS OFF " );
                }
                else if ( playback )
                {
                    char status[64];
                    const char *state = cursor >= tape.count ? "END" : pause_tape ? "PAUSED" : "PLAY";
                    snprintf( status, sizeof( status ), " %s %.2f / %.2f   TAB PAUSE   SPACE DRIVE ", state, cursor * 0.01f, tape.count * 0.01f );
                    label( shown, inset ? 72 : 20, 181, status );
                }
                else if ( numcars == 1 )
                {
                    char info[48];
                    unsigned ms = records.best[track_number-1];
                    snprintf( info, sizeof( info ), " TIME TRIAL   RECORD %u.%03u %s ", ms / 1000, ms % 1000, trial_invalid ? "INVALID" : "" );
                    label( shown, inset ? 72 : 8, 166, info );
                }
                else if ( cup.series )
                {
                    char info[40];
                    snprintf( info, sizeof( info ), " CUP %u   ROUND %u OF 8 ", cup.series, cup.round+1 );
                    label( shown, 110, 180, info );
                }
            }
        }
        end_stage( HUD, hud_start );
        unsigned long overlay = begin_stage( );
        if ( !scene && !menu.open )
        {
            draw_profile( shown, aga_crop || active_driver == DRIVER_AGA, gpu_active ? "GL" : driver_names[active_driver] );
        }
        packed_hud = 0;
        bright = original_bright;
        dark = original_dark;
        SDL_UnlockSurface( shown );
        end_stage( OVERLAY, overlay );
        if ( late_palette && scene != current_palette )
        {
            SDL_SetColors( screen, scene ? desk_colors[scene-1] : colors, 0, 256 );
            current_palette = scene;
        }
        unsigned long aga0 = profile_time( );
        unsigned long present = begin_stage( );
        if ( gpu_active )
        {
            present_direct( shown->pixels, shown->pitch, shown == menu640 ? (scene || intro_number ? 2 : 3) : (scene || intro_number), sample );
        }
        else if ( !present_indexed( shown, scene || intro_number ) )
        {
            failed = 1;
            break;
        }
        end_stage( PRESENT, present );
        if ( sample >= WARM )
        {
            aga_present += profile_time( ) - aga0;
        }
        finish_frame( (int)( position ), race.lap, !!(screen->flags&SDL_FULLSCREEN) );
        if ( test )
        {
            visited |= 1UL << (track_number-1);
            if ( sample == 29 || sample == 36 || sample == 46 )
            {
                char path[32];
                sprintf( path, "frame%d.bmp", sample );
                failed |= SDL_SaveBMP( shown, path ) != 0;
            }
            if ( sample % 10 == 0 )
            {
                printf( "%d track=%d full=%d overlay=%d csv=%d fps=%d\n", sample, track_number,
                        !!(screen->flags&SDL_FULLSCREEN), show_profile, !!recording, displayed_fps );
                fflush( stdout );
            }
        }
        if ( intro_test )
        {
#ifdef SWITCHABLE_Z
            if ( sample == 0 || sample == 4 || sample == 8 )
            {
                failed |= terrain_active != initial_terrain;
            }
            if ( sample >= 1 && sample <= 8 )
            {
                static const int expected[] = { Z_OFF, Z_FULL, Z_HYBRID, Z_FULL, Z_FULL, Z_OFF, Z_HYBRID, Z_FULL };
                failed |= z_mode != expected[sample-1];
                puts( z_label( ) );
            }
#endif
            if ( check_mips && sample <= 3 )
            {
                failed |= mip_limit != (sample == 1 || sample == 2);
                failed |= common_mip_width( ) != (sample == 2 ? 64 : 128);
            }
            if ( check_mips && sample >= 4 && sample <= 8 )
            {
                failed |= mip_limit != (sample == 8 ? 0 : 7);
                for ( int i = 0; i < MIP_GROUPS; ++i )
                {
                    int original = i == MIP_CARS ? 64 : 128;
                    failed |= mip_width[i] != (sample < 8 && i <= sample - 4 ? original / 2 : original);
                }
            }
            if ( sample >= 1 && sample <= 8 )
            {
                int limited = sample <= 3 || sample == 6 || sample == 7;
                // Match the pressed keys relative to the selected starting preset.
                int steps = sample == 1 || sample == 6 ? 1 : (sample == 2 ? 2 : 3);
                int model = (initial_limits.model+steps) % MODEL_MODES;
                static const int next_distance[] = { [0] = 32, [32] = 24, [24] = 16, [16] = 12, [12] = 0 };
                static const int next_range[] = { [0] = 24, [24] = 16, [16] = 12, [12] = 0 };
                static const int next_threshold[] = { [32] = 24, [24] = 16, [16] = 12, [12] = 10, [10] = 8, [8] = 6, [6] = 32 };
                int threshold = next_threshold[initial_limits.threshold];
                failed |= limits.road != (limited ? next_range[initial_limits.road] : initial_limits.road);
                failed |= limits.scenery != (limited ? next_range[initial_limits.scenery] : initial_limits.scenery);
                failed |= limits.cars != (limited ? next_distance[initial_limits.cars] : initial_limits.cars);
                failed |= limits.threshold != (limited ? threshold : initial_limits.threshold);
                failed |= limits.model != (limited ? model : initial_limits.model);
                failed |= limits.hide_clouds != (initial_limits.hide_clouds ^ limited);
                int terrain_mode = sample == 1 || sample == 6 ? LAND_ROWS : (sample == 2 ? LAND_COLUMNS : LAND_ADAPT);
                failed |= limits.light_uv != (initial_limits.light_uv ^ limited);
                failed |= limits.terrain_mode != (limited ? terrain_mode : initial_terrain);
            }
            if ( sample == 23 || sample == 25 )
            {
                failed |= SDL_SaveBMP( shown, sample == 23 ? "cup.bmp" : "points.bmp" ) != 0;
            }
            if ( sample == 24 )
            {
                failed |= track_number != 1 || cup.series != 1 || !music_enabled || song_id != 1;
            }
            if ( sample == 25 )
            {
                failed |= !counted || !saved_round || cup.round != 1 || cup.score[0] != 25;
            }
            if ( sample == 26 || sample == 29 )
            {
                failed |= track_number != 2 || cup.round != 1 || cup.score[0] != 25 || counted;
            }
            if ( sample == 33 )
            {
                printf( "playback=%d samples=%u music_buffers=%u song=%d\n", playback, tape.count, music_buffers, song_id );
                failed |= !playback || cup.series || !music_buffers || !tape.count;
            }
            if ( sample == 12 || sample == 13 )
            {
                failed |= !menu.open;
            }
            if ( sample == 14 )
            {
                failed |= menu.open || intro_number || selected_model != 1 || numcars != 16 || race.countdown <= 0;
            }
            if ( sample == 19 )
            {
                failed |= menu.open || selected_model != 2 || numcars != 2 || !short_view;
            }
            if ( sample == 13 || sample == 15 || sample == 16 || sample == 17 || sample == 21 )
            {
                char shot[24];
                snprintf( shot, sizeof( shot ), "setup%d.bmp", sample );
                failed |= SDL_SaveBMP( shown, shot ) != 0;
            }
            if ( sample == 34 )
            {
                failed |= short_view != 2 || SDL_SaveBMP( shown, "sprint.bmp" ) != 0;
            }
            if ( sample == 35 )
            {
                failed |= short_view != 0;
            }
            failed |= half_rows != ((sample >= 1 && sample < 4) || sample == 34);
            failed |= roof_uv != (sample < 1 || sample >= 4);
            if ( sample == 1 || sample == 2 || sample == 3 )
            {
                failed |= !paused || intro_number != (sample == 2 ? 2 : 1);
            }
            if ( sample == 6 || sample == 8 )
            {
                failed |= intro_number != 0;
            }
            if ( sample == 10 )
            {
                failed |= !intro_number;
            }
            printf( "sample=%d intro=%d paused=%d section=%d\n", sample, intro_number, paused, (int)( position ) );
            fflush( stdout );
        }
        if ( pad_test )
        {
            if ( sample == 4 || sample == 10 || sample == 21 )
            {
                const char *path = sample == 4 ? "team.bmp" : sample == 10 ? "trial.bmp" : "solo.bmp";
                failed |= SDL_SaveBMP( shown, path ) != 0;
            }
            if ( sample == 10 )
            {
                failed |= !menu.open || menu.mode != MODE_COUNT || menu.model != 1;
            }
            if ( sample == 21 )
            {
                failed |= menu.open || numcars != 1 || !manual || race.speed <= 0;
            }
            if ( sample == 6 )
            {
                failed |= !records_open || SDL_SaveBMP( shown, "records.bmp" ) != 0;
            }
            if ( sample == 30 )
            {
                failed |= playback || !practice || replay_slot != free_replay_slot( source_slot );
            }
            if ( sample >= 27 && sample <= 29 )
            {
                failed |= !playback || !pause_tape || cursor != (sample == 28 ? 1 : 0);
            }
            printf( "pad=%d solo=%d speed=%.1f manual=%d tape=%u failed=%d\n",
                    sample, numcars == 1, race.speed, manual, cursor, failed );
        }
        if ( (max_test && (options != 63 || half_rows || short_view || !roof_uv || !intro_number ||
                           !(screen->flags&SDL_FULLSCREEN))) || (log_test && (!recording || show_error)) )
        {
            failed = 1;
        }
        if ( speed_test && sample >= WARM )
        {
            durations[sample-WARM] = SDL_GetTicks( ) - wall_start;
        }
        if ( front_test )
        {
            failed |= check_front( shown, sample, scene, menu.open, video.open );
            if ( sample == 37 )
            {
                running = 0;
            }
        }
        ++sample;
        if ( menu_test )
        {
            failed |= menu.open != (sample <= 6) || video.open != (sample == 3) ||
                      records_open != (sample == 5) || !!intro_number != (sample <= 6);
            if ( sample == 1 )
            {
                failed |= SDL_SaveBMP( shown, "setup.bmp" ) != 0;
            }
            if ( sample == 3 && shown->w == 640 )
            {
                failed |= SDL_SaveBMP( shown, "amiga640.bmp" ) != 0;
            }
            if ( sample == 9 )
            {
                failed |= attract_runs != 2;
                printf( "Menu to race track=%d cars=%d gpu=%d status=%d\n", track_number, numcars, gpu_active, failed );
                running = 0;
            }
        }
        if ( renderer_test )
        {
            if ( sample == 1 || sample == 3 || sample == 6 )
            {
                int software = sample == 3;
                failed |= requested_gl != (software ? 0 : -1) || gpu_active != (software ? 0 : started_gpu);
                printf( "Switch frame=%d auto=%d gpu=%d quark=%d\n", sample, requested_gl < 0, gpu_active, quark_active && gpu_active );
                if ( sample == 1 )
                {
                    failed |= SDL_SaveBMP( shown, "backend.bmp" ) != 0;
                }
            }
            if ( sample == 9 )
            {
                failed |= switches != 2 || menu.open || video.open;
                printf( "Renderer switches=%d status=%d\n", switches, failed );
                running = 0;
            }
        }
        else if ( video_test )
        {
            failed |= verify_video( screen, &video, sample, flags );
            if ( sample == 17 )
            {
                failed |= switches != 5 || menu.open;
                printf( "Video switches=%d status=%d\n", switches, failed );
                running = 0;
            }
        }
        if ( pad_test && sample == 31 )
        {
            failed |= !sound || !callbacks;
            for ( int i = 0; i < EXTRA_SOUNDS; ++i )
            {
                failed |= !extra_size[i];
            }
            printf( "Controller=%d audio=%lu status=%d\n", !!pad, callbacks, failed );
            running = 0;
        }
        if ( speed_test )
        {
            if ( sample == WARM )
            {
                wall_start = SDL_GetTicks( );
            }
            if ( aga_choice >= 0 && sample == WARM + samples && !failed )
            {
                print_double_stats( );
                printf( "Native rows=%lu\n", band_rows );
                printf( "test=%s cars=%d n=%d ms=%lu flip=%lu hz=%lu audio=%lu times=",
                        aga_names[aga_choice], numcars, samples, (unsigned long)durations[samples-1], aga_present, frequency, callbacks );
                for ( int i = 0; i < samples; ++i )
                {
                    printf( "%lu,", (unsigned long)( durations[i] - (i ? durations[i-1] : 0) ) );
                }
                printf( " steps=%d late=%d distance=%ld\n", aga_steps, aga_late, (long)race.distance );
                fflush( stdout );
                if ( aga_photo )
                {
                    char path[40];
                    snprintf( path, sizeof( path ), "%s.bmp", aga_names[aga_choice] );
                    if ( scan_active )
                    {
                        if ( double_frame )
                        {
                            restore_scene_rows( shown );
                        }
                        expand_scan_capture( shown );
                        if ( sprite_active )
                        {
                            composite_capture( shown );
                        }
                    }
                    SDL_SaveBMP( shown, path );
                    if ( scan_proof )
                    {
                        SDL_Delay( 3500 );
                    }
                }
                if ( aga_series && aga_choice < aga_last )
                {
                    ++aga_choice;
                    sample = 0;
                    continue;
                }
            }
            running = running && !failed && sample < WARM + samples;
        }
        else if ( intro_bench )
        {
            running = sample < INTRO_LAST;
            intro_number = sample + 1;
        }
        else if ( intro_test )
        {
            running = sample < (tour_check ? 36 : 22);
        }
        else if ( replay )
        {
            if ( timed && sample % 100 == 0 )
            {
                split[sample/100-1] = SDL_GetTicks( ) - wall_start;
            }
            running = sample < (test ? 125 : (timed ? 1000 : 2000));
        }
        else if ( SDL_GetTicks( ) - previous < 10 )
        {
            SDL_Delay( 1 );
        }
    }
#ifdef SPAN_STATS
    if ( object_grid )
    {
        failed |= sample != WARM + samples || face_overflow || ferror( stdout );
        speed_test = 0;
        replay = 0;
    }
#endif
    if ( speed_test )
    {
#ifdef TOUR_BENCH
        printf( "track=%d grid=%d jump=%d landing=%d reset=%d lap=%d elapsed=%.3f music=%u\n",
                track_number, numcars, race.flight.jumps, race.flight.landings, race.flight.recoveries,
                race.lap, race.elapsed, music_buffers );
#endif
        failed |= sample != WARM + samples || !sound || !callbacks || (bench_music && !music_buffers);
        if ( !failed )
        {
            printf( "frames=%d wall_ms=%lu callbacks=%lu\n", samples, (unsigned long)( durations[samples-1] ), callbacks );
            if ( max_test )
            {
                unsigned long elapsed = durations[samples-1];
                unsigned long rate = elapsed ? samples * 100000UL / elapsed : 0;
                printf( "full=320x200 grid=%d music_buffers=%u csv=%d fps=%lu.%02lu\n",
                        numcars, music_buffers, log_test, rate / 100, rate % 100 );
            }
            for ( int i = 0; i < samples; ++i )
            {
                printf( "%d,%lu\n", sample_intro ? stride / 2 + i * stride : i + WARM,
                        (unsigned long)( durations[i] - (i ? durations[i-1] : 0) ) );
            }
        }
    }
    if ( timed )
    {
        failed |= sample != 1000 || race.lap < 2 || race.flight.landings == 0;
        printf( "wall_ms=%lu jumps=%d landings=%d resets=%d\n", (unsigned long)( split[9] ),
                race.flight.jumps, race.flight.landings, race.flight.recoveries );
        for ( int i = 0; i < 10; ++i )
        {
            printf( "block=%d ms=%lu\n", i + 1, (unsigned long)( split[i]-(i ? split[i-1] : 0) ) );
        }
    }
    stop_csv( );
    if ( sound )
    {
        select_song( 0 );
        SDL_CloseAudio( );
    }
    release_menu640( );
    close_direct_display( );
    if ( pad )
    {
        SDL_JoystickClose( pad );
    }
    SDL_Quit( );
    if ( replay )
    {
        printf( "frames=%d tracks=%06lx switches=%d callbacks=%lu log=%s lap=%d last=%.3f rank=%d\n",
                sample, visited, switches, callbacks, csv_path, race.lap, race.last, race.rank );
        failed |= show_error || (audio && (!sound || !callbacks));
        if ( test )
        {
            failed |= switches != 2 || visited != TRACK_MASK || sample != 125;
        }
    }
    return failed ? 20 : 0;
}
