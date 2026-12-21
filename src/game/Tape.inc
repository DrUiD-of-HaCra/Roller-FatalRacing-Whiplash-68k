struct Tape
{
    unsigned version, track, model, grid, count;
    unsigned char keys[120000];
};
static struct Tape tape;
static unsigned cursor;
static int playback, rescue, manual, shift_request;

// Reset the stream on a new start, keeping a loaded recording intact.
static void tape_begin( void )
{
    cursor = 0;
    shift_request = 0;
    manual = 0;
    rescue = 0;
    if ( !playback )
    {
        tape.version = 2;
        tape.track = track_number;
        tape.model = selected_model;
        tape.grid = numcars;
        tape.count = 0;
    }
}

// Capture or apply one 10 ms input packet, including the recovery key.
static void input_tick( struct Race *race, int *gas, int *brake, int *steer )
{
    if ( playback )
    {
        if ( cursor >= tape.count )
        {
            return;
        }
        unsigned key = tape.keys[cursor++];
        *gas = key & 1;
        *brake = (key>>1) & 1;
        *steer = ((key>>2)&3) - 1;
        rescue = key & 16;
        manual = !!(key&32);
        shift_request = !!(key&64) - !!(key&128);
    }
    else if ( tape.count < sizeof( tape.keys ) )
    {
        tape.keys[tape.count++] = *gas + 2 * *brake + 4 * (*steer+1) + 16 * !!rescue +
                                  32 * manual + 64 * (shift_request>0) + 128 * (shift_request<0);
    }
    if ( rescue )
    {
        return_to_road( race );
        rescue = 0;
    }
    motor_shift( &race->motor, manual, shift_request );
    shift_request = 0;
    race_tick( race, 0.01f, *gas, *brake, *steer );
}

// Save only the used prefix, including all metadata.
static int save_tape( const char *path )
{
    return tape.count && put_record( path, &tape, 5 * sizeof( unsigned ) + tape.count );
}

// Reject mismatched versions, invalid controls and truncated streams.
static int load_tape( const char *path )
{
    struct Tape tmp;
    FILE *f = fopen( path, "rb" );
    if ( !f )
    {
        return 0;
    }
    unsigned header = 5 * sizeof( unsigned );
    int ok = fread( &tmp, header, 1, f ) == 1;
    fclose( f );
    if ( !ok || !tmp.count || tmp.count > sizeof( tmp.keys ) )
    {
        return 0;
    }
    unsigned count = tmp.count;
    if ( !get_record( path, &tmp, header + count ) || (tmp.version != 1 && tmp.version != 2) || tmp.count != count ||
         (tmp.grid != 1 && !valid_grid( tmp.grid )) || tmp.model >= MODELS || tmp.track < FIRST_TRACK || tmp.track > LAST_TRACK )
    {
        return 0;
    }
    for ( unsigned i = 0; i < count; ++i )
    {
        unsigned key = tmp.keys[i];
        if ( (tmp.version == 1 && key >= 32) || (key&12) == 12 || (key&192) == 192 ||
             ((key&192) && !(key&32)) )
        {
            return 0;
        }
    }
    memcpy( &tape, &tmp, header + count );
    return 1;
}

// Replay an acceleration, steering, recovery and braking sequence from disk.
static int tape_test( void )
{
    struct Race test;
    start_grid( &test, 0 );
    for ( int i = 0; i < 1600; ++i )
    {
        int gas = i < 1400;
        int brake = !gas;
        int steer = (i>500 && i<550) - (i>560 && i<600);
        rescue = i == 800;
        input_tick( &test, &gas, &brake, &steer );
    }
    float distance = test.distance;
    float lane = test.lane;
    float rival = test.rival_distance[0];
    if ( !save_tape( "qa-replay.tmp" ) || !load_tape( "qa-replay.tmp" ) )
    {
        return 20;
    }
    playback = 1;
    start_grid( &test, 0 );
    while ( cursor < tape.count )
    {
        int gas, brake, steer;
        input_tick( &test, &gas, &brake, &steer );
    }
    playback = 0;
    printf( "tape=%u distance=%.3f repeat=%.3f\n", cursor, distance, test.distance );
    return test.distance == distance && test.lane == lane && test.rival_distance[0] == rival &&
           test.flight.recoveries == 1 ? 0 : 20;
}

// Each slot contains an independent input recording. Slot one retains the RC2 name.
static const char *replay_path( int slot )
{
    static const char *paths[] = { "Tour.rpl", "Tour2.rpl", "Tour3.rpl", "Tour4.rpl" };
    return paths[slot];
}

// Prefer an unused destination when the player takes over a recording.
static int free_replay_slot( int source )
{
    for ( int step = 1; step < 4; ++step )
    {
        int slot = (source+step) % 4;
        FILE *file = fopen( replay_path( slot ), "rb" );
        if ( !file )
        {
            return slot;
        }
        fclose( file );
    }
    return source;
}

// Resume driving from a replay frame and replace only the in-memory continuation.
static void branch_tape( void )
{
    tape.count = cursor;
    tape.version = 2;
    playback = 0;
    rescue = 0;
    shift_request = 0;
    trial_invalid = 1;
}
