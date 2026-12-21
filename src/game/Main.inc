// Validate the SDL library loaded at startup.
extern int check_sdl_runtime( void );

// Load the selected PC track and the shared car and cloud assets.
int main( int argc, const char **argv, const char **envp )
{
    if ( !check_sdl_runtime( ) )
    {
        return 20;
    }

    // Select the backend before interpreting track and benchmark arguments.
    extern void choose_renderer( int *argc, const char **argv );
    choose_renderer( &argc, argv );
    // Renderer switches follow the normal game or benchmark arguments.
    while ( argc > 1 )
    {
        const char *mode = argv[argc-1];
#ifdef SWITCHABLE_Z
        if ( !strcmp( mode, "zbuf" ) || !strcmp( mode, "noz" ) || !strcmp( mode, "hybrid" ) )
        {
            z_mode = !strcmp( mode, "noz" ) ? Z_OFF : (!strcmp( mode, "hybrid" ) ? Z_HYBRID : Z_FULL);
            --argc;
            continue;
        }
#endif
        int result = parse_limit( mode );
        if ( result < 0 )
        {
            printf( "Invalid rendering option %s\n", mode );
            return 20;
        }
        if ( !result )
        {
            break;
        }
        --argc;
    }
    set_mip_widths( base_width, requested_width );
    if ( mip_limit && mip_limit < required_mip( ) )
    {
        puts( "Width limit needs a deeper mip level. Try mip=7." );
        return 20;
    }
    if ( argc > 1 && (!strcmp( argv[argc-1], "full" ) || !strcmp( argv[argc-1], "fast" )) &&
         (argc == 2 || (argv[1][0] >= '0' && argv[1][0] <= '9') ||
          !strcmp( argv[1], "speedcheck" ) || !strcmp( argv[1], "racebench" )) )
    {
        start_full = 1;
        half_rows = !strcmp( argv[argc-1], "fast" );
        --argc;
    }
    if ( argc > 1 && !strcmp( argv[1], "tourcheck" ) )
    {
        argv[1] = "introsmoke";
        tour_check = 1;
    }
    make_sky( );
    if ( !load_interface( ) )
    {
        puts( "Missing or invalid interface.bin" );
        return 20;
    }
    int number = 5;
    if ( argc > 1 && argv[1][0] >= '0' && argv[1][0] <= '9' )
    {
        char *end;
        long value = strtol( argv[1], &end, 10 );
#ifdef WHIPLASH_DEMO
        if ( *end || value != FIRST_TRACK )
#else
        if ( *end || value < FIRST_TRACK || value > LAST_TRACK )
#endif
        {
            puts( TRACK_PROMPT );
            return 20;
        }
        number = value;
    }
    if ( !change_track( number ) )
    {
        puts( track_error );
        return 20;
    }
    size_t bytes;
    FILE *input = fopen( "grid.atlas", "rb" );
    if ( input )
    {
        bytes = fread( body_atlas, 1, sizeof( body_atlas ), input );
        fclose( input );
        if ( bytes != sizeof( body_atlas ) )
        {
            return 20;
        }
    }
    else
    {
        return 20;
    }
    for ( int i = 0; i < 8; ++i )
    {
        setmapsel( body_atlas[i], i + 1, 0, 54 );
    }
    load_mips( 1, "grid.atlas", 8 * 54 );
    if ( mip_limit && !mips_ready( ) )
    {
        puts( "Missing mip banks. Run tools/mipmaps.py on the installed game." );
        return 20;
    }
    if ( !read_asset( "effects.tiles", &effects[0][0], sizeof( effects ) ) )
    {
        puts( "Missing effects.tiles" );
        return 20;
    }
    input = fopen( "clouds.tiles", "rb" );
    if ( !input )
    {
        return 20;
    }
    bytes = fread( cloud_tiles, 1, sizeof( cloud_tiles ), input );
    fclose( input );
    if ( bytes != sizeof( cloud_tiles ) )
    {
        return 20;
    }
    for ( int tile = 0; tile < 5; ++tile )
    {
        for ( int y = 0; y < 64; ++y )
        {
            memcpy( cloud_atlas + (tile/4)*16384 + (tile%4)*64 + y*256, cloud_tiles[tile] + y*64, 64 );
        }
    }
    setmapsel( cloud_atlas, 18, 0, 5 );
#ifdef SPAN_STATS
    if ( argc == 3 && !strcmp( argv[2], "faces" ) &&
         (!strcmp( argv[1], "scenecheck" ) || !strcmp( argv[1], "gridcheck" )) )
    {
        if ( limits.model != MODEL_FULL || (limits.terrain_mode != LAND_AUTO && limits.terrain_mode != LAND_FRONT) )
        {
            puts( "Face logs require full models and full-resolution terrain." );
            return 20;
        }
        face_log = 1;
        --argc;
    }
    if ( argc == 2 && !strcmp( argv[1], "spancheck" ) )
    {
        return check_spans( 0 );
    }
    if ( argc == 2 && !strcmp( argv[1], "scenecheck" ) )
    {
        return check_spans( 1 );
    }
    if ( argc == 2 && !strcmp( argv[1], "gridcheck" ) )
    {
        object_grid = 1;
        start_full = 1;
        numcars = GRID_SIZE;
        return drive_display( 8, 63, 1 );
    }
#endif
    if ( argc > 1 && !strcmp( argv[1], "maxbench" ) )
    {
        if ( argc > 3 || (argc == 3 && strcmp( argv[2], "csv" )) || !load_intro( ) )
        {
            puts( "Usage: Track5Cars maxbench [csv] with intro6.gss installed" );
            return 20;
        }
        numcars = GRID_SIZE;
        return drive_display( argc == 3 ? MAX_BENCH_CSV : MAX_BENCH, 63, 1 );
    }
    if ( argc > 1 && (!strcmp( argv[1], "speedcheck" ) || !strcmp( argv[1], "racebench" )) )
    {
        int intro = !strcmp( argv[1], "speedcheck" );
        if ( intro && !load_intro( ) )
        {
            return 20;
        }
        int options = 63;
        int mode = intro ? 7 : 8;
        for ( int i = 2; i < argc; ++i )
        {
            if ( !strcmp( argv[i], "sprint" ) )
            {
                short_view = 2;
                half_rows = 1;
            }
            else if ( !strcmp( argv[i], "clean" ) )
            {
                options &= ~32;
            }
            else if ( !strcmp( argv[i], "short" ) )
            {
                short_view = 1;
            }
            else if ( !strcmp( argv[i], "grid16" ) )
            {
                numcars = GRID_SIZE;
            }
            else if ( !strcmp( argv[i], "music" ) )
            {
                bench_music = 1;
            }
            else if ( !intro && !strcmp( argv[i], "csv" ) )
            {
                mode = RACE_BENCH_CSV;
            }
            else
            {
                return 20;
            }
        }
        return drive_display( mode, options, 1 );
    }
    if ( argc == 1 || !strcmp( argv[1], "intro" ) || !strcmp( argv[1], "introsmoke" ) || !strcmp( argv[1], "introbench" ) )
    {
        if ( !load_intro( ) )
        {
            puts( "Missing or invalid intro6.gss. Use Track5Cars 5 for live driving." );
            return argc == 1 ? drive_display( 0, -1, 1 ) : 20;
        }
        int frame = 0;
        if ( argc > 2 )
        {
            char *end;
            long value = strtol( argv[2], &end, 10 );
            if ( *end || value < 1 || value > INTRO_LAST )
            {
                puts( "Select intro frame 1-1799" );
                return 20;
            }
            frame = value;
        }
        int mode = argc == 1 || !strcmp( argv[1], "intro" ) ? 4 : (!strcmp( argv[1], "introsmoke" ) ? 5 : 6);
        return drive_display( mode, frame, 1 );
    }
    if ( argc > 1 && !strcmp( argv[1], "bodyviews" ) )
    {
        return check_body_views( );
    }
    if ( argc > 1 && !strcmp( argv[1], "introcheck" ) )
    {
        return intro_check( argc > 2 );
    }
    if ( argc > 1 && !strcmp( argv[1], "field" ) )
    {
        numcars = GRID_SIZE;
        return test_session( );
    }
    if ( argc == 2 && !strcmp( argv[1], "rampcheck" ) )
    {
        return check_ramps( );
    }
    if ( argc == 2 && !strcmp( argv[1], "autocheck" ) )
    {
        return drive_display( 42, 0, 1 );
    }
    if ( argc == 2 && !strcmp( argv[1], "videocheck" ) )
    {
        return drive_display( 41, 0, 1 );
    }
    if ( argc == 2 && !strcmp( argv[1], "padcheck" ) )
    {
        return drive_display( 40, 0, 1 );
    }
    if ( argc == 2 && !strcmp( argv[1], "solocheck" ) )
    {
        return check_solo( );
    }
    if ( argc > 1 && !strcmp( argv[1], "session" ) )
    {
        return test_session( );
    }
#ifndef NO_ZBUFFER
    if ( argc > 1 && !strcmp( argv[1], "depthcheck" ) )
    {
        return depth_check( argc > 2 ) ? 0 : 20;
    }
#endif
    if ( argc > 1 && !strcmp( argv[1], "regression" ) )
    {
        int ok = check_motion( );
        const float samples[] = { 0.01f, 23.05f, 132.1f, 151.05f, 153.98f, 164.5f, 173.05f, 300.15f };
        int strips = 0, roofs = 0;
        for ( int s = 0; s < track_count; ++s )
        {
            roofs += material[s][5] >= 0;
            for ( int k = 6; k < 11; ++k )
            {
                strips += material[s][k] >= 0;
            }
        }
        printf( "outer=%d roofs=%d\n", strips, roofs );
        for ( int j = 0; j < sizeof( samples ) / sizeof( samples[0] ); ++j )
        {
            drive_frame( samples[j], 0, 0, 3, 1 );
            if ( !capture( 30 + j ) || !cars[0].count || cars[0].draw_at != first_section )
            {
                ok = 0;
            }
        }
        return ok && strips && roofs ? 0 : 20;
    }
    if ( argc > 1 && !strcmp( argv[1], "verify" ) )
    {
        puts( "track,sections,road_tiles,building_tiles,faces" );
        for ( int id = FIRST_TRACK; id <= LAST_TRACK; ++id )
        {
            if ( !change_track( id ) )
            {
                printf( "%d %s\n", id, track_error );
                return 20;
            }
            printf( "%d,%d,%d,%d,%d\n", id, track_count, NoOfTextures, BldTextures, structure_start[track_count] );
            fflush( stdout );
            for ( int j = 0; j < 3; ++j )
            {
                drive_frame( j * track_count / 3.0f + 0.25f, 0, 0, 3, 1 );
                if ( !capture( id + j * 24 ) )
                {
                    return 20;
                }
            }
        }
        return 0;
    }
    if ( argc > 1 && !strcmp( argv[1], "jumpcheck" ) )
    {
        return jump_check( );
    }
    if ( argc > 1 && !strcmp( argv[1], "smoke" ) )
    {
        return drive_display( 2, 63, 1 );
    }
    if ( argc > 1 && strcmp( argv[1], "bench" ) == 0 )
    {
        return benchmark( );
    }
    if ( argc > 1 && strcmp( argv[1], "capture" ) == 0 )
    {
        for ( int i = 0; i < 80; ++i )
        {
            int sample = (i*5) % track_count;
            drive_frame( 0.25f + 1.0f * sample, -700.0f + 4.0f * sample, 0.99f * sample, 3, 1 );
            if ( !capture( i ) )
            {
                return 20;
            }
        }
        return 0;
    }
    if ( argc > 1 && !strcmp( argv[1], "timed" ) )
    {
        return drive_display( 3, 63, 1 );
    }
    int preset = -1;
    if ( argc > 2 )
    {
        char *end;
        long value = strtol( argv[2], &end, 10 );
        if ( end == argv[2] || *end || value < 0 || value > 63 )
        {
            return 20;
        }
        preset = value;
    }
    return drive_display( argc > 1 && strcmp( argv[1], "replay" ) == 0, preset, !(argc > 3 && strcmp( argv[3], "mute" ) == 0) );
}
