// Follow the order of the DOS pause screen, including the final Done item.
static const int detail_rows[] = {
    CORRECT_ROW, NAMES_ROW, BUILDINGS_ROW, GLASS_ROW, HORIZON_ROW, BODY_ROW, WALL_TEX_ROW,
    LAND_TEX_ROW, BUILD_TEX_ROW, ROAD_ROW, SHADOW_ROW, CLOUD_ROW, PANEL_ROW, RANGE_ROW, VIEW_ROW, SIZE_ROW
};
enum { DETAIL_DONE = sizeof( detail_rows ) / sizeof( detail_rows[0] ) };
enum { PAUSE_MAIN = 1, PAUSE_SOUND, PAUSE_KEYS, PAUSE_EXIT };
static int pause_page, pause_row, sound_row;

// Draw a single line with the original menu glyphs fitted to the ten-pixel DOS spacing.
static void detail_text( SDL_Surface *screen, int x, int y, const char *s, int right, int ink )
{
    if ( screen->w == 640 )
    {
        native_text( screen, 2 * x - (right ? (int)strlen( s ) * 12 : 0), 2 * y, s, 12, 15, ink, 0 );
        return;
    }
    if ( right )
    {
        for ( const char *p = s; *p; ++p )
        {
            x -= *p == 'I' || *p == '1' || *p == ' ' ? 4 : 8;
        }
    }
    for ( ; *s; x += *s == 'I' || *s == '1' || *s == ' ' ? 4 : 8, ++s )
    {
        int n = *s >= 'A' && *s <= 'Z' ? *s - 'A' : *s >= '0' && *s <= '9' ? 26 + *s - '0' : -1;
        if ( n < 0 )
        {
            if ( *s == '.' )
            {
                video_box( screen, x + 1, y + 6, 2, 2, ink );
            }
            if ( *s == '%' )
            {
                video_box( screen, x, y, 2, 2, ink );
                video_box( screen, x + 4, y + 5, 2, 2, ink );
                for ( int i = 0; i < 6; ++i )
                {
                    video_box( screen, x + 5 - i, y + i, 1, 1, ink );
                }
            }
            continue;
        }
        const struct PanelSprite *g = &menu_font[n];
        for ( int j = 0; j < g->h && j < 9; ++j )
        {
            Uint8 *dst = (Uint8 *)screen->pixels + (y+j) * screen->pitch + x;
            for ( int i = 0; i < 7; ++i )
            {
                int column = g->w > 9 ? 1 + i * (g->w-2) / 7 : i + 1;
                if ( column < g->w && g->data[j*g->w+column] == 0x8f )
                {
                    dst[i] = ink;
                }
            }
        }
    }
}

// Paint the sixteen graphical controls separately from the native Amiga options.
static void draw_detail( SDL_Surface *screen, const struct VideoPanel *panel )
{
    video_box( screen, 8, 3, 304, 195, dark );
    game_title( screen, 7, "GRAPHICAL DETAIL", 0 );
    for ( int i = 0; i <= DETAIL_DONE; ++i )
    {
        int y = 24 + i * 10;
        int selected = i == panel->selection;
        int ink = selected ? bright : 0x8b;
        if ( selected )
        {
            video_box( screen, 12, y - 1, 296, 10, 0x91 );
            video_box( screen, 12, y - 1, 3, 10, 0xe7 );
        }
        if ( i == DETAIL_DONE )
        {
            detail_text( screen, 146, y, "DONE", 0, ink );
            break;
        }
        int id = detail_rows[i];
        const struct VideoRow *item = video_rows + id;
        int n = panel->draft.value[id];
        const char *value = item->last == 1 ? (n ? "ON" : "OFF") : item->names[n];
        if ( id == CORRECT_ROW && gpu_active )
        {
            value = "ON GPU";
        }
        detail_text( screen, 184, y, id == SIZE_ROW ? "DISPLAY" : item->name, 1, ink );
        detail_text( screen, 194, y, value, 0, ink );
    }
}

// Stage one original setting. Done applies all changes through the normal SDL mode switch.
static SDLKey detail_key( struct VideoPanel *panel, SDLKey key )
{
    int enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;
    if ( key == SDLK_ESCAPE || key == SDLK_F10 )
    {
        return key;
    }
    if ( key == SDLK_UP || key == SDLK_DOWN )
    {
        panel->selection = (panel->selection+DETAIL_DONE+1+(key == SDLK_UP ? -1 : 1)) % (DETAIL_DONE+1);
    }
    else if ( panel->selection == DETAIL_DONE )
    {
        return enter || key == SDLK_SPACE ? SDLK_RETURN : SDLK_UNKNOWN;
    }
    else if ( enter || key == SDLK_SPACE || key == SDLK_LEFT || key == SDLK_RIGHT )
    {
        int id = detail_rows[panel->selection];
        int *v = panel->draft.value;
        int count = video_rows[id].last + 1;
        if ( id != CORRECT_ROW || !gpu_active )
        {
            v[id] = (v[id]+count+(key == SDLK_LEFT ? -1 : 1)) % count;
        }
    }
    return SDLK_UNKNOWN;
}

