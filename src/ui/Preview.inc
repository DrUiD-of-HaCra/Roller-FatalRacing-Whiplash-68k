// Draw each segment once the driver has selected a circuit.
static void circuit_preview( SDL_Surface *screen, int id )
{
    static unsigned char points[MAX_SECTIONS][2];
    static int cached, count;
    if ( id != cached )
    {
        cached = id;
        count = track_outline( id, points );
    }
    for ( int i = 0; i < count; ++i )
    {
        int next = i + 1 == count ? 0 : i + 1;
        int dx = points[next][0] - points[i][0];
        int dy = points[next][1] - points[i][1];
        int steps = abs( dx ) + abs( dy ) + 1;
        for ( int j = 0; j < steps; ++j )
        {
            int x = 14 + points[i][0] + dx * j / steps;
            int y = 9 + points[i][1] + dy * j / steps;
            unsigned char *pixel = (unsigned char *)screen->pixels + y * screen->pitch + x;
            *pixel = i < 4 ? 0x91 : 0xe7;
            pixel[1] = *pixel;
        }
    }
}

// Blit the selected vehicle from the PC interface atlas.
static void team_preview( SDL_Surface *screen, int model, int center, int top )
{
    const struct PanelSprite *icon = car_icons + model;
    for ( int y = 0; y < icon->h && top + y < 200; ++y )
    {
        unsigned char *dst = (unsigned char *)screen->pixels + (top+y)*screen->pitch;
        for ( int x = 0; x < icon->w; ++x )
        {
            int column = center - icon->w / 2 + x;
            unsigned c = icon->data[y*icon->w+x];
            if ( c && (unsigned)column < 320 )
            {
                dst[column] = c;
            }
        }
    }
}

// Show saved solo records from the current installation without starting a race.
static void record_board( SDL_Surface *screen )
{
    for ( int y = 8; y < 193; ++y )
    {
        unsigned char *dst = (unsigned char *)screen->pixels + y * screen->pitch;
        memset( dst + 9, y == 8 || y == 192 ? 0xe7 : 0x70, 302 );
    }
    game_title( screen, 16, "LAP RECORDS", 0 );
    for ( int id = FIRST_TRACK; id <= LAST_TRACK; ++id )
    {
        int i = id - 1;
        int x = 14 + (i/12) * 148;
        int y = 37 + (i%12) * 11;
        unsigned time = records.best[i];
        char row[48];
        if ( time )
        {
            snprintf( row, sizeof( row ), " %02d   %u.%03u   %s ", id, time / 1000, time % 1000, models[records.model[i]] );
        }
        else
        {
            snprintf( row, sizeof( row ), " %02d   --.--- ", id );
        }
        label( screen, x, y, row );
    }
    label( screen, 85, 177, " TAB OR BLUE   BACK TO SETUP " );
}
