// The index order follows the original ROLLER front_vga banks.
enum { EXIT_ART, HEAD_ART = 5, OPTION_ART = 14, ICON_ART = 24, CUP_ART = 32,
       TRACK_ART = 35, NAME_ART = 59, PIE_ART = 67, FONT_ART = 76, TABLE_ART = 112, ART_COUNT = 117 };
enum { HOME_PAGE, CAR_PAGE, TRACK_PAGE, DRIVER_PAGE, TYPE_PAGE, QUICK_PAGE, SOUND_PAGE };
static struct PanelSprite front_art[ART_COUNT];
static unsigned char desk[3][64000], front_pool[128000], conversion[256];
static SDL_Color desk_colors[3][256];
enum { QUIT_CHOICE = 9, START_CHOICE };
static int page, choice = START_CHOICE, editing, podium;
static char original_pilot[13];
static char pilot[13] = "PLAYER";
static const char *drivers[] = { "SAM", "JOLLY", "MAX", "JACK", "ROB", "DAVE", "MIKE", "BILL",
                                 "JOHN", "STEVE", "DAN", "TONY", "ALEX", "PAUL", "NICK", "JOE" };

// Render the selected original mesh with the software polygon rasterizer.
extern const unsigned char *garage_model( int model, float angle, int large );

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

static SDL_Surface *menu640;
static unsigned char *bank640, *results640;
static int menu_palette = -1;
static struct PanelSprite art640[ART_COUNT];

// Free the optional full-resolution interface independently of the race canvas.
static void release_menu640( void )
{
    if ( menu640 )
    {
        SDL_FreeSurface( menu640 );
        menu640 = NULL;
    }
    free( results640 );
    results640 = NULL;
    free( bank640 );
    bank640 = NULL;
}

// Load the original DOS menu only on demand. Older installations keep their 320-pixel menu.
static SDL_Surface *menu_target( SDL_Surface *fallback )
{
    static int attempted;
    if ( video_width < 640 )
    {
        return fallback;
    }
    if ( attempted )
    {
        return menu640 ? menu640 : fallback;
    }
    attempted = 1;
    FILE *f = fopen( "menu640.bin", "rb" );
    if ( !f )
    {
        return fallback;
    }
    fseek( f, 0, SEEK_END );
    long size = ftell( f );
    rewind( f );
    if ( size > 256004 && size <= 800000 )
    {
        bank640 = malloc( size );
    }
    int ok = bank640 && fread( bank640, 1, size, f ) == size && !memcmp( bank640, "PC64", 4 );
    fclose( f );
    long pos = 256004;
    for ( int i = 0; ok && i < ART_COUNT; ++i )
    {
        if ( pos + 4 > size )
        {
            ok = 0;
            break;
        }
        const unsigned char *p = bank640 + pos;
        int w = p[0] * 256 + p[1];
        int h = p[2] * 256 + p[3];
        pos += 4;
        if ( !w || !h || w > 510 || h > 510 || pos + w * h > size )
        {
            ok = 0;
            break;
        }
        art640[i] = (struct PanelSprite){ w, h, bank640 + pos };
        pos += w * h;
    }
    if ( ok && pos == size )
    {
        menu640 = SDL_CreateRGBSurface( 0, 640, 400, 8, 0, 0, 0, 0 );
    }
    if ( !menu640 )
    {
        release_menu640( );
        return fallback;
    }
    SDL_SetColors( menu640, desk_colors[0], 0, 256 );
    puts( "Menu artwork 640x400" );
    return menu640;
}

// Clip the original sprites, including the partially offscreen player icon.
static void draw_art_pixels( SDL_Surface *screen, int id, int x, int y, int ink )
{
    int scale = screen->w / 320;
    const struct PanelSprite *a = (scale == 2 ? art640 : front_art) + id;
    for ( int j = 0; j < a->h && y + j < screen->h; ++j )
    {
        unsigned char *dst = (unsigned char *)screen->pixels + (y+j) * screen->pitch;
        for ( int k = 0; k < a->w; ++k )
        {
            int c = a->data[j*a->w+k];
            if ( c && (unsigned)(x+k) < screen->w )
            {
                // FONT2 uses 0x8f for the replaceable ink. Preserve the edge shades.
                dst[x+k] = ink < 0 || (scale == 2 && ink != 0x70 && c != 0x8f) ? c : ink;
            }
        }
    }
}

// Convert menu layout positions to pixels before drawing the artwork.
static void stamp_art( SDL_Surface *screen, int id, int x, int y, int ink )
{
    int scale = screen->w / 320;
    draw_art_pixels( screen, id, x * scale, y * scale, ink );
}

