// Distinguish scripted keystrokes from the physical keyboard during intro tests.
enum { TEST_KEYBOARD = 255 };

// Exercise the normal event handlers in the unattended V4 test.
static void test_key( SDLKey key, SDLMod mod )
{
    SDL_Event event = { 0 };
    event.type = SDL_KEYDOWN;
    event.key.which = TEST_KEYBOARD;
    event.key.state = SDL_PRESSED;
    event.key.keysym.sym = key;
    event.key.keysym.mod = mod;
    SDL_PushEvent( &event );
}

// Run the automatic sequence with two mode changes and a complete track cycle.
static void test_events( int frame )
{
    if ( frame == 0 || frame == 43 || frame == 49 )
    {
        test_key( SDLK_F1, KMOD_NONE );
    }
    if ( frame == 0 || frame == 120 )
    {
        test_key( SDLK_F2, KMOD_NONE );
    }
    if ( frame == 30 || frame == 40 )
    {
        test_key( SDLK_RETURN, KMOD_LALT );
    }
    if ( frame >= 50 && frame < 98 && !(frame%2) )
    {
        test_key( SDLK_F6, KMOD_NONE );
    }
    if ( frame == 100 )
    {
        test_key( SDLK_F5, KMOD_NONE );
    }
    if ( frame == 105 )
    {
        test_key( SDLK_F6, KMOD_NONE );
    }
}
