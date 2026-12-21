// The index order follows the original ROLLER front_vga banks.
enum { EXIT_ART, HEAD_ART = 5, OPTION_ART = 14, ICON_ART = 24, CUP_ART = 32,
       TRACK_ART = 35, NAME_ART = 59, PIE_ART = 67, FONT_ART = 76, TABLE_ART = 112, ART_COUNT = 117 };
enum { HOME_PAGE, CAR_PAGE, TRACK_PAGE, DRIVER_PAGE, TYPE_PAGE, QUICK_PAGE, SOUND_PAGE };
static struct PanelSprite front_art[ART_COUNT];
static unsigned char desk[3][64000], front_pool[128000], conversion[256];
static SDL_Color desk_colors[3][256];
enum { QUIT_CHOICE = 8, START_CHOICE };
static int page, choice = START_CHOICE, editing, podium;
static char original_pilot[13];
static char pilot[13] = "PLAYER";
static const char *drivers[] = { "SAM", "JOLLY", "MAX", "JACK", "ROB", "DAVE", "MIKE", "BILL",
                                 "JOHN", "STEVE", "DAN", "TONY", "ALEX", "PAUL", "NICK", "JOE" };

// Render the selected original mesh with the software polygon rasterizer.
extern const unsigned char *garage_model( int model, float angle );

// Validate the converted artwork before entering SDL.
static int load_front( void )
{
    FILE *f = fopen( "frontend.bin", "rb" );
    if ( !f )
    {
        return 0;
    }
    char tag[4];
    int ok = fread( tag, 1, 4, f ) == 4 && !memcmp( tag, "PC12", 4 );
    for ( int i = 0; ok && i < 3; ++i )
    {
        for ( int j = 0; j < 256; ++j )
        {
            int r = fgetc( f ), g = fgetc( f ), b = fgetc( f );
            if ( (unsigned)r > 63 || (unsigned)g > 63 || (unsigned)b > 63 )
            {
                ok = 0;
                break;
            }
            desk_colors[i][j] = (SDL_Color){ r * 255 / 63, g * 255 / 63, b * 255 / 63, 0 };
        }
        ok = ok && fread( desk[i], 1, 64000, f ) == 64000;
    }
    ok = ok && fread( conversion, 1, 256, f ) == 256;
    unsigned used = 0;
    for ( int i = 0; ok && i < ART_COUNT; ++i )
    {
        int w = fgetc( f ), h = fgetc( f );
        if ( w <= 0 || h <= 0 || used + w * h > sizeof( front_pool ) )
        {
            ok = 0;
            break;
        }
        front_art[i] = (struct PanelSprite){ w, h, front_pool + used };
        ok = fread( front_pool + used, 1, w * h, f ) == w * h;
        used += w * h;
    }
    ok = ok && fgetc( f ) == EOF;
    fclose( f );
    return ok;
}

// Clip the original sprites, including the partially offscreen player icon.
static void stamp_art( SDL_Surface *screen, int id, int x, int y, int ink )
{
    const struct PanelSprite *a = front_art + id;
    for ( int j = 0; j < a->h && y + j < 200; ++j )
    {
        unsigned char *dst = (unsigned char *)screen->pixels + (y+j) * screen->pitch;
        for ( int k = 0; k < a->w; ++k )
        {
            int c = a->data[j*a->w+k];
            if ( c && (unsigned)(x+k) < 320 )
            {
                dst[x+k] = ink < 0 ? c : ink;
            }
        }
    }
}

// Use FONT2's letter and digit order with optional right alignment.
static void front_text( SDL_Surface *screen, int x, int y, const char *text, int ink, int right )
{
    for ( int pass = right ? 0 : 1; pass < 2; ++pass )
    {
        for ( const char *p = text; *p; ++p )
        {
            int n = *p >= 'A' && *p <= 'Z' ? *p - 'A' : *p >= '0' && *p <= '9' ? 26 + *p - '0' : -1;
            int width = n < 0 ? 3 : front_art[FONT_ART+n].w + 1;
            if ( pass && n >= 0 )
            {
                if ( ink == 0x8f )
                {
                    stamp_art( screen, FONT_ART + n, x + 1, y + 1, 0x70 );
                }
                stamp_art( screen, FONT_ART + n, x, y, ink );
            }
            x += pass ? width : -width;
        }
    }
}

