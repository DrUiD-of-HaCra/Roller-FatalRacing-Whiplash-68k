// Read the next big-endian timestamp from the converted DOS movie.
static int opening_time( FILE *file )
{
    Uint32 value;
    return fread( &value, sizeof( value ), 1, file ) ? (int)SDL_SwapBE32( value ) : -1;
}

// Wait in short intervals so either the keyboard or the pad can skip the intro.
static int opening_wait( Uint32 start, int stamp, SDL_Joystick *pad, unsigned *held )
{
    for ( ;; )
    {
        SDL_Event event;
        while ( SDL_PollEvent( &event ) )
        {
            if ( event.type == SDL_QUIT )
            {
                return -1;
            }
            if ( event.type == SDL_KEYDOWN || event.type == SDL_MOUSEBUTTONDOWN ||
                 event.type == SDL_JOYBUTTONDOWN )
            {
                return 1;
            }
        }
        unsigned state = pad_state( pad );
        unsigned pressed = state & ~*held;
        *held = state;
        if ( pressed & (RED|BLUE|PLAY) )
        {
            return 1;
        }
        if ( SDL_GetTicks( ) - start >= (Uint32)stamp )
        {
            return 0;
        }
        SDL_Delay( 5 );
    }
}

// Display one complete indexed frame using the same output path as the menus.
static int opening_frame( SDL_Surface *screen, SDL_Color *colors, const Uint8 *image, int sample, int replay )
{
    if ( colors )
    {
        SDL_SetColors( screen, colors, 0, 256 );
        if ( output )
        {
            SDL_SetColors( output, colors, 0, 256 );
        }
        if ( gpu_active )
        {
            front_palette( colors );
        }
    }
    if ( SDL_LockSurface( screen ) < 0 )
    {
        return 0;
    }
    for ( int y = 0; y < 200; ++y )
    {
        memcpy( (Uint8 *)screen->pixels + y * screen->pitch, image + y * 320, 320 );
    }
    if ( replay && sample % 432 >= 8 && sample % 432 <= 224 )
    {
#ifdef WHIPLASH_DEMO
        game_title( screen, 82, "WHIPLASH", 1 );
#else
        game_title( screen, 82, "FATAL RACING", 1 );
#endif
        game_title( screen, 114, "PRESS A KEY TO PLAY", 0 );
    }
    SDL_UnlockSurface( screen );
    if ( gpu_active )
    {
        present_direct( screen->pixels, screen->pitch, 1, sample );
        return 1;
    }
    return present_indexed( screen, 1 );
}

// Stream the original film from disk, keeping only the audio track and one frame in memory.
static int opening_sequence( SDL_Surface *screen, SDL_Joystick *pad, int sound )
{
    FILE *file = fopen( "opening.bin", "rb" );
    if ( !file )
    {
        return 0;
    }
    static Uint8 image[64000];
    Uint8 rgb[768];
    SDL_Color colors[256];
    int status = 0, frames = 0, drawn = 0;
    int stamp = opening_time( file ) == 0x4f503133 ? opening_time( file ) : -1;
    Uint8 *audio = NULL;
    int bytes = 0;
    FILE *pcm = sound ? fopen( "opening.pcm", "rb" ) : NULL;
    if ( pcm )
    {
        fseek( pcm, 0, SEEK_END );
        bytes = ftell( pcm );
        rewind( pcm );
        if ( bytes > 0 && bytes <= 4194304 )
        {
            audio = malloc( bytes );
            if ( audio && fread( audio, 1, bytes, pcm ) != bytes )
            {
                free( audio );
                audio = NULL;
            }
        }
        fclose( pcm );
    }
    if ( sound )
    {
        SDL_LockAudio( );
        opening_pcm = audio;
        opening_left = audio ? bytes : 0;
        menu_audio = 1;
        SDL_UnlockAudio( );
    }
    unsigned held = 0;
    Uint32 start = SDL_GetTicks( );
    while ( stamp >= 0 && stamp <= 90000 )
    {
        status = opening_wait( start, stamp, pad, &held );
        if ( status || fread( rgb, 1, sizeof( rgb ), file ) != sizeof( rgb ) ||
             fread( image, 1, sizeof( image ), file ) != sizeof( image ) )
        {
            break;
        }
        int next = opening_time( file );
        ++frames;
        if ( next > stamp && SDL_GetTicks( ) - start < (Uint32)next )
        {
            for ( int i = 0; i < 256; ++i )
            {
                colors[i] = (SDL_Color){ rgb[3*i], rgb[3*i+1], rgb[3*i+2], 0 };
            }
            if ( !opening_frame( screen, colors, image, frames, 0 ) )
            {
                break;
            }
            ++drawn;
            if ( menu_test && (frames == 1 || frames == 200 || frames == 658) )
            {
                SDL_SaveBMP( screen, frames == 1 ? "open.bmp" : frames == 200 ? "movie.bmp" : "title.bmp" );
            }
        }
        stamp = next;
    }
    fclose( file );
    if ( sound )
    {
        SDL_LockAudio( );
        opening_pcm = NULL;
        opening_left = 0;
        SDL_UnlockAudio( );
    }
    free( audio );
    printf( "Opening frames=%d shown=%d audio=%d skip=%d\n", frames, drawn, bytes, status );
    return status;
}

