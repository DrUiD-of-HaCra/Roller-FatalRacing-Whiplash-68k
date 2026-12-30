#include "polytex.h"
#include "Track.h"
#include "Depth.h"
#include "Profile.h"
static float road[MAX_SECTIONS][4][3];

#include "carplans.h"
#include <math.h>
static float terrain[MAX_SECTIONS][6][3];
static int material[MAX_SECTIONS][11];
static unsigned char track_uv[MAX_SECTIONS][11];
static unsigned char no_ground[MAX_SECTIONS], roof_cap[MAX_SECTIONS];
static unsigned char attached_land[MAX_SECTIONS];
#ifdef SWITCHABLE_Z
int z_mode = Z_FULL;
#endif

struct Wall
{
    int edge;
    float width, top[3];
    int visible, glass;
};

static struct Wall walls[MAX_SECTIONS][2];
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int winw = 320;
int winh = 200;
int num_pols;
int BldTextures, NoOfTextures = 206, num_textures[32];
static uint8 atlas[64 * 16384];
static uint8 wrapped_pairs[32 * 16384];
static uint8 *pair_tile[256];
static int reverse_tile[256], glass_count;
enum { GLASS_SURFACE = 768, EXPLICIT_MAP = 1024 };
uint8 shade_palette[4096];
static uint8 pixels[320 * 200];
static float eye[3];
static float axes[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
static float zoom = 200;
int race_scale = 8;
static int playing_intro, focus_section, intro_driver = 6;
static uint8 *large_image;
static DepthSample *large_depth;
extern DepthSample *span_depth;
extern int video_width, video_height;

// Expand the background into the native target before drawing geometry.
extern void expand_layer( unsigned char *dst, const unsigned char *src, int pitch, int keyed, int doubled );

// Switch storage only on mode changes. The original arrays serve 320 and intros.
unsigned char *resize_raster( int width, int height )
{
    free( large_image );
    free( large_depth );
    large_depth = NULL;
    large_image = NULL;
    if ( width )
    {
        large_image = malloc( width * height );
        large_depth = malloc( width * height * sizeof( *large_depth ) );
        if ( !large_image || !large_depth )
        {
            return resize_raster( 0, 0 );
        }
    }
    return large_image;
}

// Match a logical effect pixel to the upper left sample on the active raster.
static inline int effect_offset( int x, int y )
{
    return y * (winh / 200) * winw + (x * winw + 319) / 320;
}

// Paint the footprint of a low-resolution spark, lamp, tire mark or particle.
static void effect_pixel( int x, int y, int color, int z, int write_z )
{
    if ( winw == 320 )
    {
        pixels[y*320+x] = color;
        if ( write_z )
        {
            store_depth( y * 320 + x, z );
        }
        return;
    }
    int start = effect_offset( x, y );
    int width = winw == 640 ? 2 : 3 - (x&1);
    for ( int j = 0; j < winh / 200; ++j )
    {
        for ( int i = 0; i < width; ++i )
        {
            int k = start + j * winw + i;
            large_image[k] = color;
            if ( write_z && z_mode != Z_OFF )
            {
                large_depth[k] = z;
            }
        }
    }
}

// Read the corresponding depth value in either target.
static int effect_visible( int x, int y, int z )
{
    if ( winw == 320 )
    {
        return depth_passes( y * 320 + x, z );
    }
    return z_mode == Z_OFF || z >= large_depth[effect_offset( x, y )];
}

// Keep projection and the UI in logical units while drawing native spans.
static void begin_large_raster( void )
{
    winw = video_width;
    winh = video_height;
    scrptr = large_image;
    scrptr1 = large_image + winw;
#ifndef NO_ZBUFFER
    span_depth = large_depth;
#endif
    if ( z_mode != Z_OFF )
    {
        memset( large_depth, 0, winw * winh * sizeof( *large_depth ) );
    }
    expand_layer( large_image, pixels, 320, 0, half_rows );
}

// Restore the base buffers before the next sky, sprite or intro.
static void end_large_raster( void )
{
    winw = 320;
    winh = 200;
    scrptr = pixels;
    scrptr1 = pixels + 320;
#ifndef NO_ZBUFFER
    span_depth = depth_buffer;
#endif
}

static int first_section;
static struct ViewRange
{
    int length, start, extra;
} view[MAX_SECTIONS];
static int extra_start, extra_count;
static int last_section = 31;
#define SECTION_COUNT track_count

// Resolve a signed section offset across the start line.
static int section_index( int value )
{
    if ( value < 0 )
    {
        value += SECTION_COUNT;
    }
    if ( value >= SECTION_COUNT )
    {
        value -= SECTION_COUNT;
    }
    if ( (unsigned)value < (unsigned)SECTION_COUNT )
    {
        return value;
    }
    int index = value % SECTION_COUNT;
    return index < 0 ? index + SECTION_COUNT : index;
}

// Return the lateral contact distance of the wall on this side of the road.
float wall_limit( float position, int side, int *solid )
{
    int s = (int)( position );
    float t = position - s;
    float limits[2];
    *solid = walls[s][side].visible;
    for ( int j = 0; j < 2; ++j )
    {
        int n = section_index( s + j );
        float width = *solid ? walls[n][side].width : course[n].half_width;
        unsigned surface = side ? lines[n].right : lines[n].left;
        if ( ((surface&SURFACE_FLAG_PIT) || split_road( n )) && !(surface&SURFACE_FLAG_SKIP_RENDER) )
        {
            width = course[n].half_width + lines[n].shoulder[side];
        }
        limits[j] = fmaxf( 0, width - 600 );
    }
    return limits[0] + t * (limits[1]-limits[0]);
}

// Interpolate the banked cross-section at the given signed distance from center.
static void road_point( float *point, int s, float t, float lane )
{
    int next = section_index( s + 1 );
    float u = 0.5f + lane / (2 * course[s].half_width);
    float v = 0.5f + lane / (2 * course[next].half_width);
    for ( int axis = 0; axis < 3; ++axis )
    {
        float a = road[s][1][axis] + u * (road[s][2][axis]-road[s][1][axis]);
        float b = road[next][1][axis] + v * (road[next][2][axis]-road[next][1][axis]);
        point[axis] = a + t * (b-a);
    }
}

#define ROAD_NEAR_DEPTH 80

// Compute camera space depth with pitch and roll.
static inline float view_depth( const float *point )
{
    return (point[0]-eye[0]) * axes[2][0] + (point[1]-eye[1]) * axes[2][1] + (point[2]-eye[2]) * axes[2][2];
}

// Limit offscreen coordinates to the range of the fixed-point edge walker.
static inline int screen_coord( float value )
{
    return value > 100000 ? 100000 : (value < -100000 ? -100000 : (int)( value ));
}

// Apply the 320x200 PC projection with xbase 159 and ybase 115.
static inline tPoint project_depth( const float *point, float depth )
{
    float dx = point[0] - eye[0];
    float dy = point[1] - eye[1];
    float dz = point[2] - eye[2];
    float scale = zoom / (depth > ROAD_NEAR_DEPTH ? depth : ROAD_NEAR_DEPTH);
    tPoint result;
    result.x = screen_coord( 159 + scale * (dx*axes[0][0]+dy*axes[0][1]+dz*axes[0][2]) );
    result.y = 199 - screen_coord( 115 + scale * (dx*axes[1][0]+dy*axes[1][1]+dz*axes[1][2]) );
    return result;
}

// Project a point for callers that do not already know its depth.
static inline tPoint project( const float *point )
{
    return project_depth( point, view_depth( point ) );
}

// Encode clip planes so one common bit rejects a whole polygon.
static inline int outside( tPoint point )
{
    return (point.x<0) | ((point.x>=320)<<1) | ((point.y<0)<<2) | ((point.y>=200)<<3);
}

struct SpriteTile
{
    uint8 *texture;
    int x0, y0, x1, y1;
};

struct PreparedCar
{
    float distance;
    int section, draw_at, model, airborne, near_body;
    const struct SpriteTile *sprite;
    int reduced;
    float near_vertices[88][3];
    float center[3], forward[3];
    int count;
    tPolyParams shadow;
    tPoint lamps[2];
    tPolyParams faces[50];
    float depths[50], face_z[50][4], shadow_z[4];
    unsigned char sorted[50];
};

static struct PreparedCar cars[16];
static int car_count;
static int order[16];
static int textures = 1;
int roof_uv = 1;

static uint8 body_atlas[8][14 * 16384];
static int detail = 15;
static float rival_positions[GRID_SIZE-1];
static float rival_lanes[GRID_SIZE-1];
static int live_grid;

static float player_heading, player_lean;
static int braking;
static float dust_time;
static uint8 cloud_tiles[5][4096];

static int flying[GRID_SIZE];
static float car_heading[GRID_SIZE];
static float lift[GRID_SIZE], air_pitch[GRID_SIZE], air_roll[GRID_SIZE];

struct IntroCar
{
    float center[3], basis[3][3], normal[3];
    int section, model, airborne, wheel;
};

static struct IntroCar recorded[16], cockpit;
int short_view;
int half_rows, start_full, tour_check, bench_music;

// Cache exact sinf/cosf pairs for the 14-bit replay and camera angles.
static inline void rotation_pair( int angle, float *sine, float *cosine )
{
    static float pairs[16384][2];
    int index = abs( angle );
    const float unit = 6.28318530718f / 16384;
    if ( index >= 16384 )
    {
        *sine = sinf( angle * unit );
        *cosine = cosf( angle * unit );
        return;
    }
    float *pair = pairs[index];
    if ( pair[0] == 0 && pair[1] == 0 )
    {
        float radians = index * unit;
        pair[0] = sinf( radians );
        pair[1] = cosf( radians );
    }
    *sine = angle < 0 ? -pair[0] : pair[0];
    *cosine = pair[1];
}

#include "Chase.inc"
#include "Limits.inc"
#include "ObjectStats.inc"

static int wheel_frame[GRID_SIZE];
static uint8 effects[11][4096];
static float condition[GRID_SIZE], velocity[GRID_SIZE];
static int effect_time;
static int damage_active;
static int brake_until[GRID_SIZE];

// Set the source of a trail independently of the display frame rate.
void damage_pose( int driver, float health, float speed, int tick )
{
    if ( tick < effect_time )
    {
        memset( brake_until, 0, sizeof( brake_until ) );
        memset( velocity, 0, sizeof( velocity ) );
    }
    if ( driver && speed > 300 && velocity[driver] * 36 > speed + 35 )
    {
        brake_until[driver] = tick + 5;
    }
    condition[driver] = health;
    velocity[driver] = fabsf( speed ) / 36;
    effect_time = tick;
    damage_active = 1;
}

// Draw one indexed particle with transparent cutouts and the scene depth test.
static void draw_particle( const float *point, int tile, float radius )
{
    float z = view_depth( point );
    if ( z < ROAD_NEAR_DEPTH )
    {
        return;
    }
    int size = (int)( zoom * radius / z );
    if ( size < 1 || size >= 100 )
    {
        return;
    }
    tPoint mid = project_depth( point, z );
    int x0 = mid.x - size, y0 = mid.y - size;
    int x1 = mid.x + size, y1 = mid.y + size;
    int q = ordered_depth( depth_key( z ) );
    int step = (32<<16) / size;
    for ( int y = y0 < 0 ? 0 : y0; y < 200 && y < y1; ++y )
    {
        if ( half_rows && (y&1) )
        {
            continue;
        }
        const uint8 *row = effects[tile-13] + (((y-y0)*step)>>16)*64;
        for ( int x = x0 < 0 ? 0 : x0; x < 320 && x < x1; ++x )
        {
            int offset = y * 320 + x;
            uint8 color = row[((x-x0)*step)>>16];
#ifdef MAKE_VISIBILITY
            if ( color && q < depth_buffer[offset] )
            {
                depth_conflict( offset );
            }
#endif
            if ( color && effect_visible( x, y, q ) )
            {
#ifdef MAKE_VISIBILITY
                touched_cars |= active_car;
#endif
                effect_pixel( x, y, color, q, 1 );
            }
        }
    }
}

// Approximate ROLLER spray using deterministic ages, so seeking preserves the image.
static void damage_trail( int driver )
{
    const struct PreparedCar *car = cars + driver;
    if ( !damage_active || condition[driver] >= 32 || !car->count || car->distance > 48000 )
    {
        return;
    }
    int count = condition[driver] < 12 ? 12 : 7;
    if ( !playing_intro && car->distance > 24000 )
    {
        count = (count+1) / 2;
    }
    for ( int i = 0; i < count; ++i )
    {
        int age = (effect_time+driver*3+i*5) % 24;
        int seed = (effect_time-age+driver*7+i*19) & 31;
        float back = 480 + age * velocity[driver] * 0.60f;
        float lateral = (seed-16) * (18+age);
        float point[3];
        for ( int k = 0; k < 3; ++k )
        {
            point[k] = car->center[k] - car->forward[k] * back + axes[0][k] * lateral;
        }
        point[1] += 170 + age * (16+(seed&15));
        int flame = condition[driver] <= 0 && age < 7;
        draw_particle( point, flame ? 13 + age : 22 - age / 14, 95 + age * 17 );
    }
}

// Move between the two wheel phases below each original speed threshold.
void wheel_pose( int driver, float distance, float speed )
{
    int phase = speed >= 3600 ? 2 : 0;
    int turns = (int)( fabsf( distance ) / (phase ? 300 : 50) );
    wheel_frame[driver] = speed >= 10800 ? 4 : phase + (turns&1);
}

// Set the source tile orientation for model faces and cached sprites.
static inline void reflect_uv( int flags );

extern int gpu_active;
#include "Vehicles.inc"

static uint8 building_atlas[12 * 16384];

struct StructureFace
{
    int surface;
    float corners[4][3];
    int flags;
};

static int structure_start[MAX_SECTIONS + 1];
static struct StructureFace structures[MAX_SECTIONS * 20];

#include "Visibility.inc"

static int light_terrain;

// Preserve explicit vehicle and billboard maps when changing a track material.
static int mapped_surface( int surface, int group )
{
    if ( surface >= EXPLICIT_MAP )
    {
        return 1;
    }
    if ( surface >= 512 )
    {
        return 0;
    }
    if ( group == MIP_ROAD )
    {
        return textures;
    }
    if ( group == MIP_WALLS )
    {
        return !limits.flat_walls;
    }
    return !limits.flat_land;
}

// Select a textured or flat surface for track geometry.
static void track_face( tPolyParams *face, const float *z, int group )
{
    // A collapsed triangle or quad cannot cover a span. Skip depth and UV setup.
    const tPoint *v = face->vertices;
    if ( (v[0].y == v[1].y && v[0].y == v[2].y && (face->uiNumVerts == 3 || v[0].y == v[3].y)) ||
         (v[0].x == v[1].x && v[0].x == v[2].x && (face->uiNumVerts == 3 || v[0].x == v[3].x)) )
    {
        return;
    }
    int id = face->iSurfaceType;
    unsigned long raster = begin_stage( );
    if ( mapped_surface( id, group ) )
    {
        int previous = perspective_uv;
        if ( limits.affine )
        {
            perspective_uv = 0;
        }
        else if ( !previous )
        {
            float near_z = z[0], far_z = z[0];
            for ( int i = 1; i < face->uiNumVerts; ++i )
            {
                if ( z[i] < near_z )
                {
                    near_z = z[i];
                }
                if ( z[i] > far_z )
                {
                    far_z = z[i];
                }
            }
            perspective_uv = near_z < 12000 && far_z > near_z * 1.12f ? 2 : 0;
            // Keep the full correction near the camera and on steep depth gradients.
            if ( light_terrain && perspective_uv && near_z >= 6000 && far_z < near_z * 1.5f )
            {
                perspective_uv = near_z >= 8000 ? 0 : 1;
            }
        }
        else if ( previous < 0 )
        {
            perspective_uv = 0;
        }
        int map = id >= EXPLICIT_MAP ? id - EXPLICIT_MAP : (id >= 256 ? 17*257+(id&255) : id);
        uint8 *texture = map < 256 && tile_mask == 0x3f7f ? pair_tile[map] : mapsel[map];
        mapped_face( face, z, texture, map, group );
        perspective_uv = previous;
        ++perf.textured;
        end_stage( TEX, raster );
    }
    else
    {
        depth_face( face, z, NULL, id == GLASS_SURFACE ? -1 : id & 255 );
        ++perf.flat;
        end_stage( FLAT, raster );
    }
}

extern int sending;

// Queue the unprojected vertices while the authored UV orientation is active.
extern void submit_world( const float *points[4], int key, unsigned char *tex, int color );

// Keep material selection on the CPU and let MiniGL clip near-plane crossings.
static void queue_world( const float *points[4], int surface, int group )
{
    float far = 0;
    for ( int i = 0; i < 4; ++i )
    {
        float z = view_depth( points[i] );
        if ( z > far )
        {
            far = z;
        }
    }
    if ( far < ROAD_NEAR_DEPTH )
    {
        return;
    }
    uint8 *tex = NULL;
    int color = surface == GLASS_SURFACE ? -1 : surface & 255;
    if ( mapped_surface( surface, group ) )
    {
        int map = surface >= EXPLICIT_MAP ? surface - EXPLICIT_MAP : (surface >= 256 ? 17*257+(surface&255) : surface);
        tex = map < 256 && tile_mask == 0x3f7f ? pair_tile[map] : mapsel[map];
        color = 0;
    }
    submit_world( points, depth_key( far ), tex, color );
}

// Clip a convex quad to the near plane before passing it to the rasterizer.
static void draw_quad( const float *points[4], int surface, int group )
{
    tPolyParams face;
    if ( sending )
    {
        queue_world( points, surface, group );
        return;
    }
    face.iSurfaceType = surface;
    face.uiNumVerts = 4;
    float depth[4];
    int inside = 0;
    for ( int i = 0; i < 4; ++i )
    {
        depth[i] = view_depth( points[i] );
        inside += depth[i] >= ROAD_NEAR_DEPTH;
    }
    if ( inside == 4 )
    {
        int reject = 15;
        for ( int i = 0; i < 4; ++i )
        {
            face.vertices[i] = project_depth( points[i], depth[i] );
            reject &= outside( face.vertices[i] );
        }
        if ( !reject )
        {
            track_face( &face, depth, group );
        }
        return;
    }
    if ( inside == 0 )
    {
        return;
    }
    fixed16_16 uv[8][2];
    fixed16_16 original[2][4];
    memcpy( original[0], startsx, sizeof( startsx ) );
    memcpy( original[1], startsy, sizeof( startsy ) );
    tPoint clipped[8];
    float clipped_z[8];
    int count = 0;
    for ( int i = 0; i < 4; ++i )
    {
        int prev = (i+3) % 4;
        if ( (depth[i]>=ROAD_NEAR_DEPTH) != (depth[prev]>=ROAD_NEAR_DEPTH) )
        {
            float t = (ROAD_NEAR_DEPTH-depth[prev]) / (depth[i]-depth[prev]);
            float point[3];
            for ( int axis = 0; axis < 3; ++axis )
            {
                point[axis] = points[prev][axis] + t * (points[i][axis]-points[prev][axis]);
            }
            for ( int axis = 0; axis < 2; ++axis )
            {
                uv[count][axis] = original[axis][prev] + t * (original[axis][i]-original[axis][prev]);
            }
            clipped_z[count] = ROAD_NEAR_DEPTH;
            clipped[count++] = project_depth( point, ROAD_NEAR_DEPTH );
        }
        if ( depth[i] >= ROAD_NEAR_DEPTH )
        {
            uv[count][0] = original[0][i];
            uv[count][1] = original[1][i];
            clipped_z[count] = depth[i];
            clipped[count++] = project_depth( points[i], depth[i] );
        }
    }
    face.uiNumVerts = 3;
    face.iSurfaceType = surface;
    for ( int i = 1; i + 1 < count; ++i )
    {
        face.vertices[0] = clipped[0];
        face.vertices[1] = clipped[i];
        face.vertices[2] = clipped[i+1];
        if ( mapped_surface( surface, group ) )
        {
            int indices[] = { 0, i, i + 1 };
            for ( int j = 0; j < 3; ++j )
            {
                startsx[j] = uv[indices[j]][0];
                startsy[j] = uv[indices[j]][1];
            }
        }
        float z[] = { clipped_z[0], clipped_z[i], clipped_z[i+1] };
        track_face( &face, z, group );
    }
    memcpy( startsx, original[0], sizeof( startsx ) );
    memcpy( startsy, original[1], sizeof( startsy ) );
}

struct Scenery
{
    int ground, tile, kind, flags;
    float center[3], u[3], v[3];
};

static struct Scenery scenery[MAX_SECTIONS];

struct Cloud
{
    int surface;
    float corners[4][3];
};


static struct Cloud sky[40];

// Distribute the cloud tiles across the sky.
static void make_sky( void )
{
    for ( int i = 0; i < 40; ++i )
    {
        float a = i * 2.39996323f;
        float radius = 2200000 + (i*7919%8000) * 950;
        sky[i].surface = 1288 + i % 5;
        for ( int j = 0; j < 4; ++j )
        {
            float u = j == 0 || j == 3 ? 1500000 : -1500000;
            float v = radius + (j < 2 ? -1500000 : 1500000);
            sky[i].corners[j][0] = u * cosf( a ) + v * sinf( a );
            sky[i].corners[j][1] = 5400000 - v * 0.39f;
            sky[i].corners[j][2] = v * cosf( a ) - u * sinf( a );
        }
    }
}

// Read sprite banks before initializing the renderer.
extern int load_interface( void );

static uint8 cloud_atlas[2 * 16384];

// Project the reference cloud quads with the same camera as the road.
static void draw_clouds( void )
{
    for ( unsigned i = 0; i < sizeof( sky ) / sizeof( sky[0] ); ++i )
    {
        tPolyParams face;
        face.uiNumVerts = 4;
        face.iSurfaceType = (sky[i].surface & ~255) | ((sky[i].surface & 255)-8);
        int v = 0;
        for ( ; v < 4; ++v )
        {
            float depth = view_depth( sky[i].corners[v] );
            if ( depth < 100000 )
            {
                break;
            }
            face.vertices[v] = project_depth( sky[i].corners[v], depth );
        }
        if ( v == 4 )
        {
            unsigned long raster = begin_stage( );
            OBJECT_STATS( CLOUD_OBJ, i, 0 );
            POLYTEX( cloud_atlas, pixels, &face, 18, 0 );
            ++perf.textured;
            end_stage( TEX, raster );
        }
    }
}

// Reflect the shared texture coordinates and undo the reflection after drawing.
static inline void reflect_uv( int flags )
{
    if ( flags & 4 )
    {
        tile_mask ^= 0x40;
        int maximum = tile_mask == 0x3f7f ? 0x7ff000 : 0x3ff000;
        int reversed = tile_mask == 0x3f7f && (flags&1);
        startsx[0] = startsx[3] = reversed ? 0 : maximum;
        startsx[1] = startsx[2] = reversed ? maximum : 0;
        flags &= 2;
    }
    for ( int i = 0; i < 4; ++i )
    {
        if ( flags & 1 )
        {
            startsx[i] = 0x3ff000 - startsx[i];
        }
        if ( flags & 2 )
        {
            startsy[i] = 0x3ff000 - startsy[i];
        }
    }
}

// Test the face in world space before clipping can alter its winding.
static int back_facing( const float *points[4] )
{
    float a[3], b[3], v[3];
    for ( int k = 0; k < 3; ++k )
    {
        a[k] = points[1][k] - points[0][k];
        b[k] = points[3][k] - points[0][k];
        v[k] = points[0][k] - eye[k];
    }
    float facing = (a[1]*b[2]-a[2]*b[1]) * v[0] + (a[2]*b[0]-a[0]*b[2]) * v[1] +
                   (a[0]*b[1]-a[1]*b[0]) * v[2];
    return facing < 0;
}

// Apply the authored UV reflections around the near clipping path.
static void draw_track_quad( const float *points[4], int material_id, int flags, int group )
{
    int previous_side = double_sided;
    if ( z_mode == Z_OFF )
    {
        double_sided |= flags & 8;
    }
    if ( (flags&8) && back_facing( points ) )
    {
        int back = reverse_tile[material_id];
        material_id = back & 255;
        flags = !!(back&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(back&SURFACE_FLAG_FLIP_VERT);
        if ( !(back&SURFACE_FLAG_APPLY_TEXTURE) || material_id >= NoOfTextures )
        {
            material_id += 512;
        }
    }
    if ( flags )
    {
        reflect_uv( flags );
    }
    draw_quad( points, material_id, group );
    if ( z_mode == Z_OFF )
    {
        double_sided = previous_side;
    }
    if ( flags )
    {
        reflect_uv( flags );
    }
}

// Clip each nearby panel with its own texture and reflected coordinates.
static void draw_close_model( int driver, int id, const float world[][3] )
{
    const tCarDesign *model = &CarDesigns[id];
    for ( int i = 0; i < model->byNumPols; ++i )
    {
        const tPolygon *polygon = &model->pPols[i];
        if ( polygon->uiTex & SURFACE_FLAG_SKIP_RENDER )
        {
            continue;
        }
        unsigned surface = car_surface( model, driver, polygon->uiTex );
        int tile = surface & 255;
        int textured = (detail&2) && (surface&256) && tile < 54;
        int material_id = textured ? EXPLICIT_MAP + 257 * (1+id) + tile : 512 + tile;
        int flags = !!(surface&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(surface&SURFACE_FLAG_FLIP_VERT);
        const float *points[4];
        for ( int j = 0; j < 4; ++j )
        {
            points[j] = world[polygon->verts[j]];
        }
        draw_track_quad( points, material_id, flags, MIP_CARS );
        ++perf.commands;
    }
}

// Rotate the plan around the vertical axis while retaining its TRK tilt.
static void draw_billboard( int s, const float *right, const float *forward )
{
    const struct Scenery *item = &scenery[s];
    if ( item->tile < 0 || view_depth( item->center ) < -3000 )
    {
        return;
    }
    float vertices[4][3];
    const float *points[4];
    for ( int j = 0; j < 4; ++j )
    {
        float side = j == 0 || j == 3 ? 1 : -1;
        float height = j < 2 ? 1 : 0;
        float a = item->u[0] * side + item->v[0] * height;
        float b = item->u[1] * side + item->v[1] * height;
        vertices[j][0] = item->center[0] + a * right[0] + b * forward[0];
        vertices[j][1] = item->center[1] + item->u[2] * side + item->v[2] * height;
        vertices[j][2] = item->center[2] + a * right[2] + b * forward[2];
        points[j] = vertices[j];
    }
    OBJECT_STATS( SIGN_OBJ, s, view_depth( item->center ) );
    draw_track_quad( points, EXPLICIT_MAP + 17 * 257 + item->tile, item->flags, MIP_BG );
}

struct Projection
{
    const float *world;
    tPoint xy;
    float depth;
    int mask;
};

struct Strip
{
    int next;
    struct Projection edge[2][6];
    int row;
};

// Project each edge only once for adjacent sections of the same mesh.
static void project_edge( struct Projection *edge, const float points[][3], int count )
{
    for ( int i = 0; i < count; ++i )
    {
        edge[i].world = points[i];
        if ( sending )
        {
            edge[i].mask = 0;
            continue;
        }
        edge[i].depth = view_depth( points[i] );
        if ( edge[i].depth < ROAD_NEAR_DEPTH )
        {
            edge[i].mask = 16;
            continue;
        }
        edge[i].xy = project_depth( points[i], edge[i].depth );
        edge[i].mask = outside( edge[i].xy );
    }
}

// Restart edge reuse at a discontinuity, including the extra ranges in TRK.
static void prepare_strip( struct Strip *strip, int s, int next, int ground )
{
    int count = ground ? 6 : 4;
    // When walking towards the horizon the previous far edge becomes the near edge.
    if ( strip->next >= 0 && section_index( strip->next + 1 ) == s )
    {
        project_edge( strip->edge[strip->row], ground ? terrain[next] : road[next], count );
        strip->row ^= 1;
        strip->next = s;
        return;
    }
    if ( strip->next != next )
    {
        project_edge( strip->edge[strip->row], ground ? terrain[next] : road[next], count );
    }
    strip->row ^= 1;
    project_edge( strip->edge[strip->row], ground ? terrain[s] : road[s], count );
    strip->next = s;
}

// Retain the original vertex order and fall back to clipping near the camera.
static void draw_strip( const struct Strip *strip, int k, int id, int flags, int cross, int group )
{
    const struct Projection *a = strip->edge[strip->row] + k;
    const struct Projection *b = strip->edge[strip->row^1] + k;
    int masks = a[0].mask | a[1].mask | b[0].mask | b[1].mask;
    if ( masks && (a[0].mask & a[1].mask & b[0].mask & b[1].mask) )
    {
        return;
    }
    if ( sending || (flags&8) || (masks&16) )
    {
        const float *points[] = { b[1].world, b[0].world, a[0].world, a[1].world };
        if ( !cross )
        {
            points[0] = b[0].world;
            points[1] = a[0].world;
            points[2] = a[1].world;
            points[3] = b[1].world;
        }
        draw_track_quad( points, id, flags, group );
        return;
    }
    tPolyParams face;
    face.uiNumVerts = 4;
    face.iSurfaceType = id;
    face.vertices[cross] = b[0].xy;
    face.vertices[cross+1] = a[0].xy;
    face.vertices[cross+2] = a[1].xy;
    face.vertices[cross ? 0 : 3] = b[1].xy;
    if ( flags )
    {
        reflect_uv( flags );
    }
    float depth[4];
    depth[cross] = b[0].depth;
    depth[cross+1] = a[0].depth;
    depth[cross+2] = a[1].depth;
    depth[cross ? 0 : 3] = b[1].depth;
    track_face( &face, depth, group );
    if ( flags )
    {
        reflect_uv( flags );
    }
}


// Enable the bridge for race frames only.
extern int sending;

// Read the indexed GPU output.
void receive_frame( unsigned char *image );

#include "Road.inc"

// Start the SDL display and read controls in the platform-specific module.
int drive_display( int replay, int preset, int audio );

// Clip the body around the rear-facing camera.
static void draw_camera_car( int driver, const struct IntroCar *pose );

// Update the interactive scene from steering, throttle and detail settings.
const unsigned char *drive_frame( float position, float lane, float motion, int mask, int textured )
{
    unsigned long cam = begin_stage( );
    textures = textured;
    playing_intro = 0;
    visibility = NULL;
    bounds = full_rows;
    focus_section = (int)( position );
    follow( position, lane );
    if ( !gpu_active && race_scale != 8 )
    {
        zoom *= race_scale * 0.125f;
    }
    end_stage( CAMERA, cam );
    unsigned long prep = begin_stage( );
    if ( gpu_active )
    {
        prepare_camera( );
        batch_count = 0;
        memset( in_batch, 0, sizeof( in_batch ) );
    }
    prepare_grid( numcars - 1, position, lane, motion );
    end_stage( PREP, prep );
    unsigned long scene = begin_stage( );
    sending = gpu_active;
    draw( mask );
    if ( close_view == 3 && (detail&1) )
    {
        unsigned long body = begin_stage( );
        OBJECT_STATS( CAR_OBJ, 0, 0 );
        draw_camera_car( 0, &cockpit );
        end_stage( CARS, body );
    }
    if ( sending )
    {
        receive_frame( pixels );
    }
    if ( winw > 320 )
    {
        end_large_raster( );
    }
    end_stage( SCENE, scene );
    return pixels;
}

// Save an indexed frame for visual verification with the original palette.
static int capture( int frame )
{
    char name[32];
    sprintf( name, playing_intro ? "intro6-%04d.pgm" : "race-%02d.pgm", frame );
    FILE *image = fopen( name, "wb" );
    if ( !image )
    {
        return 0;
    }
    fprintf( image, "P5\n320 200\n255\n" );
    size_t written = fwrite( pixels, 1, sizeof( pixels ), image );
    return fclose( image ) == 0 && written == sizeof( pixels );
}

// Benchmark mesh preparation separately from drawing a prepared grid.
static int benchmark( void )
{
    int counts[] = { 0, 1, 4, 8 };
    puts( "round,rivals,walls,textures,prep_ticks,prep_frames,draw_ticks,draw_frames,hz" );
    for ( int round = 0; round < 4; ++round )
    {
        for ( int test = 0; test < 16; ++test )
        {
            int id = (test+round*5) % 16;
            int rivals = counts[id%4];
            int mask = id & 4 ? 3 : 0;
            textures = (id & 8) != 0;
            clock_t start = clock( );
            for ( int i = 0; i < 20; ++i )
            {
                prepare_grid( rivals, 0.6f, -300.0f, 0.2f );
            }
            clock_t ready = clock( );
            for ( int i = 0; i < 6; ++i )
            {
                draw( mask );
            }
            clock_t end = clock( );
            printf( "%d,%d,%d,%d,%ld,20,%ld,6,%ld\n", round, rivals, mask, textures, (long)(ready-start), (long)(end-ready), (long)CLOCKS_PER_SEC );
        }
    }
    for ( int i = 0; i < 32; ++i )
    {
        drive_frame( 0.25f + 0.11f * i, -1000.0f + 60.0f * i, i * 0.085f, 3, 1 );
        if ( !capture( i ) )
        {
            return 20;
        }
    }
    return 0;
}

#include "Load.inc"
#include "Outline.inc"
#ifndef NO_ZBUFFER
#include "DepthTest.inc"
#endif
#include "Intro.inc"
#include "BodyViews.inc"

#include "RampTests.inc"
#include "Main.inc"