// Draw an opaque DOS background with its own palette.
static void front_background( SDL_Surface *screen, int scene )
{
    for ( int y = 0; y < 200; ++y )
    {
        memcpy( (unsigned char *)screen->pixels + y * screen->pitch, desk[scene] + y * 320, 320 );
    }
}

// Draw a rotating plan of the actual TRK coordinates on the preview plane.
static void preview_course( SDL_Surface *screen, int id, float angle )
{
    static unsigned char path[MAX_SECTIONS][2];
    static short altitude[MAX_SECTIONS];
    static int loaded, count;
    if ( loaded != id )
    {
        count = track_preview( id, path, altitude );
        loaded = id;
    }
    float c = cosf( angle ), s = sinf( angle );
    int x0 = 0, y0 = 0;
    for ( int i = 0; count && i <= count; ++i )
    {
        float u = path[i%count][0] - 30, v = path[i%count][1] - 30;
        float z = u*s + v*c;
        float scale = 2.45f / (1.0f-z*0.006f);
        int x = 207 + (int)( (u*c-v*s)*scale );
        int y = 89 + (int)( (z*0.48f-altitude[i%count]*0.125f) * scale );
        int steps = abs( x-x0 ) + abs( y-y0 ) + 1;
        for ( int j = 0; i && j < steps; ++j )
        {
            int a = x0 + (x-x0) * j / steps, b = y0 + (y-y0) * j / steps;
            if ( a >= 91 && a < 316 && b >= 26 && b < 152 )
            {
                video_box( screen, a - 1, b, 5, 4, 0x70 );
                video_box( screen, a - 1, b, 4, 2, 0x87 );
                video_box( screen, a, b, 1, 1, 0x8f );
            }
        }
        x0 = x;
        y0 = y;
    }
}

// Use the original seven car_pies ratings and inverted SELCAR2 blocks.
static void preview_vehicle( SDL_Surface *screen, int model, float angle )
{
    static const unsigned char ratings[8][7] = {
        {4,5,3,4,3,6,4}, {1,8,2,3,4,4,8}, {5,3,4,2,7,5,4}, {6,2,7,6,6,1,2},
        {7,7,6,7,1,8,3}, {2,6,1,4,2,7,7}, {3,4,5,1,8,3,4}, {8,1,8,7,5,2,1}
    };
    stamp_art( screen, NAME_ART + model, 95, 178, -1 );
    stamp_art( screen, PIE_ART, 280, 10, -1 );
    for ( int i = 0; i < 7; ++i )
    {
        stamp_art( screen, PIE_ART + 9 - ratings[model][i], 284, 10 + 26 * i, -1 );
    }
    const unsigned char *image = garage_model( model, angle );
    if ( image )
    {
        for ( int y = 0; y < 112; ++y )
        {
            unsigned char *dst = (unsigned char *)screen->pixels + (y+41) * screen->pitch + 101;
            for ( int x = 0; x < 176; ++x )
            {
                int pixel = image[y*176+x];
                if ( pixel )
                {
                    dst[x] = conversion[pixel];
                }
            }
        }
    }
}

