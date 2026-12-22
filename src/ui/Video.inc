// Store option indices so files cannot supply arbitrary dimensions or texture sizes.
enum
{
    SIZE_ROW, FULLSCREEN_ROW, QUALITY_ROW, DEPTH_ROW, LAND_ROW, UV_ROW, ROOF_ROW, CLOUD_ROW, RENDERER_ROW, FPS_ROW,
    LEFT_ROW, RIGHT_ROW, ROAD_ROW, CARS_ROW, BODY_ROW, OBJECT_ROW, RANGE_ROW, DISTANCE_ROW, SCENERY_ROW,
    MODEL_ROW, FAR_ROW, MIP_ROW, ALL_ROW, BG_ROW, WALL_ROW, TRACK_ROW, CAR_ROW, PROFILE_ROW,
    CORRECT_ROW, NAMES_ROW, BUILDINGS_ROW, GLASS_ROW, HORIZON_ROW, WALL_TEX_ROW, LAND_TEX_ROW,
    BUILD_TEX_ROW, SHADOW_ROW, PANEL_ROW, VIEW_ROW, VIDEO_ROWS
};
struct VideoSettings
{
    unsigned version;
    int value[VIDEO_ROWS];
};
struct VideoPanel
{
    int open, row, mouse, x, y, drag, selection;
    struct VideoSettings draft;
};
static const int widths[] = { 320, 640, 800 };
static const int heights[] = { 200, 400, 600 };
static const int view_range[] = { 12, 16, 24, 0, 32 };
static const int car_range[] = { 12, 16, 24, 32, 0 };
static const int lod_range[] = { 6, 8, 10, 12, 16, 24, 32 };
static const struct VideoRow
{
    const char *name;
    int last;
    const char *names[9];
} video_rows[] = {
    { "RESOLUTION", 2, { "320X200", "640X400", "800X600" } },
    { "FULLSCREEN", 1 },
    { "VIEW PRESET", 4, { "FULL", "SHORT", "DOUBLE", "DBL SHORT", "SPRINT" } },
    { "DEPTH BUFFER", 2, { "Z32", "OFF", "HYBRID" } },
    { "TERRAIN", 4, { "AUTO", "ROWS", "COLUMNS", "ADAPTIVE", "FRONT" } },
    { "LIGHT TERRAIN UV", 1 },
    { "ROOF UV", 1 },
    { "CLOUDS", 1 },
    { "RENDERER", 2, { "AUTO", "SOFTWARE", "OPENGL" } },
    { "SHOW FPS", 1 },
    { "LEFT WALLS", 1 },
    { "RIGHT WALLS", 1 },
    { "ROAD TEXTURES", 1 },
    { "CARS", 1 },
    { "CAR TEXTURES", 1 },
    { "MASTER SCENERY", 1 },
    { "LOOK AHEAD", 4, { "12", "16", "24", "UNRESTRICTED", "32" } },
    { "CAR DISTANCE", 4, { "12K", "16K", "24K", "32K", "AUTO" } },
    { "SCENERY SECTIONS", 3, { "12", "16", "24", "AUTO" } },
    { "DISTANT CARS", 4, { "FULL", "SIMPLE", "SPRITE", "CHAIN", "MESH25" } },
    { "LOD DISTANCE", 6, { "6K", "8K", "10K", "12K", "16K", "24K", "32K" } },
    { "MIP DEPTH", 7, { "OFF", "1", "2", "3", "4", "5", "6", "7" } },
    { "ALL TEXTURES", 7 },
    { "BACKGROUND", 7 },
    { "WALLS", 7 },
    { "ROAD", 7 },
    { "CARS", 6 },
    { "PROFILER", 1 },
    { "PERSPECTIVE CORRECTION", 1 },
    { "NAMES", 3, { "OFF", "ON", "PLAYERS ONLY", "OPPONENTS ONLY" } },
    { "BUILDINGS", 1 },
    { "GLASS WALLS", 1 },
    { "HORIZON", 1 },
    { "WALL TEXTURES", 1 },
    { "GROUND TEXTURES", 1 },
    { "BUILDING TEXTURES", 1 },
    { "SHADOWS", 1 },
    { "PANEL", 2, { "OFF", "RESTRICTED", "ON" } },
    { "SCREEN SIZE", 4, { "50%", "62.5%", "75%", "87.5%", "100%" } }
};

