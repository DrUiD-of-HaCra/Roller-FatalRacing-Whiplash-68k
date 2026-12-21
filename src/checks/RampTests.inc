// Exercise every circuit and check that all authored moving groups reset exactly.
static int check_ramps( void )
{
    int total = 0, moving = 0, eligible = 0;
    for ( int id = FIRST_TRACK; id <= LAST_TRACK; ++id )
    {
        if ( !change_track( id ) )
        {
            printf( "Track %d failed %s\n", id, track_error );
            return 20;
        }
        unsigned char points[MAX_SECTIONS][2];
        if ( track_outline( id, points ) != track_count )
        {
            return 20;
        }
        total += ramp_count;
        moving += ramp_count > 0;
        float start[STUNTS][3];
        int changed[STUNTS] = { 0 };
        int launch[STUNTS] = { 0 };
        for ( int i = 0; i < ramp_count; ++i )
        {
            memcpy( start[i], road[ramps[i].spec.center][1], sizeof( start[i] ) );
        }
        for ( int step = 0; step < 300 && ramp_count; ++step )
        {
            advance_ramps( 10 );
            for ( int i = 0; i < ramp_count; ++i )
            {
                int s = ramps[i].spec.center;
                for ( int j = s - 1; j <= s; ++j )
                {
                    if ( moving_departure( j, j + 1, 0 ) )
                    {
                        return 20;
                    }
                    launch[i] |= moving_departure( j, j + 1, 200 );
                }
                changed[i] |= memcmp( start[i], road[s][1], sizeof( start[i] ) ) != 0;
                if ( !isfinite( flight_path[s].pitch ) || !isfinite( flight_path[s].height ) ||
                     fabsf( flight_path[s].height - (hinge( s, 1 ) + 2600) ) > 0.1f )
                {
                    return 20;
                }
            }
        }
        reset_ramps( );
        for ( int i = 0; i < ramp_count; ++i )
        {
            int s = ramps[i].spec.center;
            eligible += launch[i];
            if ( !changed[i] || memcmp( start[i], road[s][1], sizeof( start[i] ) ) )
            {
                printf( "Ramp mismatch track=%d section=%d changed=%d\n", id, s, changed[i] );
                return 20;
            }
        }
        printf( "Track=%d sections=%d ramps=%d\n", id, track_count, ramp_count );
    }
    printf( "Active crests at speed 200=%d\n", eligible );
    printf( "Moving circuits=%d ramps=%d\n", moving, total );
    return total == (LAST_TRACK == 24 ? 46 : 0) ? 0 : 20;
}