// Reproduce the main menu's left column and moving selection icons.
static void front_screen( SDL_Surface *screen, const struct RaceMenu *m )
{
    static const char *rows[] = { "CAR", "TRACK", "RACE SETUP", "DRIVER", "GAME TYPE", "LAP RECORDS", "SOUND", "AMIGA SETTINGS", "QUIT", "START" };
    static const int icons[] = { 0,1,8,3,4,9,5,2,7,7 };
    static const char *modes[] = { "SINGLE RACE", "CUP ONE", "CUP TWO", "CUP THREE", "RESUME CUP" };
    const char *type = m->mode == MODE_COUNT ? "TIME TRIAL" : modes[m->mode];
    int id = m->mode >= 1 && m->mode <= 3 && m->mode != MODE_COUNT ? (m->mode-1)*8 + 1 : m->track;
    float angle = (SDL_GetTicks( ) % 12000) * (6.2831853f/12000);
    front_background( screen, 0 );
    stamp_art( screen, EXIT_ART, 18, 1, -1 );
    stamp_art( screen, HEAD_ART + (page <= TYPE_PAGE ? page : 0), 88, 1, -1 );
    stamp_art( screen, EXIT_ART + (page ? 4 : choice == START_CHOICE ? 3 : 1), page ? 31 : 26, 167, -1 );
    stamp_art( screen, ICON_ART, -2, 123, -1 );
    stamp_art( screen, ICON_ART + (m->mode == MODE_COUNT ? 7 : m->mode ? 6 : 5), 67, 123, -1 );
    stamp_art( screen, OPTION_ART + icons[choice], 38, 128, -1 );
    if ( page == CAR_PAGE || (!page && !choice) )
    {
        preview_vehicle( screen, m->model, angle );
    }
    else
    {
        stamp_art( screen, CUP_ART + (id-1)/8, 250, 150, -1 );
        stamp_art( screen, TRACK_ART + id - 1, 95, 178, -1 );
        preview_course( screen, id, angle );
        front_text( screen, 184, 9, type, 0x8f, 0 );
        char line[36];
        snprintf( line, sizeof( line ), "LAPS %d  CARS %d", m->mode == MODE_COUNT ? 5 : 3, m->mode == MODE_COUNT ? 1 : m->grid );
        front_text( screen, 184, 21, line, 0x8f, 0 );
    }
    int spacing = page ? 11 : 10;
    for ( int i = 0; i < (page ? 8 : START_CHOICE); ++i )
    {
        const char *text = rows[i];
        int active = i == choice;
        char value[22];
        if ( page == CAR_PAGE )
        {
            text = models[i];
            active = i == m->model;
        }
        else if ( page == TRACK_PAGE )
        {
            int track = ((id-1)/8)*8 + i + 1;
            if ( track < FIRST_TRACK || track > LAST_TRACK )
            {
                continue;
            }
            snprintf( value, sizeof( value ), "TRACK %02d", track );
            text = value;
            active = track == id;
        }
        else if ( page == TYPE_PAGE )
        {
            if ( i > MODE_COUNT )
            {
                continue;
            }
            text = i == MODE_COUNT ? "TIME TRIAL" : modes[i];
            active = i == m->mode;
        }
        else if ( page == DRIVER_PAGE )
        {
            if ( i > 2 )
            {
                continue;
            }
            text = i == 0 ? pilot : i == 1 ? "TYPE NAME" : "ENTER OK";
            active = !i;
        }
        else if ( page == SOUND_PAGE )
        {
            if ( i > 2 )
            {
                continue;
            }
            snprintf( value, sizeof( value ), "%s %d", i == 0 ? "MUSIC" : i == 1 ? "EFFECTS" : "LEVEL",
                      i == 0 ? m->music : 25 * (i == 1 ? m->effects : m->score) );
            text = value;
            active = i == editing;
        }
        if ( active )
        {
            video_box( screen, 3, 32 + spacing * i, 5, 6, 0xe7 );
        }
        front_text( screen, 83, 33 + i * spacing, text, active ? 0x8f : 0x89, 1 );
    }
    if ( page == TRACK_PAGE && LAST_TRACK > 8 )
    {
        front_text( screen, 100, 160, "LEFT RIGHT   CUP", 0x8f, 0 );
    }
    else if ( page != CAR_PAGE && choice != 0 )
    {
        front_text( screen, 99, 160, pilot, 0x8f, 0 );
    }
}


// Translate the original selection column into the keyboard and pad actions.
static SDLKey front_click( struct RaceMenu *m, int x, int y )
{
    if ( x > 88 )
    {
        return SDLK_UNKNOWN;
    }
    if ( y >= 164 )
    {
        if ( page )
        {
            return SDLK_ESCAPE;
        }
        choice = START_CHOICE;
        return SDLK_RETURN;
    }
    int spacing = page ? 11 : 10;
    if ( y < 31 || y >= 31 + spacing * (page ? 8 : START_CHOICE) )
    {
        return SDLK_UNKNOWN;
    }
    int row = (y-31) / spacing;
    int track = ((m->track-1)/8)*8 + row + 1;
    if ( page == HOME_PAGE )
    {
        choice = row;
    }
    else if ( page == CAR_PAGE )
    {
        m->model = row;
    }
    else if ( page == TRACK_PAGE && track >= FIRST_TRACK && track <= LAST_TRACK )
    {
        m->track = track;
    }
    else if ( page == TYPE_PAGE && row <= MODE_COUNT )
    {
        m->mode = row;
    }
    else if ( page == SOUND_PAGE && row < 3 )
    {
        editing = row;
        return x < 44 ? SDLK_LEFT : SDLK_RIGHT;
    }
    else if ( page != DRIVER_PAGE || row != 2 )
    {
        return SDLK_UNKNOWN;
    }
    return SDLK_RETURN;
}