// Convert the renderer's units back to a discrete slider position.
static int video_index( int value, const int *values, int count )
{
    for ( int i = 0; i < count; ++i )
    {
        if ( values[i] == value )
        {
            return i;
        }
    }
    return 0;
}

// Derive the global slider from all four individual texture caps.
static int common_cap( const int *v )
{
    int cap = v[BG_ROW];
    return v[WALL_ROW] == cap && v[TRACK_ROW] == cap && v[CAR_ROW] == (cap > 6 ? 6 : cap) ? cap : -1;
}

// Start from live settings, including any keyboard shortcuts used since startup.
static struct VideoSettings video_snapshot( SDL_Surface *screen, int quality, int options )
{
    struct VideoSettings state = { 4 };
    int *v = state.value;
    v[SIZE_ROW] = video_index( video_width, widths, 3 );
    v[FULLSCREEN_ROW] = !!(screen->flags&SDL_FULLSCREEN);
    v[QUALITY_ROW] = quality;
    v[DEPTH_ROW] = z_mode;
    v[LAND_ROW] = limits.terrain_mode;
    v[UV_ROW] = limits.light_uv;
    v[ROOF_ROW] = roof_uv;
    v[CLOUD_ROW] = !limits.hide_clouds;
    v[RENDERER_ROW] = requested_gl + 1;
    v[CORRECT_ROW] = !limits.affine;
    v[NAMES_ROW] = name_mode;
    v[BUILDINGS_ROW] = !limits.hide_buildings;
    v[GLASS_ROW] = !limits.hide_glass;
    v[HORIZON_ROW] = !limits.hide_horizon;
    v[WALL_TEX_ROW] = !limits.flat_walls;
    v[LAND_TEX_ROW] = !limits.flat_land;
    v[BUILD_TEX_ROW] = !limits.flat_buildings;
    v[SHADOW_ROW] = !limits.hide_shadows;
    v[PANEL_ROW] = panel_hidden ? 0 : compact_hud ? 1 : 2;
    v[VIEW_ROW] = view_size;
    v[FPS_ROW] = show_fps;
    v[PROFILE_ROW] = !!show_profile;
    for ( int i = 0; i < 6; ++i )
    {
        v[LEFT_ROW+i] = (options>>i) & 1;
    }
    v[RANGE_ROW] = video_index( limits.road, view_range, 5 );
    v[DISTANCE_ROW] = video_index( limits.cars, car_range, 5 );
    v[SCENERY_ROW] = video_index( limits.scenery, view_range, 4 );
    v[MODEL_ROW] = limits.model;
    v[FAR_ROW] = video_index( limits.threshold, lod_range, 7 );
    v[MIP_ROW] = mip_limit;
    for ( int i = 0; i < MIP_GROUPS; ++i )
    {
        for ( int w = mip_width[i]; w > 1; w >>= 1 )
        {
            ++v[BG_ROW+i];
        }
    }
    v[ALL_ROW] = common_cap( v );
    return state;
}

