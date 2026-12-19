#ifndef TRACK_PROFILE_H
#define TRACK_PROFILE_H

enum Metric
{
    INPUT, PHYSICS, AI, COLLISION, ENGINE, CAMERA, PREP, COMMANDS, SORT, SCENE,
    SKY, ROAD, TERRAIN, PROPS, CARS, WALLS, TEX, FLAT, COPY, HUD, PRESENT, OVERLAY, METRICS
};

struct FrameStats
{
    unsigned long ticks[METRICS];
    unsigned long textured, flat, commands, steps, sprite_calls;
};

extern struct FrameStats perf;
extern int measuring;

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
