// Exercise the live menu dispatcher, cameras and end screens without a player save.
static void front_sequence( int sample, struct Race *race )
{
    static const SDLKey script[][5] = {
        { 0 }, { SDLK_DOWN, SDLK_RETURN }, { SDLK_DOWN }, { SDLK_RETURN, SDLK_DOWN, SDLK_RETURN },
        { SDLK_DOWN }, { SDLK_RETURN, SDLK_DOWN, SDLK_RETURN }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_DOWN, SDLK_DOWN, SDLK_DOWN }, { SDLK_RETURN }, { 0 }, { SDLK_F3 }, { SDLK_F3 },
        { SDLK_F3 }, { SDLK_F3 }, { 0 }, { SDLK_RETURN }, { SDLK_RETURN }, { SDLK_SPACE },
        { SDLK_ESCAPE }, { SDLK_ESCAPE }, { SDLK_ESCAPE }, { SDLK_DOWN, SDLK_DOWN, SDLK_DOWN, SDLK_DOWN, SDLK_RETURN },
        { SDLK_UP, SDLK_UP, SDLK_UP, SDLK_LEFT }, { SDLK_DOWN, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_UP, SDLK_RETURN }, { SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_g }, { 0 }, { SDLK_ESCAPE },
        { SDLK_ESCAPE, SDLK_g }, { 0 }, { SDLK_ESCAPE }
    };
    if ( sample == 33 || sample == 36 )
    {
        for ( int i = 0; i < 15; ++i )
        {
            test_key( sample == 33 ? SDLK_LEFT : SDLK_RIGHT, KMOD_NONE );
            test_key( SDLK_DOWN, KMOD_NONE );
        }
        test_key( SDLK_DOWN, KMOD_NONE );
        test_key( SDLK_RETURN, KMOD_NONE );
    }
    if ( sample == 18 )
    {
        race->complete = 1;
        race->countdown = 0;
        race->finish[0] = 92.4f;
        race->rank = 1;
    }
    for ( int i = 0; i < 5 && script[sample][i]; ++i )
    {
        test_key( script[sample][i], KMOD_NONE );
    }
}

// Verify each screen and save a palette-indexed reference for visual review.
static int check_front( SDL_Surface *screen, int sample, int scene, int opened, int video )
{
    static const char *names[] = { "main", "garage", "model", "track", "circuit", "quick", "driver",
        "mode", "records", "audio", "options", "start", "grid", "chase", "near", "cockpit",
        "rear", "normal", "results", "winner", "classification", "restart", "pause", "resume",
        "pause2", "detail", "size", "apply", "small", "volume", "quit-race", "new-race",
        "switches", "flat-apply", "flat", "restore", "restore-apply", "restored" };
    static const int pages[] = { 0,1,1,2,2,5,3,4,0,6,0,0 };
    int expected = sample < 12 ? sample != 5 && sample != 8 && sample != 10 :
                   sample == 30 ? 1 :
                   sample == 19 ? 3 : sample == 18 || sample == 20 ? 2 : 0;
    int bad = scene != expected || opened != (sample < 12 || sample == 22 || (sample >= 24 && sample != 28 && sample != 31 && sample != 34 && sample != 37)) || (sample < 12 && page != pages[sample]);
    bad |= (video == 2) != (sample == 10 || sample == 25 || sample == 26 || sample == 32 || sample == 35);
    bad |= sample == 22 && pause_page != PAUSE_MAIN;
    bad |= sample == 29 && pause_page != PAUSE_SOUND;
    int width = video_width >= 640 ? 640 : 320;
    bad |= screen->w != width || screen->h != width * 5 / 8;
    if ( sample == 0 && width == 320 )
    {
        bad |= SDL_SaveBMP( screen, "main320.bmp" ) != 0;
    }
    int flat = sample >= 33 && sample <= 35;
    bad |= sample >= 27 && view_size != (flat ? 2 : 3);
    if ( sample >= 33 )
    {
        bad |= limits.hide_shadows != flat || limits.hide_clouds != flat || limits.hide_glass != flat;
        bad |= limits.hide_horizon != flat || limits.hide_buildings != flat;
        bad |= limits.flat_land != flat || limits.flat_walls != flat || limits.flat_buildings != flat;
    }
    char path[40];
    snprintf( path, sizeof( path ), "pc-%s.bmp", names[sample] );
    bad |= SDL_SaveBMP( output && video_width == 640 ? output : screen, path ) != 0;
    printf( "%s scene=%d page=%d failed=%d\n", names[sample], scene, page, bad );
    return bad;
}