// Reject corrupt settings before using any value as an index.
static int read_video( const char *path, struct VideoSettings *state )
{
    int *v = state->value;
    unsigned old_size = sizeof( unsigned ) + CORRECT_ROW * sizeof( int );
    if ( !get_record( path, state, sizeof( *state ) ) || state->version != 4 )
    {
        if ( !get_record( path, state, old_size ) || state->version != 3 )
        {
            if ( !get_record( path, state, old_size - sizeof( int ) ) || state->version != 2 )
            {
                if ( !get_record( path, state, old_size - 2 * sizeof( int ) ) || state->version != 1 )
                {
                    return 0;
                }
                v[PROFILE_ROW-1] = v[RENDERER_ROW];
                v[RENDERER_ROW] = 0;
            }
            memmove( v + LEFT_ROW, v + FPS_ROW, (CORRECT_ROW-LEFT_ROW) * sizeof( int ) );
            v[FPS_ROW] = 1;
        }
        for ( int i = CORRECT_ROW; i < VIDEO_ROWS; ++i )
        {
            v[i] = i == VIEW_ROW ? 4 : 1;
        }
        state->version = 4;
    }
    for ( int i = 0; i < VIDEO_ROWS; ++i )
    {
        int n = state->value[i];
        if ( n < -(i == ALL_ROW) || n > video_rows[i].last )
        {
            return 0;
        }
    }
    return state->value[ALL_ROW] == common_cap( state->value );
}

// Commit only after the video driver accepted the requested surface.
static int apply_video( const int *v )
{
    set_quality( v[QUALITY_ROW] );
#ifdef SWITCHABLE_Z
    z_mode = v[DEPTH_ROW];
#endif
    limits.terrain_mode = v[LAND_ROW];
    limits.light_uv = v[UV_ROW];
    roof_uv = v[ROOF_ROW];
    limits.hide_clouds = !v[CLOUD_ROW];
    limits.affine = !v[CORRECT_ROW];
    name_mode = v[NAMES_ROW];
    limits.hide_buildings = !v[BUILDINGS_ROW];
    limits.hide_glass = !v[GLASS_ROW];
    limits.hide_horizon = !v[HORIZON_ROW];
    limits.flat_walls = !v[WALL_TEX_ROW];
    limits.flat_land = !v[LAND_TEX_ROW];
    limits.flat_buildings = !v[BUILD_TEX_ROW];
    limits.hide_shadows = !v[SHADOW_ROW];
    panel_hidden = !v[PANEL_ROW];
    compact_hud = v[PANEL_ROW] != 2;
    view_size = v[VIEW_ROW];
    show_fps = v[FPS_ROW];
    show_profile = v[PROFILE_ROW];
    measuring = show_profile || recording;
    limits.road = view_range[v[RANGE_ROW]];
    limits.cars = car_range[v[DISTANCE_ROW]];
    limits.scenery = view_range[v[SCENERY_ROW]];
    limits.model = v[MODEL_ROW];
    limits.threshold = lod_range[v[FAR_ROW]];
    if ( mips_ready( ) )
    {
        mip_limit = v[MIP_ROW];
        for ( int i = 0; i < MIP_GROUPS; ++i )
        {
            mip_width[i] = 1 << v[BG_ROW+i];
        }
    }
    int options = 0;
    for ( int i = 0; i < 6; ++i )
    {
        options |= v[LEFT_ROW+i] << i;
    }
    return options;
}

// Keep serialized row identifiers stable while grouping only Amiga-specific controls.
static const int amiga_rows[] = {
    FULLSCREEN_ROW, QUALITY_ROW, DEPTH_ROW, LAND_ROW, UV_ROW, ROOF_ROW, RENDERER_ROW, FPS_ROW,
    LEFT_ROW, RIGHT_ROW, CARS_ROW, OBJECT_ROW, DISTANCE_ROW, SCENERY_ROW, MODEL_ROW, FAR_ROW, PROFILE_ROW,
    MIP_ROW, ALL_ROW, BG_ROW, WALL_ROW, TRACK_ROW, CAR_ROW
};
enum { AMIGA_ROWS = sizeof( amiga_rows ) / sizeof( amiga_rows[0] ) };
static const int tab_start[] = { 0, 8, 17, AMIGA_ROWS };

