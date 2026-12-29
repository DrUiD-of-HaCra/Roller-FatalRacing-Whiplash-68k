// Store the exact AGA sampling and sprite threshold alongside the common video options.
struct DriverProfile
{
    struct VideoSettings video;
    int half, distance, zoom, copper, lod;
};

static const char *profile_files[] = { NULL, "VideoAGA.cfg", "VideoRTG.cfg", "VideoGL.cfg" };
static struct VideoSettings initial_video;

// Separate the 060 display settings from those saved by a 030 or 040.
static int native_cpu( int driver )
{
    return driver == DRIVER_AGA && (SysBase->AttnFlags & AFF_68060);
}

// Keep driver switches and settings changes on the same profile.
static const char *profile_path( int driver )
{
    return native_cpu( driver ) ? "VideoAGA060.cfg" : profile_files[driver];
}

// Capture the active profile before SDL releases its surface.
static struct DriverProfile capture_driver( SDL_Surface *screen, int options )
{
    struct DriverProfile p = { 0 };
    p.video = video_snapshot( screen, half_rows * 2 + short_view, options );
    p.half = half_rows;
    p.distance = short_view;
    p.zoom = active_driver == DRIVER_AGA && aga_zoom;
    p.copper = p.zoom && aga_copper;
    p.lod = limits.threshold;
    return p;
}

// AUTO remembers a preference but shares the settings of the actual device.
static int save_driver( const struct DriverProfile *p, int driver, int preference )
{
    return put_record( profile_path( driver ), p, sizeof( *p ) ) &&
           put_record( "VideoDriver.cfg", &preference, sizeof( preference ) );
}

// Validate both the standard video options and the chipset-specific fields.
static int read_driver( const char *path, struct DriverProfile *p )
{
    return get_record( path, p, sizeof( *p ) ) && valid_video( &p->video ) &&
           (unsigned)p->half <= 1 && (unsigned)p->distance <= 2 && (unsigned)p->zoom <= 1 &&
           (unsigned)p->copper <= (unsigned)p->zoom && (unsigned)p->lod <= 32;
}

// Load the selected profile, preserving custom details on the first 060 run.
static void load_driver( int driver, struct DriverProfile *p )
{
    if ( read_driver( profile_path( driver ), p ) )
    {
        return;
    }
    *p = (struct DriverProfile){ .video = initial_video };
    int *v = p->video.value;
    v[SIZE_ROW] = 0;
    v[FULLSCREEN_ROW] = 1;
    v[VIEW_ROW] = 4;
    v[QUALITY_ROW] = 0;
    p->lod = lod_range[v[FAR_ROW]];
    if ( driver == DRIVER_AGA )
    {
        p->zoom = 1;
        p->copper = 1;
        p->half = 1;
        p->distance = 2;
        p->lod = 1;
        v[VIEW_ROW] = 0;
        v[QUALITY_ROW] = 4;
        v[RANGE_ROW] = v[DISTANCE_ROW] = v[FAR_ROW] = 0;
        v[SCENERY_ROW] = video_index( 4, scenery_range, SCENERY_COUNT );
        v[NAMES_ROW] = v[CLOUD_ROW] = v[CORRECT_ROW] = 0;
        v[PANEL_ROW] = 1;
        v[HORIZON_ROW] = v[GLASS_ROW] = v[SHADOW_ROW] = 1;
        v[WALL_TEX_ROW] = v[LAND_TEX_ROW] = v[BUILD_TEX_ROW] = 1;
        v[LEFT_ROW] = v[RIGHT_ROW] = v[ROAD_ROW] = v[CARS_ROW] = v[BODY_ROW] = 1;
        // The 030 can enable nearby buildings with just the Master Scenery switch.
        v[BUILDINGS_ROW] = 1;
        v[OBJECT_ROW] = !!(SysBase->AttnFlags & AFF_68040);
        v[MODEL_ROW] = 2;
        if ( native_cpu( driver ) )
        {
            struct DriverProfile legacy;
            if ( read_driver( profile_files[driver], &legacy ) )
            {
                *p = legacy;
            }
            v[SIZE_ROW] = 0;
            v[FULLSCREEN_ROW] = 1;
            v[VIEW_ROW] = 4;
            v[QUALITY_ROW] = 0;
            p->zoom = 0;
            p->copper = 0;
            p->half = 0;
            p->distance = 0;
        }
    }
}