// Show the pause menu over the suspended race with independent audio and exit pages.
static void draw_pause( SDL_Surface *screen, const struct RaceMenu *m )
{
    static const char *items[] = { "CONTINUE", "QUIT RACE", "SOUND", "CONTROLS", "GRAPHICAL DETAIL",
                                   "AMIGA SETTINGS", "EXIT TO WORKBENCH" };
    video_box( screen, 42, 17, 236, 166, dark );
    game_title( screen, 26, "CONFIGURATION", 0 );
    if ( pause_page == PAUSE_EXIT )
    {
        game_title( screen, 80, "PRESS Y TO QUIT", 0 );
        game_title( screen, 110, "ESC TO CANCEL", 0 );
        return;
    }
    if ( pause_page == PAUSE_KEYS )
    {
        game_title( screen, 53, "ARROWS DRIVE", 0 );
        game_title( screen, 71, "Q E GEARS", 0 );
        game_title( screen, 89, "F3 CAMERA", 0 );
        game_title( screen, 107, "BACKSPACE RESCUE", 0 );
        game_title( screen, 130, manual ? "GEARS MANUAL" : "GEARS AUTO", 0 );
        label( screen, 82, 162, " LEFT RIGHT CHANGE   ENTER RETURN " );
        return;
    }
    int sound = pause_page == PAUSE_SOUND;
    for ( int i = 0; i < (sound ? 3 : 7); ++i )
    {
        int y = 50 + 16 * i;
        if ( i == (sound ? sound_row : pause_row) )
        {
            video_box( screen, 48, y - 2, 224, 15, 0x91 );
            video_box( screen, 48, y - 2, 4, 15, 0xe7 );
        }
        char line[40];
        if ( sound )
        {
            snprintf( line, sizeof( line ), "%s %d", !i ? "MUSIC" : i == 1 ? "EFFECTS" : "MUSIC LEVEL",
                      !i ? m->music : 25 * (i == 1 ? m->effects : m->score) );
        }
        game_title( screen, y, sound ? line : items[i], 0 );
    }
    label( screen, 89, 169, sound ? " LEFT RIGHT CHANGE   ENTER SAVE " : " ENTER SELECT   ESC CONTINUE " );
}

// Route keyboard, mouse and pad events while leaving the paused simulation intact.
static SDLKey pause_key( struct RaceMenu *m, SDLKey key, int *running )
{
    int enter = key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE;
    if ( pause_page == PAUSE_EXIT )
    {
        if ( key == SDLK_y )
        {
            *running = 0;
        }
        pause_page = PAUSE_MAIN;
        return SDLK_UNKNOWN;
    }
    if ( pause_page == PAUSE_SOUND || pause_page == PAUSE_KEYS )
    {
        if ( enter || key == SDLK_ESCAPE || key == SDLK_F10 )
        {
            if ( enter && pause_page == PAUSE_SOUND )
            {
                music_enabled = m->music;
                effects_level = m->effects;
                music_level = m->score;
            }
            pause_page = PAUSE_MAIN;
        }
        else if ( key == SDLK_LEFT || key == SDLK_RIGHT )
        {
            if ( pause_page == PAUSE_KEYS )
            {
                manual ^= 1;
            }
            else
            {
                m->row = 5 + sound_row;
                menu_input( m, key );
                m->row = 0;
            }
        }
        else if ( key == SDLK_UP || key == SDLK_DOWN )
        {
            sound_row = (sound_row+(key == SDLK_UP ? 2 : 1)) % 3;
        }
        return SDLK_UNKNOWN;
    }
    if ( key == SDLK_UP || key == SDLK_DOWN )
    {
        pause_row = (pause_row+(key == SDLK_UP ? 6 : 1)) % 7;
    }
    if ( enter )
    {
        switch ( pause_row )
        {
            case 0:
                return SDLK_ESCAPE;
            case 1:
                return SDLK_END;
            case 2:
                m->music = music_enabled;
                m->effects = effects_level;
                m->score = music_level;
                sound_row = 0;
                pause_page = PAUSE_SOUND;
                break;
            case 3:
                pause_page = PAUSE_KEYS;
                break;
            case 4:
                return SDLK_g;
            case 5:
                return SDLK_s;
            case 6:
                pause_page = PAUSE_EXIT;
                break;
        }
    }
    if ( key == SDLK_ESCAPE || key == SDLK_F10 || key == SDLK_g || key == SDLK_s )
    {
        return key;
    }
    return SDLK_UNKNOWN;
}