// Move the global and per-group caps together without requesting absent levels.
static void video_edit( struct VideoPanel *panel, int value )
{
    int row = amiga_rows[panel->row];
    int *v = panel->draft.value;
#ifndef SWITCHABLE_Z
    if ( row == DEPTH_ROW )
    {
        return;
    }
#endif
    if ( row >= MIP_ROW && row <= CAR_ROW && !mips_ready( ) )
    {
        return;
    }
    int last = video_rows[row].last;
    v[row] = value < 0 ? 0 : value > last ? last : value;
    if ( row < MIP_ROW || row > CAR_ROW )
    {
        return;
    }
    for ( int i = BG_ROW; i <= CAR_ROW; ++i )
    {
        int native = video_rows[i].last;
        if ( row == ALL_ROW )
        {
            v[i] = v[row] < native ? v[row] : native;
        }
        if ( row == MIP_ROW && v[row] && v[i] < native - v[row] )
        {
            v[i] = native - v[row];
        }
        if ( row > MIP_ROW && (!v[MIP_ROW] || v[MIP_ROW] < native - v[i]) )
        {
            v[MIP_ROW] = 7;
        }
    }
    v[ALL_ROW] = common_cap( v );
}

// Locate the active tab using the same boundaries as pointer input.
static int video_tab( int row )
{
    return row < tab_start[1] ? 0 : row < tab_start[2] ? 1 : 2;
}

// Step checkboxes, named choices and sliders with the keyboard or controller.
static void video_key( struct VideoPanel *panel, SDLKey key )
{
    int row = amiga_rows[panel->row];
    int current = panel->draft.value[row];
    int last = video_rows[row].last;
    panel->mouse = 0;
    panel->drag = 0;
    if ( key == SDLK_TAB || key == SDLK_s )
    {
        panel->row = tab_start[(video_tab( panel->row )+1)%3];
    }
    else if ( key == SDLK_UP || key == SDLK_DOWN )
    {
        panel->row = (panel->row + AMIGA_ROWS + (key == SDLK_UP ? -1 : 1)) % AMIGA_ROWS;
    }
    else if ( key == SDLK_LEFT || key == SDLK_RIGHT || key == SDLK_SPACE )
    {
        int delta = key == SDLK_LEFT ? -1 : 1;
        video_edit( panel, last == 1 ? !current : current < 0 ? (delta > 0 ? last : 0) : current + delta );
    }
}

// Convert output coordinates into the fixed 320 by 200 menu space.
static SDLKey video_pointer( struct VideoPanel *panel, const SDL_Event *event )
{
    int motion = event->type == SDL_MOUSEMOTION;
    int x = (motion ? event->motion.x : event->button.x) * 320 / video_width;
    int y = (motion ? event->motion.y : event->button.y) * 200 / video_height;
    panel->x = x;
    panel->y = y;
    panel->mouse = 1;
    if ( event->type == SDL_MOUSEBUTTONUP )
    {
        panel->drag = 0;
        return SDLK_UNKNOWN;
    }
    if ( !motion && event->button.button == SDL_BUTTON_RIGHT )
    {
        return SDLK_ESCAPE;
    }
    if ( !motion && event->button.button != SDL_BUTTON_LEFT )
    {
        return SDLK_UNKNOWN;
    }
    if ( !motion && x >= 16 && x < 304 )
    {
        if ( y >= 27 && y < 42 )
        {
            panel->row = tab_start[(x-16)/96];
        }
        else if ( y >= 170 && y < 193 )
        {
            return x < 160 ? SDLK_RETURN : SDLK_ESCAPE;
        }
        else if ( y >= 43 && y < 163 )
        {
            int tab = video_tab( panel->row );
            int row = tab_start[tab] + (y-43) / 12;
            if ( row < tab_start[tab+1] )
            {
                panel->row = row;
                if ( video_rows[amiga_rows[row]].last == 1 )
                {
                    video_edit( panel, !panel->draft.value[amiga_rows[row]] );
                }
                else if ( x >= 150 )
                {
                    panel->drag = 1;
                }
            }
        }
    }
    if ( panel->drag )
    {
        video_edit( panel, ((x-154)*video_rows[amiga_rows[panel->row]].last+44) / 88 );
    }
    return SDLK_UNKNOWN;
}

