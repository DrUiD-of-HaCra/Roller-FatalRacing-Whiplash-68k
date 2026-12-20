#ifndef TRACK5_DEPTH_H
#define TRACK5_DEPTH_H

#include "ZBuffer.h"

#ifdef MAKE_VISIBILITY
extern int object_id, owners[320 * 200];
extern unsigned active_car, touched_cars;

// Record both sides of a depth comparison which blocked a sample.
void depth_conflict( int pixel );
#endif

#ifdef SPAN_STATS
enum SpanGroup { SKY_SPANS, TERRAIN_SPANS, ROAD_SPANS, PROP_SPANS, WALL_SPANS, CAR_SPANS, SPAN_GROUPS };
enum ObjectKind { CLOUD_OBJ, LAND_OBJ, ROAD_OBJ, BUILDING_OBJ, SIGN_OBJ, WALL_OBJ, CAR_OBJ, SHADOW_OBJ, OBJECT_KINDS };

struct SpanStats
{
    unsigned samples, rejected, transparent, written, repeated, perspective;
    unsigned lengths[8];
    unsigned tested, z_written, polygons, covered, final, copied, early;
    int x0, x1, y0, y1, distance;
};

extern struct SpanStats span_stats[SPAN_GROUPS];
extern unsigned short span_written[320 * 200], span_owner[320 * 200];
extern int span_group, current_id;
extern struct SpanStats *current_stats;

// Select a section, a model or a shadow as the owner of the next spans.
void select_object( int kind, int id, int distance );

// Assign a separate statistics slot to each polygon in a face capture.
void select_polygon( int negative );

#define SPAN_GROUP( group ) (span_group = group)
#define OBJECT_STATS( kind, id, distance ) select_object( kind, id, distance )
#else
#define SPAN_GROUP( group ) ((void)0)
#define OBJECT_STATS( kind, id, distance ) ((void)0)
#endif

struct Rows
{
    unsigned char first, stop, test, limit;
};

extern struct Rows bounds;
extern int depth_priority, half_rows;
extern int perspective_uv, early_span;
extern unsigned tile_mask;

#ifndef NO_ZBUFFER
enum { PAIR_EQUAL = 1, PAIR_MIXED };
struct LandLine
{
    int start, stop;
};
extern struct LandLine land_lines[100];
extern int land_pairs, land_columns;
#endif

#ifdef DEPTH16
typedef unsigned short DepthSample;
#else
typedef int DepthSample;
#endif

// Match stored precision for effects that compare unprioritized depths.
static inline int sample_depth( int q )
{
#ifdef DEPTH16
    return (unsigned)( q ) >> 14;
#else
    return q;
#endif
}

// Only the full 32-bit sample has room for a section tie-breaker.
static inline int ordered_depth( int q )
{
#ifdef DEPTH16
    return sample_depth( q );
#else
    return (q&~511) | depth_priority;
#endif
}

extern int double_sided;
#ifndef NO_ZBUFFER
extern DepthSample depth_buffer[320 * 200];
#endif

// Match the polygon visibility mode for particles, lamps and tire marks.
static inline int depth_passes( int pixel, int key )
{
#ifdef NO_ZBUFFER
    return 1;
#else
    return z_mode == Z_OFF || key >= depth_buffer[pixel];
#endif
}

// Only the depth-tested renderer records occlusion from effects.
static inline void store_depth( int pixel, int key )
{
#ifndef NO_ZBUFFER
    if ( z_mode != Z_OFF )
    {
        depth_buffer[pixel] = key;
    }
#endif
}

// Encode reciprocal camera distance for interpolation across a projected polygon.
static inline int depth_key( float z )
{
    return (int)( 80000000000.0f / (z > 80 ? z : 80) );
}

// Read a palette-filtered bank for the current track or car models.
void load_mips( int bank, const char *name, int count );

// Draw a texture with a known map selector and optional mip levels.
void mapped_face( tPolyParams *face, const float *z, uint8 *tile, int map, int group );

// Draw one flat or textured face with a camera distance for each screen vertex.
void depth_face( tPolyParams *face, const float *z, uint8 *tile, int color );

#endif
