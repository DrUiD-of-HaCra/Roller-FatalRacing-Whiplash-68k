#ifndef TRACK5_DEPTH_H
#define TRACK5_DEPTH_H

#ifdef MAKE_VISIBILITY
extern int object_id, owners[320 * 200];
extern unsigned active_car, touched_cars;

// Record both sides of a depth comparison which blocked a sample.
void depth_conflict( int pixel );
#endif

struct Rows
{
    unsigned char first, stop, test, limit;
};

extern struct Rows bounds;
extern int depth_priority, half_rows;
extern int perspective_uv;
extern unsigned tile_mask;

// Use the section's draw priority only within one quantized depth interval.
static inline int ordered_depth( int q )
{
    return (q&~511) | depth_priority;
}

extern int depth_buffer[320 * 200];

// Encode reciprocal camera distance for interpolation across a projected polygon.
static inline int depth_key( float z )
{
    return (int)( 80000000000.0f / (z > 80 ? z : 80) );
}

// Draw one flat or textured face with a camera distance for each screen vertex.
void depth_face( tPolyParams *face, const float *z, uint8 *tile, int color );

#endif