// Render the original shaded characters into fixed-width HUD and menu cells.
static void native_text( SDL_Surface *screen, int x, int y, const char *text, int step, int height, int ink, int opaque )
{
    for ( ; *text && x < 640; ++text, x += step )
    {
        int c = *text;
        if ( c >= 'a' && c <= 'z' )
        {
            c -= 32;
        }
        int id = c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? 26 + c - '0' : -1;
        const struct PanelSprite *g = id >= 0 ? art640 + FONT_ART + id : NULL;
        int width = step - (step == 8 ? 1 : 2);
        for ( int j = 0; j < height; ++j )
        {
            if ( (unsigned)(y+j) >= 400 )
            {
                continue;
            }
            Uint8 *dst = (Uint8 *)screen->pixels + (y+j) * screen->pitch;
            const Uint8 *row = g ? g->data + (j*g->h/height) * g->w : NULL;
            for ( int i = 0; i < step; ++i )
            {
                if ( (unsigned)(x+i) >= 640 )
                {
                    continue;
                }
                int dot = 0;
                if ( row && i < width )
                {
                    dot = row[(2*i+1)*g->w/(2*width)];
                }
                else if ( (c == '.' && j >= height-2 && i >= 2 && i <= 3) ||
                          (c == '-' && j == height/2 && i > 0 && i < width) ||
                          ((c == '/' || c == '%') && i == (height-1-j)*width/height) ||
                          (c == '%' && ((i < 3 && j < 3) || (i >= width-3 && i < width && j >= height-3))) )
                {
                    dot = 0x8f;
                }
                if ( dot || opaque )
                {
                    dst[x+i] = dot == 0x8f ? ink : dot ? dot : dark;
                }
            }
        }
    }
}

