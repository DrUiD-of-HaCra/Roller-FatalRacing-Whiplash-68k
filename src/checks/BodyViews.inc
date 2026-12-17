// Capture the same camera and model on a bank, a loop and a twisted section.
static int check_body_views( void )
{
    const int tracks[] = { 17, 7, 8, 12, 5 };
    const int samples[] = { 0, 0, 0, 0, 156 };
    const float grades[] = { 75, 65, 50, 70, 0 };
    for ( int i = 0; i < 5; ++i )
    {
        if ( !change_track( tracks[i] ) )
        {
            return 20;
        }
        int section = samples[i];
        float best = 360;
        for ( int s = 0; i != 4 && s < track_count; ++s )
        {
            float angle = i == 1 || i == 2 ? flight_path[s].pitch : flight_path[s].roll;
            float error = fabsf( fabsf( angle ) * 57.29578f - grades[i] );
            if ( !flight_path[s].gap && error < best )
            {
                best = error;
                section = s;
            }
        }
        printf( "shot=%d track=%d section=%d bank=%.2f pitch=%.2f\n", i, tracks[i], section,
                flight_path[section].roll * 57.29578f, flight_path[section].pitch * 57.29578f );
        selected_model = 0;
        numcars = 1;
        close_view = 1;
        chase_reset( );
        race_effects( 0, 0, 0.22f, -0.06f );
        drive_frame( section + 0.5f, 0, 0, 3, 1 );
        if ( !capture( 80 + i ) )
        {
            return 20;
        }
    }
    return 0;
}
