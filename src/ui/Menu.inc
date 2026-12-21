static const char *models[] = {
    "AUTO ARIEL", "DESILVA", "PULSE", "GLOBAL", "MILLION PLUS", "MISSION", "ZIZIN", "REISE WAGON"
};

static int saved_options = 63;

struct RaceMenu
{
    int open, row, track, model, grid, mode, quality, music, effects, score;
};

// Center a string drawn with the original indexed DOS fonts.
static void game_title( SDL_Surface *screen, int y, const char *text, int large )
{
    const struct PanelSprite *font = large ? title_font : menu_font;
    int space = large ? 14 : 8;
    int width = 0;
    for ( const char *p = text; *p; ++p )
    {
        int i = *p >= 'A' ? *p - 'A' : *p - '0' + 26;
        width += *p == ' ' ? space : font[i].w;
    }
    int x = (320-width) / 2;
    for ( ; *text; ++text )
    {
        if ( *text == ' ' )
        {
            x += space;
            continue;
        }
        int i = *text >= 'A' ? *text - 'A' : *text - '0' + 26;
        const struct PanelSprite *glyph = font + i;
        for ( int row = 0; row < glyph->h; ++row )
        {
            unsigned char *dst = (unsigned char *)screen->pixels + (y+row)*screen->pitch;
            for ( int col = 0; col < glyph->w; ++col )
            {
                unsigned char c = glyph->data[row*glyph->w+col];
                if ( c && x + col >= 0 && x + col < 320 )
                {
                    dst[x+col] = c;
                }
            }
        }
        x += glyph->w;
    }
}

// Show the retail title periodically, leaving frame stepping unobstructed.
static void attract_title( SDL_Surface *screen, int frame )
{
    int phase = frame % 432;
    if ( phase >= 8 && phase <= 224 )
    {
        game_title( screen, 84, "FATAL RACING", 1 );
        game_title( screen, 116, "ENTER TO PLAY", 0 );
    }
    label( screen, 125, 190, " F10 RACE SETUP " );
}

// Update pending choices without changing the race until Enter.
static int menu_input( struct RaceMenu *menu, SDLKey key )
{
    if ( key == SDLK_UP || key == SDLK_DOWN )
    {
        menu->row = (menu->row + (key == SDLK_UP ? 7 : 1)) % 8;
    }
    if ( key == SDLK_LEFT || key == SDLK_RIGHT )
    {
        int direction = key == SDLK_RIGHT ? 1 : -1;
        switch ( menu->row )
        {
            case 0:
#ifdef WHIPLASH_DEMO
                menu->track = FIRST_TRACK;
#else
                menu->track = (menu->track+direction+23) % 24 + 1;
#endif
                break;
            case 1:
                menu->model = (menu->model+direction+MODELS) % MODELS;
                break;
            case 2:
                if ( menu->mode == MODE_COUNT || menu->mode == 4 )
                {
                    break;
                }
                if ( direction > 0 )
                {
                    menu->grid = menu->grid == 2 ? 5 : menu->grid == 5 ? 8 : menu->grid == 8 ? 16 : 2;
                }
                else
                {
                    menu->grid = menu->grid == 2 ? 16 : menu->grid == 5 ? 2 : menu->grid == 16 ? 8 : 5;
                }
                break;
            case 3:
                menu->mode = (menu->mode+direction+MODE_COUNT+1) % (MODE_COUNT+1);
                break;
            case 4:
                menu->quality = (menu->quality+direction+5) % 5;
                break;
            case 6:
                menu->effects = (menu->effects+direction+5) % 5;
                break;
            case 7:
                menu->score = (menu->score+direction+5) % 5;
                break;
            case 5:
                menu->music ^= 1;
                break;
        }
    }
    return key == SDLK_RETURN || key == SDLK_KP_ENTER;
}

#include "Preview.inc"

// Draw the quick race panel over the last rendered scene.
static void race_menu( SDL_Surface *screen, const struct RaceMenu *menu )
{
    for ( int y = 6; y < 195; ++y )
    {
        unsigned char *dst = (unsigned char *)screen->pixels + y * screen->pitch;
        memset( dst + 9, y == 6 || y == 194 ? 0xe7 : 0x70, 302 );
        int top = 69 + 13 * menu->row;
        if ( y >= top && y < top + 13 )
        {
            memset( dst + 22, 0x91, 276 );
            memset( dst + 22, 0xe7, 4 );
            memset( dst + 294, 0xe7, 4 );
        }
    }
    int id = menu->mode >= 1 && menu->mode <= 3 && menu->mode != MODE_COUNT ?
             (menu->mode-1)*8 + 1 : menu->track;
    if ( menu->mode != 4 )
    {
        circuit_preview( screen, id );
        team_preview( screen, menu->model, 160, 30 );
    }
    game_title( screen, 13, "RACE SETUP", 0 );
    if ( menu->row == 1 && menu->mode != 4 )
    {
        team_preview( screen, (menu->model+7)%8, 102, 30 );
        team_preview( screen, (menu->model+1)%8, 218, 30 );
    }
    if ( menu->mode == MODE_COUNT && records.best[id-1] )
    {
        unsigned best = records.best[id-1];
        char record[40];
        snprintf( record, sizeof( record ), " RECORD %u.%03u %s ", best / 1000, best % 1000, models[records.model[id-1]] );
        label( screen, 84, 57, record );
    }
    static const char *modes[] = { RACE_LABEL, "CUP 1", "CUP 2", "CUP 3", "RESUME CUP" };
    static const char *quality[] = { "FULL", "SHORT", "DOUBLE", "DOUBLE SHORT", "SPRINT" };
    char line[48];
    if ( menu->mode && menu->mode != MODE_COUNT )
    {
        game_title( screen, 71, menu->mode == 4 ? "SAVED FIELD" : "EIGHT ROUNDS", 0 );
    }
    else
    {
        snprintf( line, sizeof( line ), "TRACK  %02d", menu->track );
        game_title( screen, 71, line, 0 );
    }
    snprintf( line, sizeof( line ), "TEAM  %s", models[menu->model] );
    game_title( screen, 84, menu->mode == 4 ? "SAVED TEAM" : line, 0 );
    snprintf( line, sizeof( line ), "GRID  %d CARS", menu->grid );
    game_title( screen, 97, menu->mode == MODE_COUNT ? "SOLO" : menu->mode == 4 ? "SAVED GRID" : line, 0 );
    game_title( screen, 110, menu->mode == MODE_COUNT ? "TIME TRIAL" : modes[menu->mode], 0 );
    game_title( screen, 123, quality[menu->quality], 0 );
    game_title( screen, 136, menu->music ? "MUSIC ON" : "MUSIC OFF", 0 );
    snprintf( line, sizeof( line ), "EFFECTS  %d", menu->effects * 25 );
    game_title( screen, 149, line, 0 );
    snprintf( line, sizeof( line ), "MUSIC LEVEL  %d", menu->score * 25 );
    game_title( screen, 162, line, 0 );
    label( screen, 26, 181, " S OR YELLOW VIDEO   TAB RECORDS   ENTER START   ESC BACK " );
}

