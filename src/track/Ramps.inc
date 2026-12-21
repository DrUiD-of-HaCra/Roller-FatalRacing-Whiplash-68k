// Adapt ROLLER moving.c to the port's X/Y-up/Z frame and fixed lap distances.
enum { STUNTS = 50, MAX_WING = 8 };
struct RampSpec
{
    int center, width, ticks, initial, group, angle, raised, flat, scale, flags;
};
struct RampState
{
    struct RampSpec spec;
    int tick, direction, wait;
    float x, z;
    float rest[MAX_WING * 2][6][3];
};
static struct RampSpec pending[STUNTS];
static struct RampState ramps[STUNTS];
static int pending_count, ramp_count, ramp_clock;

// Parse ten TRK integers into a temporary list before committing a circuit.
static int parse_ramp( char *line, int count )
{
    int ok = 1;
    int center = (int)field( &line, &ok );
    if ( center < 0 )
    {
        return 0;
    }
    int v[9];
    for ( int i = 0; i < 9; ++i )
    {
        v[i] = (int)field( &line, &ok );
    }
    if ( !ok || pending_count >= STUNTS || v[0] < 1 || v[0] > MAX_WING ||
         center < v[0] || center >= count-v[0]-1 || v[1] < 1 || v[1] > 4096 ||
         v[2] < 0 || v[2] >= v[1] || v[4] < -4096 || v[4] > 4096 ||
         v[5] < 0 || v[6] < 0 || v[7] < 0 || v[7] > 4096 )
    {
        return -1;
    }
    pending[pending_count++] = (struct RampSpec){ center, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8] };
    return 1;
}

// Resolve the six authored points from left wall to right wall.
static float *ramp_vertex( int section, int point )
{
    if ( point == 0 || point == 5 )
    {
        return walls[section][point == 5].top;
    }
    return road[section][point-1];
}

// Use the midpoint of the two driving edges as the hinge.
static float hinge( int section, int axis )
{
    return (road[section][1][axis] + road[section][2][axis]) * 0.5f;
}

// Rebuild every moving vertex from its rest pose to prevent cumulative drift.
static void pose_ramp( struct RampState *r )
{
    const struct RampSpec *a = &r->spec;
    int first = a->center - a->width;
    int last = a->center + a->width + 1;
    float angle = r->tick * a->angle * (6.28318530718f / 16384);
    float sn = sinf( angle );
    float cs = cosf( angle );
    float scale = 1 + r->tick * (a->scale / 1024.0f - 1) / a->ticks;
    for ( int i = first + 1; i < last; ++i )
    {
        int pivot = i <= a->center ? first : last;
        float px = hinge( pivot, 0 );
        float py = hinge( pivot, 1 );
        float pz = hinge( pivot, 2 );
        float tilt = i <= a->center ? sn : -sn;
        for ( int j = 0; j < 6; ++j )
        {
            if ( !(a->flags & (1<<j)) )
            {
                continue;
            }
            const float *base = r->rest[i-first-1][j];
            float *v = ramp_vertex( i, j );
            float along = (base[0]-px) * r->x + (base[2]-pz) * r->z;
            float up = base[1] - py;
            float delta = along * (scale*cs-1) - up * tilt;
            v[0] = base[0] + r->x * delta;
            v[1] = py + along * scale * tilt + up * cs;
            v[2] = base[2] + r->z * delta;
        }
    }
    for ( int i = first; i < last; ++i )
    {
        float rise = hinge( i+1, 1 ) - hinge( i, 1 );
        float dx = hinge( i+1, 0 ) - hinge( i, 0 );
        float dz = hinge( i+1, 2 ) - hinge( i, 2 );
        float run = sqrtf( dx*dx + dz*dz );
        float length = fmaxf( 1, sqrtf( rise*rise + run*run ) );
        flight_path[i].moving = 1;
        flight_path[i].height = hinge( i, 1 ) + 2600;
        flight_path[i].pitch = atan2f( rise, run );
        flight_path[i].run = run;
        course[i].gravity = -3 * rise / length;
        lines[i].center[0] = hinge( i, 0 ) + dx * 0.5f;
        lines[i].center[1] = hinge( i, 2 ) + dz * 0.5f;
        lines[i].center[2] = flight_path[i].height + rise * 0.5f;
        lines[i].forward[0] = dx / length;
        lines[i].forward[1] = dz / length;
        lines[i].forward[2] = rise / length;
    }
}

// Restore the same 36 Hz phase for each new race and input replay.
void reset_ramps( void )
{
    ramp_clock = 0;
    for ( int i = 0; i < ramp_count; ++i )
    {
        struct RampState *r = ramps + i;
        r->tick = r->spec.initial;
        r->direction = r->spec.group;
        r->wait = 0;
        pose_ramp( r );
    }
}

// Save the undeformed surfaces before the first simulation tick.
static void bind_ramps( void )
{
    for ( int i = 0; i < track_count; ++i )
    {
        flight_path[i].moving = 0;
    }
    ramp_count = pending_count;
    for ( int i = 0; i < ramp_count; ++i )
    {
        struct RampState *r = ramps + i;
        r->spec = pending[i];
        int first = r->spec.center - r->spec.width;
        int last = r->spec.center + r->spec.width + 1;
        float dx = hinge( last, 0 ) - hinge( first, 0 );
        float dz = hinge( last, 2 ) - hinge( first, 2 );
        float norm = fmaxf( 1, sqrtf( dx*dx + dz*dz ) );
        r->x = dx / norm;
        r->z = dz / norm;
        for ( int k = first + 1; k < last; ++k )
        {
            for ( int j = 0; j < 6; ++j )
            {
                memcpy( r->rest[k-first-1][j], ramp_vertex( k, j ), 3 * sizeof( float ) );
            }
        }
    }
    reset_ramps( );
}

// Follow the raised and flat hold times from ROLLER advancerampstate.
void advance_ramps( int milliseconds )
{
    if ( !ramp_count )
    {
        return;
    }
    ramp_clock += 36 * milliseconds;
    while ( ramp_clock >= 1000 )
    {
        ramp_clock -= 1000;
        for ( int i = 0; i < ramp_count; ++i )
        {
            struct RampState *r = ramps + i;
            if ( r->wait )
            {
                --r->wait;
            }
            else if ( r->direction == 1 && r->tick == r->spec.ticks-1 )
            {
                r->direction = -1;
                r->wait = r->spec.raised;
            }
            else if ( r->direction != 1 && !r->tick )
            {
                r->direction = 1;
                r->wait = r->spec.flat;
            }
            else
            {
                r->tick += r->direction == 1 ? 1 : -1;
                pose_ramp( r );
            }
        }
    }
}
