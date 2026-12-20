// Compare the same camera and grid with both section submission orders.
static int depth_check( int full )
{
    const int samples[] = { 0, 15, 23, 28, 47, 76, 80, 153, 173, 300, 341, 365 };
    int frames = full ? 3 * track_count : sizeof( samples ) / sizeof( samples[0] );
    unsigned char *normal = malloc( sizeof( pixels ) );
    DepthSample *keys = malloc( sizeof( depth_buffer ) );
    if ( !normal || !keys )
    {
        free( normal );
        free( keys );
        return 0;
    }
    int changed = 0, worst = 0, maximum = 0, wrong = 0;
    int visible = 0;
    for ( int f = 0; f < frames; ++f )
    {
        int section = full ? f / 3 : samples[f];
        float position = section + 0.25f;
        float lane = full ? (f%3-1) * 0.65f * course[section].half_width : 0;
        float lanes[] = { -950, 950, -1050, 1050 };
        float positions[4];
        for ( int i = 0; i < 4; ++i )
        {
            positions[i] = section_index( section + 2 * i + 1 ) + 0.65f;
        }
        race_grid( positions, lanes, 7 );
        chase_reset( );
        drive_frame( position, lane, 0, 3, 1 );
        memcpy( normal, pixels, sizeof( pixels ) );
        memcpy( keys, depth_buffer, sizeof( depth_buffer ) );
        for ( int i = 1; i < car_count; ++i )
        {
            visible += cars[i].count > 0;
        }
        reverse_sections = 1;
        chase_reset( );
        drive_frame( position, lane, 0, 3, 1 );
        reverse_sections = 0;
        int different = 0;
        for ( int i = 0; i < 320 * 200; ++i )
        {
            different += normal[i] != pixels[i];
            if ( keys[i] != depth_buffer[i] )
            {
                if ( wrong < 8 )
                {
                    printf( "section=%d x=%d y=%d expected=%d reversed=%d\n", section, i % 320, i / 320, keys[i], depth_buffer[i] );
                }
                ++wrong;
            }
        }
        changed += different;
        if ( different > maximum )
        {
            maximum = different;
            worst = section;
        }
    }
    free( normal );
    free( keys );
    printf( "frames=%d rivals=%d pixels=%d depth_changes=%d color_changes=%d max=%d section=%d\n",
            frames, visible, frames * 64000, wrong, changed, maximum, worst );
    int sides = 0;
    for ( int i = 0; i < 2; ++i )
    {
        race_effects( 0, 0, i ? 1.4f : -1.4f, 0 );
        chase_reset( );
        follow( 0.25f, 0 );
        eye[2] += 2150;
        eye[1] -= 200;
        prepare_grid( 0, 0.25f, 0, 0 );
        draw( 3 );
        sides += capture( 90 + i );
    }
    return visible && !wrong && !changed && sides == 2;
}
