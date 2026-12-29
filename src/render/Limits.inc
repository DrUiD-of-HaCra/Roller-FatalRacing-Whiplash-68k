// FRONT requires the complete Z32 renderer and its section priorities.
#ifdef SWITCHABLE_Z
enum { DEFAULT_TERRAIN = LAND_FRONT };
#else
enum { DEFAULT_TERRAIN = LAND_AUTO };
#endif

struct RenderLimits limits = { 0, 0, 0, MODEL_FULL, 16, 0, DEFAULT_TERRAIN, 0 };
int terrain_rows, terrain_width, terrain_active;
static int explicit_mip, base_width = 128;
static int requested_width[MIP_GROUPS];
static const int native_width[MIP_GROUPS] = { 128, 128, 128, 64 };
static const int ranges[] = { 0, 24, 16, 12, 8, 6, 4 };
enum { BACKGROUND_RANGES = sizeof( ranges ) / sizeof( ranges[0] ) };
static const int distances[] = { 0, 32, 24, 16, 12 };
static const int thresholds[] = { 32, 24, 16, 12, 10, 8, 6 };
enum { THRESHOLDS = sizeof( thresholds ) / sizeof( thresholds[0] ) };
static const char *models[] = { "FULL", "SIMPLE", "SPRITE", "CHAIN", "MESH25" };

// Describe the active car mode in the profiler and CSV.
const char *model_label( void )
{
    return models[limits.model];
}

// Step through a list of supported values.
static int next_limit( int value, const int *values, int count )
{
    for ( int i = 0; i < count - 1; ++i )
    {
        if ( values[i] == value )
        {
            return values[i+1];
        }
    }
    return values[0];
}

// Apply per-group overrides after all command line options have been parsed.
static void set_mip_widths( int width, const int *overrides )
{
    for ( int i = 0; i < MIP_GROUPS; ++i )
    {
        int value = overrides && overrides[i] ? overrides[i] : width;
        mip_width[i] = value < native_width[i] ? value : native_width[i];
    }
}

// Report a common cap even when 64-wide car textures are already at full size.
int common_mip_width( void )
{
    int width = mip_width[MIP_BG];
    for ( int i = 1; i < MIP_GROUPS; ++i )
    {
        if ( mip_width[i] != (width < native_width[i] ? width : native_width[i]) )
        {
            return 0;
        }
    }
    return width;
}

// Find the shallowest level capable of meeting all requested texture caps.
static int required_mip( void )
{
    int depth = 0;
    for ( int i = 0; i < MIP_GROUPS; ++i )
    {
        while ( (native_width[i]>>depth) > mip_width[i] )
        {
            ++depth;
        }
    }
    return depth;
}

// Change only the selected group and enable mipmapping when needed.
const char *cycle_mip_width( int group, int larger )
{
    static const char *names[] = { "BG", "WALLS", "ROAD", "CARS" };
    static char label[32];
    if ( !mips_ready( ) )
    {
        return "MIP DATA MISSING";
    }
    int value = mip_width[group];
    if ( larger )
    {
        value = value == native_width[group] ? 1 : value * 2;
    }
    else
    {
        value = value == 1 ? native_width[group] : value / 2;
    }
    mip_width[group] = value;
    if ( !mip_limit || mip_limit < required_mip( ) )
    {
        mip_limit = 7;
    }
    snprintf( label, sizeof( label ), "%s MAX %d", names[group], value );
    return label;
}

// Keep these options independent of the existing FULL, DOUBLE and SPRINT presets.
const char *cycle_limit( int index )
{
    static char label[48];
    if ( index == 9 || index == 0 )
    {
        if ( !mips_ready( ) )
        {
            return "MIP DATA MISSING";
        }
        int width = common_mip_width( );
        if ( index == 9 )
        {
            mip_limit = (mip_limit+1) & 7;
            if ( width && width < (128>>mip_limit) )
            {
                width = 128 >> mip_limit;
                set_mip_widths( width, NULL );
            }
            else if ( !width && mip_limit && mip_limit < required_mip( ) )
            {
                mip_limit = required_mip( );
            }
        }
        else
        {
            width = width <= 1 ? 128 : width >> 1;
            set_mip_widths( width, NULL );
            if ( mip_limit < required_mip( ) )
            {
                mip_limit = 7;
            }
        }
        if ( !width )
        {
            snprintf( label, sizeof( label ), "MIP %d  GROUP CAPS", mip_limit );
            return label;
        }
        snprintf( label, sizeof( label ), "MIP %d  MAX WIDTH %d", mip_limit, width );
        return label;
    }
    if ( index == 1 || index == 3 )
    {
        int *value = index == 1 ? &limits.road : &limits.scenery;
        const char *name = index == 1 ? "ROAD" : "SCENERY";
        *value = next_limit( *value, ranges, index == 3 ? BACKGROUND_RANGES : 4 );
        if ( !*value )
        {
            snprintf( label, sizeof( label ), "%s AUTO", name );
        }
        else
        {
            snprintf( label, sizeof( label ), "%s %d SECTIONS", name, *value );
        }
    }
    else if ( index == 2 )
    {
        limits.cars = next_limit( limits.cars, distances, 5 );
        if ( !limits.cars )
        {
            return "CARS AUTO";
        }
        snprintf( label, sizeof( label ), "CARS %dK", limits.cars );
    }
    else if ( index == 4 )
    {
        limits.model = (limits.model+1) % MODEL_MODES;
        snprintf( label, sizeof( label ), "FAR CARS %s", model_label( ) );
    }
    else if ( index == 5 )
    {
        limits.threshold = next_limit( limits.threshold, thresholds, THRESHOLDS );
        snprintf( label, sizeof( label ), "CAR LOD %dK", limits.threshold );
    }
    else if ( index == 8 )
    {
        limits.light_uv ^= 1;
        return limits.light_uv ? "TERRAIN UV LIGHT" : "TERRAIN UV NORMAL";
    }
    else if ( index == 7 )
    {
        static const char *names[] = { "TERRAIN AUTO", "TERRAIN 320X100 WITH FULL Z", "TERRAIN 160X200 WITH FULL Z",
                                       "TERRAIN ADAPTIVE", "TERRAIN FRONT TO BACK" };
        limits.terrain_mode = (limits.terrain_mode+1) % LAND_MODES;
        return names[limits.terrain_mode];
    }
    else
    {
        limits.hide_clouds ^= 1;
        return limits.hide_clouds ? "CLOUDS OFF" : "CLOUDS AUTO";
    }
    if ( limits.model == MODEL_CHAIN && (index == 4 || index == 5) )
    {
        snprintf( label, sizeof( label ), "MESH25 %dK  SPRITE %dK", mesh_threshold( ), limits.threshold );
    }
    return label;
}