// Apply render state only after the new window and graphics context are valid.
static int restore_driver( const struct DriverProfile *p, int driver )
{
    active_driver = driver;
    int options = apply_video( p->video.value );
    half_rows = p->half;
    short_view = p->distance;
    limits.threshold = p->lod;
    aga_zoom = driver == DRIVER_AGA && p->zoom;
    aga_copper = driver == DRIVER_AGA && p->copper;
    aga_was_small = 0;
    return options;
}

// Reopen only SDL video. The audio device, input controller and race remain live.
static SDL_Surface *open_driver( int driver, const struct DriverProfile *p, SDL_Color *colors )
{
    close_direct_display( );
    const char *backend = driver == DRIVER_AGA ? "AGA" : "CGX";
    SDL_ClearError( );
    if ( SDL_VideoInit( backend, 0 ) < 0 )
    {
        printf( "Unavailable %s: %s\n", backend, SDL_GetError( ) );
        return NULL;
    }
    const int *v = p->video.value;
    requested_gl = driver == DRIVER_GL;
    video_width = widths[v[SIZE_ROW]];
    video_height = heights[v[SIZE_ROW]];
    int full = driver == DRIVER_AGA || v[FULLSCREEN_ROW];
    aga_pages = native_cpu( driver ) && video_width == 320 && v[VIEW_ROW] == 4 && !p->zoom;
    SDL_Surface *s = video_mode( full, colors );
    char actual[32];
    if ( !s || !SDL_VideoDriverName( actual, sizeof( actual ) ) || strcmp( actual, backend ) ||
         !!(s->flags & SDL_FULLSCREEN) != full || !!gpu_active != (driver == DRIVER_GL) )
    {
        printf( "Rejected %s: %s\n", driver_names[driver], SDL_GetError( ) );
        return NULL;
    }
    return s;
}

// Try RTG first in AUTO, then use the native chipset if RTG cannot open a screen.
static SDL_Surface *select_driver( int choice, int *driver, struct DriverProfile *profile,
                                   const struct DriverProfile *prior, SDL_Color *colors )
{
    int attempts = choice == DRIVER_AUTO ? 2 : 1;
    for ( int i = 0; i < attempts; ++i )
    {
        *driver = choice == DRIVER_AUTO ? (i ? DRIVER_AGA : DRIVER_RTG) : choice;
        if ( prior && *driver == active_driver )
        {
            *profile = *prior;
        }
        else
        {
            load_driver( *driver, profile );
        }
        SDL_Surface *s = open_driver( *driver, profile, colors );
        if ( s )
        {
            return s;
        }
        if ( !prior && (profile->video.value[SIZE_ROW] || !profile->video.value[FULLSCREEN_ROW]) )
        {
            profile->video.value[SIZE_ROW] = 0;
            profile->video.value[FULLSCREEN_ROW] = 1;
            s = open_driver( *driver, profile, colors );
            if ( s )
            {
                return s;
            }
        }
    }
    return NULL;
}

// Trace the effective profile independently of the AUTO preference.
static void report_driver( const char *action, int flags )
{
    printf( "%s choice=%s active=%s size=%dx%d scale=%d half=%d range=%d lod=%d fps=%d\n",
            action, driver_names[selected_driver], driver_names[active_driver], video_width,
            video_height, aga_zoom, half_rows, limits.road, limits.threshold, show_fps );
    if ( active_driver == DRIVER_AGA )
    {
        printf( "AGA profile=%s view=%d%% preset=%d repeat=%dx%d flags=%lx\n",
                profile_path( active_driver ), (4+view_size) * 100 / 8, half_rows * 2 + short_view,
                aga_zoom ? 2 : 1, (aga_zoom ? 2 : 1) * (1+half_rows), (unsigned long)SysBase->AttnFlags );
        printf( "AGA scenery=%d sections=%d buildings=%d walls=%d shadows=%d horizon=%d glass=%d\n",
                !!(flags & 4), limits.scenery, !limits.hide_buildings, !limits.flat_walls,
                !limits.hide_shadows, !limits.hide_horizon, !limits.hide_glass );
    }
    fflush( stdout );
}