// Apply one of the four standard combinations or the shorter Sprint view.
static void set_quality( int quality )
{
    half_rows = quality >= 2;
    short_view = quality == 4 ? 2 : quality & 1;
}

// Read a validated menu snapshot without resuming a cup implicitly.
static void load_settings( void )
{
    unsigned v[9] = { 0 };
    const char *path = tour_check ? "qaTour.cfg" : "Tour.cfg";
    int current = get_record( path, v, sizeof( v ) ) && v[0] == 2 && v[7] <= 4 && v[8] <= 4;
    int legacy = !current && get_record( path, v, sizeof( unsigned ) * 7 ) && v[0] == 1;
    if ( (current || legacy) && v[1] < MODELS &&
         (v[2] == 1 || valid_grid( v[2] )) && v[3] <= 4 && v[4] <= 1 && v[5] < 64 && v[6] <= 1 )
    {
        selected_model = v[1];
        numcars = v[2];
        set_quality( v[3] );
        music_enabled = v[4];
        saved_options = v[5];
        roof_uv = v[6];
        if ( current )
        {
            effects_level = v[7];
            music_level = v[8];
        }
    }
}

// Store graphics, team, opponents and sound for the next desktop launch.
static int save_settings( int options )
{
    unsigned v[] = { 2, selected_model, numcars, half_rows * 2 + short_view, music_enabled,
                     options, roof_uv, effects_level, music_level };
    return put_record( tour_check ? "qaTour.cfg" : "Tour.cfg", v, sizeof( v ) );
}

// Prepare a whole cup or restore the next unplayed round.
static int apply_menu( struct RaceMenu *menu )
{
    struct Cup state = { 0 };
    int id = menu->track;
    if ( menu->mode && menu->mode != MODE_COUNT )
    {
        state = read_cup( tour_check ? "qaTourA.sav" : "TourA.sav", tour_check ? "qaTourB.sav" : "TourB.sav" );
        if ( menu->mode == 4 )
        {
            if ( !state.series || state.round >= 8 )
            {
                message( "NO UNFINISHED CUP" );
                return 0;
            }
        }
        else
        {
            state = (struct Cup){ state.generation, menu->mode, 0, menu->model, menu->grid, { 0 } };
        }
        id = (state.series-1) * 8 + state.round + 1;
    }
    if ( id != track_number && !change_track( id ) )
    {
        message( track_error );
        return 0;
    }
    playback = 0;
    cup = state;
    selected_model = state.series ? state.model : menu->model;
    numcars = menu->mode == MODE_COUNT ? 1 : state.series ? state.grid : menu->grid;
    set_quality( menu->quality );
    music_enabled = menu->music;
    effects_level = menu->effects;
    music_level = menu->score;
    menu->open = 0;
    return 1;
}

// Draw the complete driver order and consolidated team scores at the finish.
static void standings( SDL_Surface *screen )
{
    char line[64];
    unsigned teams[8] = { 0 };
    for ( int y = 12; y <= 188; ++y )
    {
        unsigned char *dst = (unsigned char *)screen->pixels + y * screen->pitch;
        memset( dst + 8, y == 12 || y == 188 ? 0xe7 : 0x70, 304 );
        if ( y >= 32 && y < 168 )
        {
            dst[174] = 0x91;
        }
    }
    snprintf( line, sizeof( line ), " CUP %u  ROUND %u OF 8 ", cup.series, cup.round );
    label( screen, 100, 19, line );
    for ( int i = 0; i < numcars; ++i )
    {
        int team = model_for( i );
        teams[team] += cup.score[i];
        int rank = standing( &cup, i );
        snprintf( line, sizeof( line ), " %2d %s%02d %-12s %3u ", rank, i ? "CAR" : "YOU", i+1, models[team], cup.score[i] );
        label( screen, 12, 31 + 8 * rank, line );
    }
    label( screen, 200, 39, " TEAM POINTS " );
    for ( int i = 0; i < 8; ++i )
    {
        snprintf( line, sizeof( line ), " %-12s %3u ", models[i], teams[i] );
        label( screen, 200, 50 + 11 * i, line );
    }
    label( screen, 80, 174, cup.round == 8 ? " CUP COMPLETE   F10 MENU " : " SPACE NEXT   F10 MENU " );
    if ( !saved_round )
    {
        label( screen, 80, 182, " SAVE FAILED   K RETRY " );
    }
}