// Accept the same preset values from AmigaShell as from the keyboard.
static int parse_limit( const char *arg )
{
    if ( !strncmp( arg, "mip=", 4 ) )
    {
        explicit_mip = 1;
        if ( !strcmp( arg + 4, "off" ) )
        {
            mip_limit = 0;
            return 1;
        }
        if ( arg[4] < '0' || arg[4] > '7' || arg[5] )
        {
            return -1;
        }
        mip_limit = arg[4] - '0';
        return 1;
    }
    static const char *caps[] = { "mipbg=", "mipwalls=", "miproad=", "mipcars=", "mipmax=" };
    for ( int i = 0; i <= MIP_GROUPS; ++i )
    {
        size_t length = strlen( caps[i] );
        if ( strncmp( arg, caps[i], length ) )
        {
            continue;
        }
        char *end;
        long width = strtol( arg + length, &end, 10 );
        int maximum = i == MIP_GROUPS ? 128 : native_width[i];
        if ( *end || width < 1 || width > maximum || (width & (width-1)) )
        {
            return -1;
        }
        if ( i == MIP_GROUPS )
        {
            base_width = width;
        }
        else
        {
            requested_width[i] = width;
        }
        if ( !explicit_mip )
        {
            mip_limit = 7;
        }
        return 1;
    }
    const char *options[] = { "road=", "cars=", "bg=", "lod=", "far=", "clouds=", "terrain=", "landuv=" };
    for ( int i = 0; i < 8; ++i )
    {
        size_t length = strlen( options[i] );
        if ( strncmp( arg, options[i], length ) )
        {
            continue;
        }
        const char *value = arg + length;
        if ( i == 3 )
        {
            const char *names[] = { "full", "simple", "sprite", "chain", "mesh" };
            for ( int j = 0; j < MODEL_MODES; ++j )
            {
                if ( !strcmp( value, names[j] ) )
                {
                    limits.model = j;
                    return 1;
                }
            }
            return -1;
        }
        if ( i == 7 )
        {
            limits.light_uv = !strcmp( value, "light" );
            return limits.light_uv || !strcmp( value, "normal" ) ? 1 : -1;
        }
        if ( i == 6 )
        {
            const char *modes[] = { "auto", "100", "160", "adapt", "front" };
            for ( int j = 0; j < LAND_MODES; ++j )
            {
                if ( !strcmp( value, modes[j] ) )
                {
                    limits.terrain_mode = j;
                    return 1;
                }
            }
            return -1;
        }
        if ( i == 5 )
        {
            limits.hide_clouds = !strcmp( value, "off" );
            return limits.hide_clouds || !strcmp( value, "auto" ) ? 1 : -1;
        }
        char *end;
        long n = strtol( value, &end, 10 );
        if ( value == end || *end )
        {
            return -1;
        }
        int car = i == 1 || i == 4;
        const int *choices = i == 4 ? thresholds : (car ? distances : ranges);
        int count = i == 4 ? THRESHOLDS : i == 2 ? BACKGROUND_RANGES : (car ? 5 : 4);
        for ( int j = 0; j < count; ++j )
        {
            if ( choices[j] == n )
            {
                int *dest = car ? (i == 1 ? &limits.cars : &limits.threshold) :
                                  (i == 0 ? &limits.road : &limits.scenery);
                *dest = n;
                return 1;
            }
        }
        return -1;
    }
    return 0;
}

// Measure only the forward range, preserving the near sections around the camera.
static inline int in_range( int step, int limit )
{
    if ( !limit )
    {
        return 1;
    }
    if ( step >= last_section )
    {
        return 0;
    }
    return !playing_intro && close_view == 3 ? step >= focus_section - limit : step < focus_section + limit;
}
