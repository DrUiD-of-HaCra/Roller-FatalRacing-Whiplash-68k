// Open the first usable SDL port, with the Amiga game port first.
static SDL_Joystick *open_pad( void )
{
    if ( SDL_InitSubSystem( SDL_INIT_JOYSTICK ) < 0 )
    {
        return NULL;
    }
    SDL_JoystickEventState( SDL_IGNORE );
    for ( int i = 0; i < SDL_NumJoysticks( ); ++i )
    {
        SDL_Joystick *device = SDL_JoystickOpen( i );
        if ( device )
        {
            printf( "Controller %s\n", SDL_JoystickName( i ) );
            return device;
        }
    }
    return NULL;
}

enum
{
    RED = 1, BLUE = 2, PLAY = 4, YELLOW = 8, GREEN = 16, FORWARD = 32, REVERSE_PAD = 64,
    PAD_LEFT = 128, PAD_RIGHT = 256, PAD_UP = 512, PAD_DOWN = 1024
};

// Combine digital directions with a dead zone for analogue adapters.
static unsigned pad_state( SDL_Joystick *device )
{
    if ( !device )
    {
        return 0;
    }
    SDL_JoystickUpdate( );
    int x = SDL_JoystickGetAxis( device, 0 );
    int y = SDL_JoystickGetAxis( device, 1 );
    unsigned state = x < -12000 ? PAD_LEFT : x > 12000 ? PAD_RIGHT : 0;
    state |= y < -12000 ? PAD_UP : y > 12000 ? PAD_DOWN : 0;
    int count = SDL_JoystickNumButtons( device );
    for ( int i = 0; i < count && i < 7; ++i )
    {
        if ( SDL_JoystickGetButton( device, i ) )
        {
            state |= 1u << i;
        }
    }
    return state;
}

// Convert one new button press to an existing menu or driving command.
static SDLKey pad_command( unsigned pressed, int menu, int intro, int finished )
{
    if ( pressed & PLAY )
    {
        return !intro && !menu && !finished ? SDLK_ESCAPE : SDLK_F10;
    }
    if ( menu )
    {
        if ( pressed & YELLOW )
        {
            return SDLK_s;
        }
        if ( pressed & GREEN )
        {
            return SDLK_TAB;
        }
        if ( pressed & BLUE )
        {
            return SDLK_ESCAPE;
        }
        if ( pressed & RED )
        {
            return SDLK_RETURN;
        }
        if ( pressed & PAD_UP )
        {
            return SDLK_UP;
        }
        if ( pressed & PAD_DOWN )
        {
            return SDLK_DOWN;
        }
        if ( pressed & PAD_LEFT )
        {
            return SDLK_LEFT;
        }
        return pressed & PAD_RIGHT ? SDLK_RIGHT : SDLK_UNKNOWN;
    }
    if ( intro && (pressed & BLUE) )
    {
        return SDLK_F10;
    }
    if ( intro && (pressed & (RED|PAD_UP)) )
    {
        return SDLK_RETURN;
    }
    if ( finished && (pressed & RED) )
    {
        return SDLK_SPACE;
    }
    if ( pressed & GREEN )
    {
        return SDLK_F3;
    }
    if ( pressed & YELLOW )
    {
        return SDLK_BACKSPACE;
    }
    if ( pressed & FORWARD )
    {
        return SDLK_e;
    }
    return pressed & REVERSE_PAD ? SDLK_q : SDLK_UNKNOWN;
}

// Send only edges to the menu. Held driving inputs are sampled separately.
static void post_pad( SDLKey command )
{
    if ( command != SDLK_UNKNOWN )
    {
        SDL_Event event = { 0 };
        event.type = SDL_KEYDOWN;
        event.key.state = SDL_PRESSED;
        event.key.keysym.sym = command;
        SDL_PushEvent( &event );
    }
}
