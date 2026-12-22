struct HistoryPoint
{
    float p[3], distance;
};

static struct HistoryPoint history[64];
static int head, initialized, close_view;

// Clear the path on restart, track change, recovery or a change of chase distance.
void chase_reset( void )
{
    initialized = 0;
}

// Restore the exact previous camera when the rear-view key is released.
void chase_rear( int active )
{
    static int saved = -1;
    if ( active && saved < 0 )
    {
        saved = close_view;
        close_view = 3;
        chase_reset( );
    }
    else if ( !active && saved >= 0 )
    {
        close_view = saved;
        saved = -1;
        chase_reset( );
    }
}

// Cycle through the two chase distances and both onboard views.
void chase_toggle( void )
{
    close_view = (close_view+1) % 4;
    chase_reset( );
}

// Measure a segment of the camera path in world coordinates.
static float path_distance( const float *a, const float *b )
{
    float x = a[0] - b[0];
    float y = a[1] - b[1];
    float z = a[2] - b[2];
    return sqrtf( x * x + y * y + z * z );
}

// Interpolate the eye along the last 64 positions as in newchaseview.
static void chase_path( const float *anchor, const float *forward, const float *initial, float distance )
{
    if ( !initialized || path_distance( anchor, history[head].p ) > 12000 )
    {
        memset( history, 0, sizeof( history ) );
        head = 1;
        initialized = 1;
        for ( int j = 0; j < 3; ++j )
        {
            history[0].p[j] = initial[j] - 2 * distance * forward[j];
            history[1].p[j] = history[0].p[j];
        }
    }
    int previous = (head+63) & 63;
    float moved = path_distance( anchor, history[previous].p );
    if ( moved >= 3200 )
    {
        moved = path_distance( anchor, history[head].p );
        head = (head+1) & 63;
    }
    memcpy( history[head].p, anchor, sizeof( history[head].p ) );
    history[head].distance = moved;
    for ( int i = 0; i < 62; ++i )
    {
        int now = (head-i+64) & 63;
        int prev = (now+63) & 63;
        float length = history[now].distance;
        if ( length >= distance && length > 0 )
        {
            float t = (length-distance) / length;
            for ( int j = 0; j < 3; ++j )
            {
                eye[j] = history[prev].p[j] + t * (history[now].p[j]-history[prev].p[j]);
            }
            return;
        }
        distance -= length;
    }
    memcpy( eye, history[(head+1)&63].p, sizeof( eye ) );
}

static float pull_height;
static int crash_view;
static float chase_dt = 1.0f / 36;

// Use ROLLER's pull speed of 40 units per simulation tick.
void chase_interval( float seconds, int recovering )
{
    crash_view = recovering;
    chase_dt = seconds;
}

// Aim the camera at a world-space target, keeping the horizon level.
static void aim_camera( const float *target )
{
    float dx = target[0] - eye[0];
    float dy = target[1] - eye[1];
    float dz = target[2] - eye[2];
    const float unit = 6.28318530718f / 16384;
    float sy, cy, sp, cp;
    rotation_pair( (int)( atan2f( dx, dz ) / unit ), &sy, &cy );
    rotation_pair( (int)( atan2f( dy, sqrtf( dx * dx + dz * dz ) ) / unit ), &sp, &cp );
    axes[0][0] = cy;
    axes[0][1] = 0;
    axes[0][2] = -sy;
    axes[1][0] = -sy * sp;
    axes[1][1] = cp;
    axes[1][2] = -cy * sp;
    axes[2][0] = sy * cp;
    axes[2][1] = sp;
    axes[2][2] = cy * cp;
}

// Apply the chase history and the PC camera-space offsets to a vehicle pose.
static void chase_camera( const float *center, const float *forward, const float *up, const float *road_up, int airborne )
{
    float anchor[3], target[3], initial[3];
    // viewdata and update_chase in ROLLER use separate crash and flight heights.
    float wanted = !playing_intro && crash_view ? (close_view ? 350 : -240) :
                   airborne ? 200 : (close_view ? 450 : 640);
    float step = 40 * 36 * chase_dt;
    pull_height = initialized ? pull_height + fmaxf( -step, fminf( step, wanted - pull_height ) ) : wanted;
    float pull = pull_height;
    float look = close_view ? 100 : 160;
    for ( int j = 0; j < 3; ++j )
    {
        initial[j] = center[j] + pull * road_up[j];
        anchor[j] = center[j] + pull * up[j];
        target[j] = center[j] + look * up[j];
    }
    chase_path( anchor, forward, initial, close_view ? 2000 : 4500 );
    aim_camera( target );
    for ( int j = 0; j < 3; ++j )
    {
        eye[j] += 160 * axes[1][j] + 270 * axes[2][j];
    }
    zoom = 200;
}