// Use a hand-hinted five by seven alphabet when the menu fits in 320 pixels.
static void small_menu_text( SDL_Surface *screen, int x, int y, const char *text, int ink, int right )
{
    static const Uint8 shapes[][5] = {
        {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
        {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
        {65,127,65,0,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
        {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
        {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
        {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
        {3,4,120,4,3},{97,81,73,69,67},{62,81,73,69,62},{66,127,64,0,0},
        {98,81,73,73,70},{34,65,73,73,54},{24,20,18,127,16},{39,69,69,69,57},
        {60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30}
    };
    for ( int pass = right ? 0 : 1; pass < 2; ++pass )
    {
        for ( const char *p = text; *p; ++p )
        {
            int id = *p >= 'A' && *p <= 'Z' ? *p - 'A' : *p >= '0' && *p <= '9' ? *p - '0' + 26 : -1;
            int width = id < 0 || id == 8 || id == 27 ? 4 : 6;
            if ( pass && id >= 0 )
            {
                for ( int j = 0; j < 7; ++j )
                {
                    for ( int i = 0; i < width - 1; ++i )
                    {
                        if ( shapes[id][i] & (1<<j) )
                        {
                            ui_pixel( screen, x + i + 1, y + j + 1, 0x70 );
                            ui_pixel( screen, x + i, y + j, ink );
                        }
                    }
                }
            }
            x += pass ? width : -width;
        }
    }
}

// Use FONT2's letter and digit order with optional right alignment.
static void front_text( SDL_Surface *screen, int x, int y, const char *text, int ink, int right )
{
    if ( screen != menu640 )
    {
        small_menu_text( screen, x, y, text, ink, right );
        return;
    }
    const struct PanelSprite *font = art640 + FONT_ART;
    x *= 2;
    y *= 2;
    for ( int pass = right ? 0 : 1; pass < 2; ++pass )
    {
        for ( const char *p = text; *p; ++p )
        {
            int n = *p >= 'A' && *p <= 'Z' ? *p - 'A' : *p >= '0' && *p <= '9' ? 26 + *p - '0' : -1;
            int width = n < 0 ? 8 : font[n].w + 1;
            if ( pass && n >= 0 )
            {
                if ( ink == 0x8f )
                {
                    draw_art_pixels( screen, FONT_ART + n, x + 1, y + 1, 0x70 );
                }
                draw_art_pixels( screen, FONT_ART + n, x, y, ink );
            }
            x += pass ? width : -width;
        }
    }
}

// Draw an opaque DOS background with its own palette.
static void front_background( SDL_Surface *screen, int scene )
{
    const unsigned char *image = desk[scene];
    if ( screen == menu640 )
    {
        if ( scene && !results640 )
        {
            FILE *file = fopen( "results640.bin", "rb" );
            if ( file )
            {
                results640 = malloc( 512000 );
                if ( results640 && fread( results640, 1, 512000, file ) != 512000 )
                {
                    free( results640 );
                    results640 = NULL;
                }
                fclose( file );
            }
        }
        if ( scene && !results640 )
        {
            for ( int y = 0; y < 200; ++y )
            {
                Uint8 *row = (Uint8 *)screen->pixels + y * 2 * screen->pitch;
                for ( int x = 0; x < 320; ++x )
                {
                    row[x*2] = row[x*2+1] = image[y*320+x];
                }
                memcpy( row + screen->pitch, row, 640 );
            }
            return;
        }
        image = scene ? results640 + (scene-1) * 256000 : bank640 + 4;
    }
    for ( int y = 0; y < screen->h; ++y )
    {
        memcpy( (unsigned char *)screen->pixels + y * screen->pitch, image + y * screen->w, screen->w );
    }
}

// Draw a rotating plan of the actual TRK coordinates on the preview plane.
static void preview_course( SDL_Surface *screen, int id, float angle )
{
    static unsigned char path[MAX_SECTIONS][2];
    static short altitude[MAX_SECTIONS];
    int factor = screen->w / 320;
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
        float u = path[i%count][0] * 0.25f - 30, v = path[i%count][1] * 0.25f - 30;
        float z = u*s + v*c;
        float scale = factor * 2.45f / (1.0f-z*0.006f);
        int x = 207 * factor + (int)( (u*c-v*s)*scale );
        int y = 89 * factor + (int)( (z*0.48f-altitude[i%count]*0.125f) * scale );
        int steps = abs( x-x0 ) + abs( y-y0 ) + 1;
        for ( int j = 0; i && j < steps; ++j )
        {
            int a = x0 + (x-x0) * j / steps, b = y0 + (y-y0) * j / steps;
            if ( a >= 91 * factor && a < 316 * factor && b >= 26 * factor && b < 152 * factor )
            {
                pixel_box( screen, a - factor, b, 5 * factor, 4 * factor, 0x70 );
                pixel_box( screen, a - factor, b, 4 * factor, 2 * factor, 0x87 );
                pixel_box( screen, a, b, factor, factor, 0x8f );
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
    int large = screen == menu640;
    int width = large ? 320 : 176;
    int height = large ? 200 : 112;
    const unsigned char *image = garage_model( model, angle, large );
    if ( image )
    {
        for ( int y = 0; y < height; ++y )
        {
            unsigned char *dst = (unsigned char *)screen->pixels + (y+(large ? 94 : 41)) * screen->pitch + (large ? 218 : 101);
            for ( int x = 0; x < width; ++x )
            {
                int pixel = image[y*width+x];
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
    static const char *rows[] = { "CAR", "TRACK", "RACE SETUP", "DRIVER", "GAME TYPE", "LAP RECORDS", "SOUND", "GFX DETAIL", "AMIGA SETTINGS", "QUIT", "START" };
    static const int icons[] = { 0,1,8,3,4,9,5,2,2,7,7 };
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
    int spacing = page ? 11 : 9;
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
            int scale = screen->w / 320;
            pixel_box( screen, 3 * scale, (32 + spacing * i) * scale, 5 * scale, 6 * scale, 0xe7 );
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
    int spacing = page ? 11 : 9;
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
            return SDLK_g;
        case 8:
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
    front_text( screen, 98, podium ? 9 : 3, podium ? "RACE WINNER" : "RACE RESULTS", 0x8f, 0 );
    for ( int i = 0; i < numcars; ++i )
    {
        int rank = place_of( race, i );
        if ( podium && rank > 3 )
        {
            continue;
        }
        int y = podium ? 124 + (rank-1) * 17 : 25 + (rank-1) * 11;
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
    label( screen, 64, podium ? 193 : 13, " ENTER NEXT VIEW   SPACE CONTINUE   F10 MENU " );
}


extern int name_x[GRID_SIZE], name_y[GRID_SIZE];

static unsigned char map_path[MAX_SECTIONS][2];
static int map_track, map_sections, map_top, map_bottom, map_pixels;
static struct MapDot
{
    Uint8 x, y, ink;
} map_dots[64*64];

// Rasterize the outline once, preserving the original order of dark and bright strokes.
static void prepare_map( void )
{
    if ( map_track == track_number )
    {
        return;
    }
    static Uint8 mask[64][64];
    memset( mask, 0, sizeof( mask ) );
    map_track = track_number;
    map_sections = track_outline( track_number, map_path );
    map_pixels = 0;
    map_top = 200;
    map_bottom = 0;
    for ( int i = 0; i < map_sections; ++i )
    {
        int next = (i+1) % map_sections;
        int dx = map_path[next][0] - map_path[i][0];
        int dy = map_path[next][1] - map_path[i][1];
        int steps = abs( dx ) + abs( dy ) + 1;
        for ( int j = 0; j < steps; ++j )
        {
            int x = map_path[i][0] + dx * j / steps;
            int y = map_path[i][1] + dy * j / steps;
            mask[y+1][x] = mask[y+1][x+1] = mask[y][x+1] = 1;
            mask[y][x] = 2;
        }
    }
    for ( int y = 0; y < 64; ++y )
    {
        for ( int x = 0; x < 64; ++x )
        {
            if ( mask[y][x] )
            {
                struct MapDot *dot = &map_dots[map_pixels++];
                dot->x = 6 + x;
                dot->y = 134 + y;
                dot->ink = mask[y][x];
                if ( dot->y - 1 < map_top )
                {
                    map_top = dot->y - 1;
                }
                map_bottom = dot->y;
            }
        }
    }
}

// Update only the map rows where markers were added, moved or removed.
static int sprite_map( SDL_Surface *screen, const struct Race *race )
{
    static Uint8 background[60][64];
    static Uint8 old[GRID_SIZE][3];
    Uint8 next[GRID_SIZE][3] = { 0 };
    if ( sprite_reset )
    {
        memset( background, 1, sizeof( background ) );
        for ( int i = 0; i < map_pixels; ++i )
        {
            const struct MapDot *dot = &map_dots[i];
            background[dot->y-134][dot->x-4] = dot->ink == 2 ? bright : dark;
        }
    }
    for ( int i = 0; i < numcars; ++i )
    {
        int at = (int)( i ? race->positions[i-1] : course_position( lap_distance( race->distance ) ) );
        if ( at >= 0 && at < map_sections )
        {
            next[i][0] = 6 + map_path[at][0];
            next[i][1] = 134 + map_path[at][1];
            next[i][2] = i ? 0x90 + model_for( i ) * 8 : 0xe7;
        }
    }
    if ( !sprite_reset && !memcmp( old, next, sizeof( next ) ) )
    {
        return 0;
    }
    if ( sprite_reset )
    {
        for ( int y = 0; y < 60; ++y )
        {
            memcpy( ui_line( screen, 134 + y ) + 4, background[y], 64 );
        }
    }
    else
    {
        for ( int i = 0; i < GRID_SIZE; ++i )
        {
            if ( old[i][0] )
            {
                int x = old[i][0] - 1;
                for ( int y = old[i][1] - 1; y <= old[i][1] + 1; ++y )
                {
                    memcpy( ui_line( screen, y ) + x, &background[y-134][x-4], 3 );
                }
            }
        }
    }
    memcpy( old, next, sizeof( old ) );
    for ( int i = numcars - 1; i >= 0; --i )
    {
        int x = next[i][0];
        int y = next[i][1];
        if ( x )
        {
            video_box( screen, x - 1, y - 1, 3, 3, next[i][2] );
            if ( !i )
            {
                ui_line( screen, y )[x] = bright;
            }
        }
    }
    return 1;
}

// Blit the cached circuit and mark the current positions of the competitors.
static void circuit_hud( SDL_Surface *screen, const struct Race *race, int cars_on )
{
    prepare_map( );
    if ( !map_sections )
    {
        return;
    }
    for ( int i = 0; i < map_pixels; ++i )
    {
        const struct MapDot *dot = &map_dots[i];
        Uint8 color = dot->ink == 2 ? bright : dark;
        if ( screen->w == 320 )
        {
            ui_line( screen, dot->y )[dot->x] = color;
        }
        else
        {
            ui_pixel( screen, dot->x, dot->y, color );
        }
    }
    for ( int i = numcars - 1; i >= 0; --i )
    {
        int at = (int)( i ? race->positions[i-1] : course_position( lap_distance( race->distance ) ) );
        if ( at >= 0 && at < map_sections )
        {
            int x = 6 + map_path[at][0], y = 134 + map_path[at][1];
            video_box( screen, x - 1, y - 1, 3, 3, i ? 0x90 + model_for( i ) * 8 : 0xe7 );
            if ( !i )
            {
                video_box( screen, x, y, 1, 1, bright );
            }
        }
    }
    if ( race->countdown || !cars_on || !name_mode || name_mode == 2 )
    {
        return;
    }
    int occupied[GRID_SIZE], used = 0;
    for ( int i = 1; i < numcars; ++i )
    {
        int x = name_x[i], y = name_y[i];
        if ( aga_crop && aga_zoom && x >= 0 )
        {
            x = 160 + (x-160) * 2;
            y = 100 + (y-100) * 2;
        }
        if ( gpu_active && race_scale < 8 && x >= 0 )
        {
            x = 160 + (x-160) * race_scale / 8;
            y = 100 + (y-100) * race_scale / 8;
        }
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
