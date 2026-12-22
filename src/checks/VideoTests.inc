// Change resolutions in a running race and cancel a separate edit.
static void video_sequence( int sample )
{
    static const SDLKey script[17][7] = {
        { SDLK_F10, SDLK_s }, { SDLK_RIGHT }, { SDLK_TAB },
        { SDLK_DOWN, SDLK_DOWN, SDLK_RIGHT }, { SDLK_TAB }, { SDLK_RETURN },
        { SDLK_g, SDLK_UP, SDLK_UP, SDLK_RIGHT, SDLK_DOWN, SDLK_RETURN },
        { SDLK_s }, { SDLK_RETURN },
        { SDLK_g, SDLK_UP, SDLK_UP, SDLK_RIGHT, SDLK_DOWN, SDLK_RETURN },
        { SDLK_g, SDLK_UP, SDLK_UP, SDLK_LEFT, SDLK_ESCAPE },
        { SDLK_g, SDLK_UP, SDLK_UP, SDLK_RIGHT, SDLK_DOWN, SDLK_RETURN },
        { SDLK_s }, { SDLK_RETURN }, { SDLK_g }, { SDLK_ESCAPE }, { SDLK_ESCAPE }
    };
    if ( sample == 1 || sample == 13 )
    {
        for ( int i = 0; i < 7; ++i )
        {
            test_key( SDLK_DOWN, KMOD_NONE );
        }
        test_key( SDLK_SPACE, KMOD_NONE );
        for ( int i = 0; i < 7; ++i )
        {
            test_key( SDLK_UP, KMOD_NONE );
        }
    }
    if ( sample == 8 )
    {
        SDL_Event event = { 0 };
        event.type = SDL_MOUSEBUTTONDOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = 308;
        event.button.y = 96;
        SDL_PushEvent( &event );
        event.type = SDL_MOUSEBUTTONUP;
        SDL_PushEvent( &event );
    }
    for ( int i = 0; i < 7 && script[sample][i]; ++i )
    {
        test_key( script[sample][i], KMOD_NONE );
    }
}

// Read the private test snapshot and verify actual SDL flags after each change.
static int verify_video( SDL_Surface *screen, const struct VideoPanel *video, int frame, int flags )
{
    if ( frame == 1 )
    {
        struct VideoSettings old = video->draft, migrated;
        old.version = 2;
        memmove( &old.value[FPS_ROW], &old.value[LEFT_ROW], (CORRECT_ROW-LEFT_ROW) * sizeof( int ) );
        if ( !put_record( "qaLegacy.cfg", &old, CORRECT_ROW * sizeof( int ) ) ||
             !read_video( "qaLegacy.cfg", &migrated ) || !show_fps ||
             memcmp( &migrated, &video->draft, sizeof( migrated ) ) )
        {
            return 1;
        }
    }
    if ( frame == 1 || frame == 3 || frame == 5 || frame == 15 )
    {
        const char *path = frame == 1 ? "display.bmp" : frame == 3 ? "detail.bmp" :
                           frame == 5 ? "textures.bmp" : "graphical.bmp";
        return !video->open || SDL_SaveBMP( screen, path ) != 0;
    }
    if ( frame == 6 || frame == 7 || frame == 9 || frame == 10 || frame == 11 || frame == 12 || frame == 14 )
    {
        struct VideoSettings saved;
        int size = frame == 6 || frame >= 12 ? 0 : frame < 10 ? 1 : 2;
        int full = !!(screen->flags&SDL_FULLSCREEN);
        printf( "Video frame=%d gpu=%d size=%dx%d full=%d flags=%d fps=%d\n",
                frame, gpu_active, video_width, video_height, full, flags, show_fps );
        return video->open || video_width != widths[size] || video_height != heights[size] ||
               full != (frame < 9) || (flags&1) || !read_video( "qaVideo.cfg", &saved ) ||
               saved.value[FPS_ROW] != (frame == 14) || show_fps != (frame == 14) ||
               saved.value[SIZE_ROW] != size || saved.value[FULLSCREEN_ROW] != full || saved.value[CARS_ROW];
    }
    return 0;
}

// Select Software then Auto from the display page during a paused race.
static void renderer_sequence( int sample )
{
    if ( sample == 0 || sample == 3 )
    {
        if ( !sample )
        {
            test_key( SDLK_F10, KMOD_NONE );
        }
        test_key( SDLK_s, KMOD_NONE );
        for ( int i = 0; amiga_rows[i] != RENDERER_ROW; ++i )
        {
            test_key( SDLK_DOWN, KMOD_NONE );
        }
    }
    else if ( sample == 1 || sample == 4 )
    {
        test_key( sample == 1 ? SDLK_RIGHT : SDLK_LEFT, KMOD_NONE );
    }
    else if ( sample == 2 || sample == 5 )
    {
        test_key( SDLK_RETURN, KMOD_NONE );
    }
    else if ( sample == 6 )
    {
        test_key( SDLK_ESCAPE, KMOD_NONE );
    }
}