// Interpolate banking through the short arc, including the inverted section of a roll.
static float road_roll( int s, float fraction )
{
    const float pi = 3.14159265359f;
    float start = flight_path[s].roll;
    float delta = flight_path[section_index( s + 1 )].roll - start;
    if ( delta > pi )
    {
        delta -= 2 * pi;
    }
    else if ( delta < -pi )
    {
        delta += 2 * pi;
    }
    return start + fraction * delta;
}

// Build unit forward, left and up axes in the coordinate system of the original mesh.
static void vehicle_axes( struct IntroCar *pose, float yaw, float pitch, float roll, float heading )
{
    float sy = sinf( yaw ), cy = cosf( yaw );
    float sp = sinf( pitch ), cp = cosf( pitch );
    float sr = sinf( roll ), cr = cosf( roll );
    float ch = cosf( heading ), sh = sinf( heading );
    float forward[] = { sy * cp, sp, cy * cp };
    float right[] = { cy * cr - sy * sp * sr, cp * sr, -sy * cr - cy * sp * sr };
    float up[] = { -cy * sr - sy * sp * cr, cp * cr, sy * sr - cy * sp * cr };
    for ( int k = 0; k < 3; ++k )
    {
        pose->basis[0][k] = forward[k] * ch + right[k] * sh;
        pose->basis[1][k] = forward[k] * sh - right[k] * ch;
        pose->basis[2][k] = up[k];
    }
}

// Roll the body around its own longitudinal axis without tilting the tire marks.
static void lean_body( struct IntroCar *pose, float angle )
{
    float c = cosf( angle ), s = sinf( angle );
    for ( int k = 0; k < 3; ++k )
    {
        float left = pose->basis[1][k];
        float up = pose->basis[2][k];
        pose->basis[1][k] = left * c - up * s;
        pose->basis[2][k] = left * s + up * c;
    }
}

// Mount the camera in the car using the DOS eye offsets.
static void mounted_camera( const struct IntroCar *pose, int rear )
{
    const float *center = pose->center;
    const float *forward = pose->basis[0];
    const float *left = pose->basis[1];
    const float *up = pose->basis[2];
    float angle = rear ? 0 : 455 * (6.28318530718f/16384);
    float ca = cosf( angle ), sa = sinf( angle );
    for ( int k = 0; k < 3; ++k )
    {
        axes[0][k] = rear ? left[k] : -left[k];
        axes[1][k] = up[k] * ca - forward[k] * sa;
        axes[2][k] = rear ? -forward[k] : forward[k] * ca + up[k] * sa;
        eye[k] = center[k] + axes[1][k] * (rear ? 448 : 256) + axes[2][k] * (rear ? -434 : 270);
    }
    zoom = rear ? 120 : 200;
}

// Convert the current vehicle pose to the up and forward vectors used by view.c.
static void follow( float position, float lane )
{
    int s = (int)( position );
    float t = position - s;
    float center[3];
    road_point( center, s, t, lane );
    float yaw = flight_path[s].yaw;
    float pitch = flight_path[s].pitch;
    float roll = road_roll( s, t );
    struct IntroCar ground;
    if ( flying[0] && close_view < 2 )
    {
        vehicle_axes( &ground, yaw, pitch, roll, 0 );
    }
    if ( flying[0] )
    {
        center[1] += lift[0];
        yaw += player_heading;
        pitch = air_pitch[0];
        roll = air_roll[0];
    }
    float heading = flying[0] || close_view < 2 ? 0 : player_heading;
    vehicle_axes( &cockpit, yaw, pitch, roll, heading );
    const float *forward = cockpit.basis[0];
    const float *up = cockpit.basis[2];
    if ( close_view < 2 )
    {
        chase_camera( center, forward, up, flying[0] ? ground.basis[2] : up, flying[0] );
    }
    else
    {
        cockpit.model = selected_model;
        memcpy( cockpit.center, center, sizeof( center ) );
        mounted_camera( &cockpit, close_view == 3 );
    }
    first_section = s - 5;
    last_section = s + view[s].length;
    extra_start = view[s].start;
    extra_count = view[s].extra;
    if ( short_view )
    {
        int range = short_view == 2 ? 12 : 18;
        if ( last_section > s + range )
        {
            last_section = s + range;
        }
        extra_count = 0;
    }
    if ( close_view == 3 )
    {
        first_section = s - (last_section-s);
        last_section = s + 5;
        extra_count = 0;
    }
}