// Handle page navigation before passing a start request to the session manager.
static SDLKey front_key( struct RaceMenu *m, SDLKey key, int *running )
{
    int enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    int direction = key == SDLK_RIGHT || key == SDLK_DOWN ? 1 : key == SDLK_LEFT || key == SDLK_UP ? -1 : 0;
    if ( page == DRIVER_PAGE )
    {
        int length = strlen( pilot );
        if ( key == SDLK_BACKSPACE && length )
        {
            pilot[length-1] = 0;
        }
        else if ( (key >= SDLK_a && key <= SDLK_z) || (key >= SDLK_0 && key <= SDLK_9) )
        {
            if ( !editing )
            {
                length = 0;
                editing = 1;
            }
            if ( length < 12 )
            {
                pilot[length] = key >= SDLK_a ? 'A' + key - SDLK_a : key;
                pilot[length+1] = 0;
            }
        }
        else if ( enter || key == SDLK_ESCAPE )
        {
            if ( key == SDLK_ESCAPE )
            {
                strcpy( pilot, original_pilot );
            }
            if ( !pilot[0] )
            {
                strcpy( pilot, "PLAYER" );
            }
            if ( enter )
            {
                put_record( "Driver.dat", pilot, sizeof( pilot ) );
            }
            page = HOME_PAGE;
        }
        return SDLK_UNKNOWN;
    }
    if ( key == SDLK_F2 )
    {
        page = QUICK_PAGE;
        m->row = 0;
        return SDLK_UNKNOWN;
    }
    if ( key == SDLK_s || key == SDLK_TAB || key == SDLK_F10 )
    {
        return key;
    }
    if ( key == SDLK_ESCAPE && page )
    {
        page = HOME_PAGE;
        return SDLK_UNKNOWN;
    }
    if ( page == QUICK_PAGE )
    {
        return key;
    }
    if ( page )
    {
        if ( enter )
        {
            page = HOME_PAGE;
        }
        else if ( direction )
        {
            if ( page == CAR_PAGE )
            {
                m->model = (m->model+8+direction) % 8;
            }
            else if ( page == TRACK_PAGE && LAST_TRACK == 24 )
            {
                int step = key == SDLK_LEFT || key == SDLK_RIGHT ? 8 : 1;
                m->track = (m->track+23+step*direction) % 24 + 1;
            }
            else if ( page == TYPE_PAGE )
            {
                m->mode = (m->mode+MODE_COUNT+1+direction) % (MODE_COUNT+1);
            }
            else if ( page == SOUND_PAGE )
            {
                if ( key == SDLK_UP || key == SDLK_DOWN )
                {
                    editing = (editing+3+direction) % 3;
                }
                else
                {
                    m->row = 5 + editing;
                    menu_input( m, key );
                    m->row = 0;
                }
            }
        }
        return SDLK_UNKNOWN;
    }
    if ( key == SDLK_UP || key == SDLK_DOWN )
    {
        choice = (choice+START_CHOICE+1+direction) % (START_CHOICE+1);
        return SDLK_UNKNOWN;
    }
    if ( key == SDLK_SPACE )
    {
        return SDLK_RETURN;
    }
    if ( !enter && !direction )
    {
        return key;
    }
    switch ( choice )
    {
        case 0:
            page = CAR_PAGE;
            break;
        case 1:
            if ( m->mode != MODE_COUNT )
            {
                m->mode = 0;
            }
            page = TRACK_PAGE;
            break;
        case 2:
            page = QUICK_PAGE;
            m->row = 0;
            break;
        case 3:
            strcpy( original_pilot, pilot );
            page = DRIVER_PAGE;
            editing = 0;
            break;
        case 4:
            page = TYPE_PAGE;
            break;
        case 5:
            return SDLK_TAB;
        case 6:
            page = SOUND_PAGE;
            editing = 0;
            break;
        case 7:
            return SDLK_s;
        case QUIT_CHOICE:
            if ( enter )
            {
                *running = 0;
            }
            return SDLK_UNKNOWN;
        default:
            return enter ? SDLK_RETURN : SDLK_UNKNOWN;
    }
    return SDLK_UNKNOWN;
}

