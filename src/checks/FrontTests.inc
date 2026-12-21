// Exercise the live menu dispatcher, cameras and end screens without a player save.
static void front_sequence( int sample, struct Race *race )
{
    static const SDLKey script[][5] = {
        { 0 }, { SDLK_DOWN, SDLK_RETURN }, { SDLK_DOWN }, { SDLK_RETURN, SDLK_DOWN, SDLK_RETURN },
        { SDLK_DOWN }, { SDLK_RETURN, SDLK_DOWN, SDLK_RETURN }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN }, { SDLK_ESCAPE, SDLK_DOWN, SDLK_RETURN },
        { SDLK_ESCAPE, SDLK_DOWN, SDLK_DOWN }, { SDLK_RETURN }, { 0 }, { SDLK_F3 }, { SDLK_F3 },
        { SDLK_F3 }, { SDLK_F3 }, { 0 }, { SDLK_RETURN }, { SDLK_RETURN }, { SDLK_SPACE },
        { SDLK_ESCAPE }, { SDLK_ESCAPE }
    };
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
static int check_front( SDL_Surface *screen, int sample, int scene, int opened )
{
    static const char *names[] = { "main", "garage", "model", "track", "circuit", "quick", "driver",
        "mode", "records", "audio", "options", "start", "grid", "chase", "near", "cockpit",
        "rear", "normal", "results", "winner", "classification", "restart", "pause", "resume" };
    static const int pages[] = { 0,1,1,2,2,5,3,4,0,6,0,0 };
    int expected = sample < 12 ? sample != 5 && sample != 8 && sample != 10 :
                   sample == 22 ? 1 :
                   sample == 19 ? 3 : sample == 18 || sample == 20 ? 2 : 0;
    int bad = scene != expected || opened != (sample < 12 || sample == 22) || (sample < 12 && page != pages[sample]);
    char path[40];
    snprintf( path, sizeof( path ), "pc-%s.bmp", names[sample] );
    bad |= SDL_SaveBMP( screen, path ) != 0;
    printf( "%s scene=%d page=%d failed=%d\n", names[sample], scene, page, bad );
    return bad;
}
