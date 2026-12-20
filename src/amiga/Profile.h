#ifndef TRACK_PROFILE_H
#define TRACK_PROFILE_H

enum Metric
{
    INPUT, PHYSICS, AI, COLLISION, ENGINE, CAMERA, PREP, COMMANDS, SORT, SCENE,
    SKY, ROAD, TERRAIN, PROPS, CARS, WALLS, TEX, FLAT, COPY, HUD, PRESENT, OVERLAY, METRICS
};

enum MipGroup { MIP_BG, MIP_WALLS, MIP_ROAD, MIP_CARS, MIP_GROUPS };

struct FrameStats
{
    unsigned long ticks[METRICS];
    unsigned long textured, flat, commands, steps, sprite_calls;
    unsigned long mip_faces[8];
    unsigned mip_seen[MIP_GROUPS];
};

extern struct FrameStats perf;
extern int measuring;
extern int mip_limit, mip_width[MIP_GROUPS];

// Return zero for separate caps or the width shared by all material groups.
int common_mip_width( void );

// Move one texture group to the next smaller or larger cap.
const char *cycle_mip_width( int group, int larger );

// Check whether all three 3D texture banks have a valid pyramid.
int mips_ready( void );

// Return the low 32 bits of the Amiga EClock counter.
unsigned long profile_time( void );

// Avoid clock calls when logging and the profiler are both off.
static inline unsigned long begin_stage( void )
{
    return measuring ? profile_time( ) : 0;
}

// Accumulate all calls in this frame, including timer rollover.
static inline void end_stage( int metric, unsigned long start )
{
    if ( measuring )
    {
        perf.ticks[metric] += profile_time( ) - start;
    }
}

#endif
