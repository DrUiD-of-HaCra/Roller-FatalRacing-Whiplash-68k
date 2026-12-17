// Check a single jump at a specified approach speed and lateral angle.
static int trial( float speed, float angle, int expect )
{
    struct Race test;
    restart( &test );
    test.distance = course[154].distance - 10;
    test.speed = speed;
    test.heading = angle;
    motor_set_speed( &test.motor, speed );
    for ( int step = 0; step < 1100 && !test.flight.landings && !test.flight.recoveries; ++step )
    {
        test.distance += drive_motion( &test, 0.01f, 1, 0, 0 );
    }
    float where = course_position( test.distance );
    if ( expect )
    {
        return test.flight.landings == 1 && !test.flight.recoveries && where >= 173 && where < 182 &&
               (!angle || test.lane * angle > 0);
    }
    return test.flight.recoveries == 1 && !test.flight.landings && where < 154 && !flight_path[(int)( where )].gap;
}

// Reproduce the input cadence of the display loop without braking near the ramp.
static int retry_trial( int fps, int retry, int coast )
{
    struct Race race;
    restart( &race );
    if ( retry )
    {
        race.distance = course[154].distance - 10;
        race.speed = 3600;
        motor_set_speed( &race.motor, race.speed );
    }
    float launch_speed = 0;
    float start = 0;
    float landed = 0;
    for ( int frame = 0; frame < 36 * fps && !landed && race.flight.recoveries <= retry; ++frame )
    {
        int section = (int)( course_position( lap_distance( race.distance ) ) );
        float aim = course[section].turn * 0.5f - race.lane / 5500;
        float error = wrap_heading( aim - race.heading ) - 0.12f * race.steering;
        int steer = (error>0.025f) - (error<-0.025f);
        if ( coast && section >= coast )
        {
            steer = 0;
        }
        float dt = 1.0f / fps;
        for ( int step = 0; step < (int)( ceilf( dt * 100 ) ); ++step )
        {
            int before = race.flight.airborne;
            race_tick( &race, fminf( 0.01f, dt - step * 0.01f ), 1, 0, steer );
            if ( !before && race.flight.airborne )
            {
                launch_speed = race.speed;
            }
            if ( before && !race.flight.airborne )
            {
                if ( race.flight.landings )
                {
                    landed = course_position( lap_distance( race.distance ) );
                }
                else
                {
                    start = course_position( lap_distance( race.distance ) );
                }
            }
        }
    }
    printf( "fps=%d retry=%d coast=%d start=%.1f speed=%.0f land=%.2f lane=%.0f resets=%d roof=%d\n",
            fps, retry, coast, start, launch_speed, landed, race.lane, race.flight.recoveries, race.flight.roofs );
    return !race.flight.roofs && race.flight.recoveries == retry && race.flight.landings == 1 && landed >= 173 && landed < 182;
}

// Verify the landing deck, short jumps, high-speed overshoots and full-throttle retries.
int jump_check( void )
{
    int errors = 0;
    float lap = course[sections].distance;
    float retry = retry_distance( lap + course[154].distance + 10 );
    errors += fabsf( retry - (lap+course[96].distance) ) > 0.25f;
    for ( int v = 11000; v <= 23000; v += 500 )
    {
        errors += !trial( v, 0, 1 );
    }
    errors += !trial( 3600, 0, 0 );
    errors += !trial( 20000, 0.34f, 0 );
    errors += !trial( 20000, -0.34f, 0 );
    errors += !trial( 20000, 0.06f, 1 );
    errors += !trial( 20000, -0.06f, 1 );
    printf( "sweep errors=%d\n", errors );
    const int fps[] = { 18, 19, 100 };
    for ( int k = 0; k < 3; ++k )
    {
        errors += !retry_trial( fps[k], 0, 0 );
        errors += !retry_trial( fps[k], 1, 0 );
        errors += !retry_trial( fps[k], 1, 140 );
    }
    printf( "errors=%d\n", errors );
    return errors ? 20 : 0;
}
