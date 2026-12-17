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

struct SpanStats
{
    unsigned samples, rejected, transparent, written, repeated, perspective;
    unsigned lengths[8];
};

extern struct SpanStats span_stats[SPAN_GROUPS];
extern unsigned char span_written[320 * 200];
extern int span_group;
#define SPAN_GROUP( group ) (span_group = group)
#else
#define SPAN_GROUP( group ) ((void)0)
#endif

struct Rows
{
    unsigned char first, stop, test, limit;
};

extern struct Rows bounds;
extern int depth_priority, half_rows;
extern int perspective_uv;
extern unsigned tile_mask;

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

// Draw one flat or textured face with a camera distance for each screen vertex.
void depth_face( tPolyParams *face, const float *z, uint8 *tile, int color );

#endif