// Show the final classification, then a winner panel with the three leading teams.
static void finish_screen( SDL_Surface *screen, const struct Race *race )
{
    front_background( screen, podium ? 2 : 1 );
    front_text( screen, 98, 9, podium ? "RACE WINNER" : "RACE RESULTS", 0x8f, 0 );
    for ( int i = 0; i < numcars; ++i )
    {
        int rank = place_of( race, i );
        if ( podium && rank > 3 )
        {
            continue;
        }
        int y = podium ? 124 + (rank-1) * 17 : 24 + (rank-1) * 11;
        char line[52];
        int model = model_for( i );
        snprintf( line, sizeof( line ), "%02d", rank );
        label( screen, 22, y, line );
        label( screen, 44, y, i ? drivers[i] : pilot );
        label( screen, 112, y, models[model] );
        snprintf( line, sizeof( line ), "%02d", race->kills[i] );
        label( screen, 279, y, line );
        if ( race->finish[i] )
        {
            snprintf( line, sizeof( line ), " %02d.%02d.%03d ", (int)race->finish[i] / 60,
                      (int)race->finish[i] % 60, (int)(race->finish[i]*1000) % 1000 );
        }
        else
        {
            strcpy( line, race->grid[i].health > 0 ? "    ---    " : "    DNF    " );
        }
        label( screen, 214, y, line );
        if ( podium && rank == 1 )
        {
            team_preview( screen, model, 160, 86 );
        }
    }
    label( screen, 64, 193, " ENTER NEXT VIEW   SPACE CONTINUE   F10 MENU " );
}


extern int name_x[GRID_SIZE], name_y[GRID_SIZE];

// Mark live competitors on the same TRK outline as the setup preview.
static void circuit_hud( SDL_Surface *screen, const struct Race *race, int cars_on )
{
    static int loaded, count;
    static unsigned char path[MAX_SECTIONS][2];
    if ( loaded != track_number )
    {
        count = track_outline( track_number, path );
        loaded = track_number;
    }
    if ( !count )
    {
        return;
    }
    for ( int i = 0; i < count; ++i )
    {
        int next = (i+1) % count;
        int dx = path[next][0] - path[i][0], dy = path[next][1] - path[i][1];
        int steps = abs( dx ) + abs( dy ) + 1;
        for ( int j = 0; j < steps; ++j )
        {
            int x = 6 + path[i][0] + dx * j / steps;
            int y = 134 + path[i][1] + dy * j / steps;
            video_box( screen, x, y, 2, 2, dark );
            video_box( screen, x, y, 1, 1, bright );
        }
    }
    for ( int i = numcars - 1; i >= 0; --i )
    {
        int at = (int)( i ? race->positions[i-1] : course_position( lap_distance( race->distance ) ) );
        if ( at >= 0 && at < count )
        {
            int x = 6 + path[at][0], y = 134 + path[at][1];
            video_box( screen, x - 1, y - 1, 3, 3, i ? 0x90 + model_for( i ) * 8 : 0xe7 );
            if ( !i )
            {
                video_box( screen, x, y, 1, 1, bright );
            }
        }
    }
    if ( !cars_on || race->countdown <= 0 )
    {
        return;
    }
    int occupied[GRID_SIZE], used = 0;
    for ( int i = 1; i < numcars; ++i )
    {
        int x = name_x[i], y = name_y[i];
        int blocked = 0;
        for ( int j = 0; j < used; ++j )
        {
            blocked |= abs( occupied[j]-x ) < 44;
        }
        if ( x < 36 || x > 282 || y < 16 || y > 115 || blocked )
        {
            continue;
        }
        char name[24];
        snprintf( name, sizeof( name ), " %s %d ", drivers[i], place_of( race, i ) );
        label( screen, x - 2 * strlen( name ), y - 12, name );
        for ( int k = 0; k < 5; ++k )
        {
            video_box( screen, x - 4 + k, y - 6 + k, 9 - 2 * k, 1, 0x90 + model_for( i ) * 8 );
        }
        occupied[used++] = x;
    }
}