// Play the recorded grid at the DOS clock rate and return to the same menu.
static int attract_sequence( SDL_Surface *screen, SDL_Joystick *pad, int sound, SDL_Color *colors, int test_skip )
{
    int cursor = SDL_ShowCursor( SDL_QUERY );
    SDL_ShowCursor( SDL_DISABLE );
    unsigned held = pad_state( pad );
    unsigned seen = 0;
    int status = 0, last = 0, shown = 0, capture = 0;
    if ( sound )
    {
        select_song( music_enabled ? 5 : 0 );
        SDL_LockAudio( );
        menu_audio = 0;
        SDL_UnlockAudio( );
    }
    Uint32 start = SDL_GetTicks( );
    while ( !status && last < INTRO_LAST )
    {
        int section;
        int n = 1 + (SDL_GetTicks( )-start) * 36 / 1000;
        if ( n > INTRO_LAST )
        {
            n = INTRO_LAST;
        }
        int cut = -1;
        const Uint8 *frame = show_intro_frame( n, 63, &section, &cut );
        if ( !frame || !opening_frame( screen, last ? NULL : colors, frame, n, 1 ) )
        {
            puts( "Unable to display GSS replay" );
            break;
        }
        if ( sound )
        {
            engine_state( intro_rpm( n ), 1, 0, 0, 0, 0, 0 );
        }
        if ( menu_test && capture < 3 && n >= 90 + capture * 250 )
        {
            static const char *names[] = { "gss-title.bmp", "gss-race.bmp", "gss-mid.bmp" };
            SDL_SaveBMP( screen, names[capture] );
            ++capture;
        }
        if ( menu_test && !test_skip && cut >= 0 && cut < 8 && !(seen & (1u<<cut)) )
        {
            char path[32];
            snprintf( path, sizeof( path ), "shot%d.bmp", cut );
            SDL_SaveBMP( screen, path );
            printf( "Camera cut=%d frame=%d section=%d\n", cut, n, section );
            seen |= 1u << cut;
        }
        last = n;
        ++shown;
        if ( test_skip && shown == 3 )
        {
            test_key( SDLK_SPACE, KMOD_NONE );
        }
        status = opening_wait( start, (n*1000+35) / 36, pad, &held );
    }
    if ( sound )
    {
        SDL_LockAudio( );
        menu_audio = 1;
        SDL_UnlockAudio( );
    }
    SDL_ShowCursor( cursor );
    if ( !last || (menu_test && !test_skip && (last != INTRO_LAST || seen != 255)) )
    {
        return -2;
    }
    printf( "GSS last=%d shown=%d ms=%lu skip=%d\n", last, shown, (unsigned long)(SDL_GetTicks( )-start), status );
    return status;
}