// Draw the active page and its staged values over the paused scene.
static void draw_video( SDL_Surface *screen, const struct VideoPanel *panel )
{
    static const char *tabs[] = { "DISPLAY", "RENDERER", "MIPMAPS" };
    int page = video_tab( panel->row );
    video_box( screen, 9, 6, 302, 189, 0x70 );
    video_box( screen, 9, 6, 302, 1, 0xe7 );
    video_box( screen, 9, 194, 302, 1, 0xe7 );
    game_title( screen, 11, "AMIGA SETTINGS", 0 );
    label( screen, 23, 16, gpu_active ? (quark_active ? " QUARKTEX NG " : " OPENGL ") : " CPU " );
    label( screen, 254, 16, " TAB NEXT " );
    for ( int i = 0; i < 3; ++i )
    {
        video_box( screen, 16 + 96 * i, 28, 94, 12, page == i ? 0xe7 : 0x91 );
        label( screen, 44 + 96 * i, 32, tabs[i] );
    }
    for ( int i = tab_start[page]; i < tab_start[page+1]; ++i )
    {
        int y = 43 + 12 * (i-tab_start[page]);
        int id = amiga_rows[i];
        const struct VideoRow *item = video_rows + id;
        int n = panel->draft.value[id];
        if ( panel->row == i )
        {
            video_box( screen, 16, y, 286, 12, 0x91 );
            video_box( screen, 16, y, 4, 12, 0xe7 );
        }
        label( screen, 26, y + 4, item->name );
        if ( item->last == 1 )
        {
            video_box( screen, 151, y + 1, 10, 10, bright );
            video_box( screen, 152, y + 2, 8, 8, dark );
            if ( n )
            {
                video_box( screen, 154, y + 4, 4, 4, 0xe7 );
            }
            label( screen, 253, y + 4, n ? "ON" : "OFF" );
        }
        else
        {
            video_box( screen, 154, y + 5, 89, 2, 0x7e );
            if ( n >= 0 )
            {
                int offset = 88 * n / item->last;
                video_box( screen, 154, y + 5, offset, 2, 0xe7 );
                video_box( screen, 152 + offset, y + 2, 5, 8, bright );
            }
            char text[16];
            if ( n < 0 )
            {
                strcpy( text, "CUSTOM" );
            }
            else if ( id >= ALL_ROW && id <= CAR_ROW )
            {
                snprintf( text, sizeof( text ), "%d", 1 << n );
            }
            else
            {
                strcpy( text, item->names[n] );
            }
            label( screen, 253, y + 4, text );
        }
    }
    int row = amiga_rows[panel->row];
    int cpu = (row >= DEPTH_ROW && row <= ROOF_ROW) || (row >= MIP_ROW && row <= CAR_ROW);
    label( screen, 25, 165, row == RENDERER_ROW ? " AUTO TRIES OPENGL THEN SOFTWARE   LAUNCHER SETS STARTUP " :
           cpu && gpu_active ? " CPU RASTERIZER ONLY " :
           row >= MIP_ROW && row <= CAR_ROW && !mips_ready( ) ? " MIP DATA MISSING " : " ARROWS SELECT AND CHANGE   MOUSE DRAGS SLIDERS " );
    video_box( screen, 16, 173, 141, 15, 0x91 );
    video_box( screen, 161, 173, 141, 15, 0x91 );
    label( screen, 44, 178, " ENTER APPLY AND SAVE " );
    label( screen, 204, 178, " ESC CANCEL " );
    if ( panel->mouse && panel->x >= 0 && panel->x <= 319 && panel->y >= 0 && panel->y <= 199 )
    {
        for ( int i = 0; i < 7 && panel->y + i < 200; ++i )
        {
            int w = 1 + i / 2;
            video_box( screen, panel->x, panel->y + i, panel->x + w > 320 ? 320 - panel->x : w, 1, bright );
        }
    }
}
