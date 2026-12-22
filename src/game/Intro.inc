enum { GSS_SIZE = 911985 };
static unsigned char replay_data[GSS_SIZE];
static int loaded_intro;

// Read one complete asset from the local installation.
static int read_asset( const char *path, unsigned char *data, size_t size )
{
    FILE *f = fopen( path, "rb" );
    if ( !f )
    {
        return 0;
    }
    int ok = fread( data, 1, size, f ) == size && fgetc( f ) == EOF;
    fclose( f );
    return ok;
}

// Load the recording from the user's DOS edition.
static int load_intro( void )
{
    if ( !loaded_intro )
    {
        loaded_intro = read_asset( "intro6.gss", replay_data, sizeof( replay_data ) ) &&
                       replay_data[0] == 5 && replay_data[669] == 16;
    }
    return loaded_intro;
}

// Decode signed DOS little-endian fields without unaligned loads.
static int replay_short( const unsigned char *p )
{
    return (p[1] ^ 128) * 256 + p[0] - 32768;
}

// Convert a packed 24-bit replay position, ignoring the audio or steering byte.
static float replay_coord( const unsigned char *p )
{
    return (p[2] ^ 128) * 65536 + p[1] * 256 + p[0] - 8388608;
}

// Convert the GSS car pose from local section space or airborne world space.
static int replay_car( struct IntroCar *car, const unsigned char *p, int model )
{
    int chunk = replay_short( p + 12 );
    int s = abs( chunk );
    if ( s >= 367 || model >= 8 )
    {
        return 0;
    }
    car->airborne = chunk < 0;
    car->section = s;
    car->model = model;
    car->wheel = (p[26]>>4) & 7;
    const struct RacingLine *line = lines + s;
    float sy, cy, sp, cp, sr, cr;
    rotation_pair( replay_short( p + 14 ), &sr, &cr );
    rotation_pair( replay_short( p + 16 ), &sp, &cp );
    rotation_pair( replay_short( p + 18 ), &sy, &cy );
    const float origin[] = { 0, -4648, 4200 };
    for ( int k = 0; k < 3; ++k )
    {
        int axis = k == 0 ? 0 : 3 - k;
        int a = (axis+1) % 3;
        int b = (axis+2) % 3;
        const float air_x[] = { -0.43837115f, 0, 0.89879405f };
        const float air_y[] = { -0.89879405f, 0, -0.43837115f };
        float x = chunk < 0 ? air_x[k] : line->forward[axis];
        float y = chunk < 0 ? air_y[k] : line->lateral[axis];
        float z = chunk < 0 ? k == 1 : line->forward[a] * line->lateral[b] - line->forward[b] * line->lateral[a];
        car->normal[k] = z;
        float base = chunk < 0 ? origin[k] : line->center[axis] - (k == 1 ? 2600 : 0);
        car->center[k] = base + x * replay_coord( p ) + y * replay_coord( p + 4 ) + z * replay_coord( p + 8 );
        float forward = x * cy + y * sy;
        float left = y * cy - x * sy;
        car->basis[0][k] = forward * cp + z * sp;
        car->basis[1][k] = left * cr + (forward*sp-z*cp) * sr;
        car->basis[2][k] = left * sr + (z*cp-forward*sp) * cr;
    }
    return 1;
}

// Read the RPM byte of the driver currently on screen.
float intro_rpm( int frame )
{
    return replay_data[833+frame*496+intro_driver*30+24] / 255.0f;
}

// Clip the camera car in world space when its origin is behind the near plane.
static void draw_camera_car( int driver, const struct IntroCar *pose )
{
    const tCarDesign *model = &CarDesigns[pose->model];
    float world[88][3];
    for ( int i = 0; i < model->byNumCoords; ++i )
    {
        tVec3 v = model->pCoords[i];
        for ( int k = 0; k < 3; ++k )
        {
            world[i][k] = pose->center[k] + v.fX * pose->basis[0][k] +
                          v.fY * pose->basis[1][k] + v.fZ * pose->basis[2][k];
        }
    }
    draw_close_model( driver, pose->model, world );
}

// Find the last six-byte DOS camera record at or before the requested frame.
static int replay_cut( int frame )
{
    int count = replay_data[604];
    if ( count > 100 )
    {
        return -1;
    }
    for ( int i = count - 1; i >= 0; --i )
    {
        const unsigned char *p = replay_data + 4 + 6 * i;
        if ( !p[4] && !p[5] && (p[2] + p[3]*256) <= frame && p[1] < 16 )
        {
            return i;
        }
    }
    return -1;
}

// Select the nearest track tower and apply its lens and movement flags.
static int tower_camera( const struct IntroCar *car )
{
    int best = track_count, tower = -1;
    for ( int i = 0; i < track_count; ++i )
    {
        if ( scenery[i].kind < 256 )
        {
            continue;
        }
        int distance = abs( car->section - i );
        if ( distance > track_count / 2 )
        {
            distance = track_count - distance;
        }
        if ( distance < best )
        {
            tower = i;
            best = distance;
        }
    }
    if ( tower < 0 )
    {
        return 0;
    }
    const struct Scenery *station = &scenery[tower];
    int lens = (station->kind-256) / 16;
    static const float focal[] = { 200, 120, 75, 500, 750 };
    zoom = lens <= 4 ? focal[lens] : 200;
    memcpy( eye, station->center, sizeof( eye ) );
    const float *target = car->center;
    int mode = station->kind & 15;
    if ( mode == 1 )
    {
        target = input_rows[section_index( tower - 2 )].center;
    }
    else if ( mode == 4 )
    {
        memcpy( eye, target, sizeof( eye ) );
        eye[1] += 128 * input_rows[tower].height;
    }
    else if ( mode == 3 || mode == 5 )
    {
        float factor = mode == 3 ? 0.25f : 2560 / fmaxf( 1, path_distance( eye, target ) );
        for ( int k = 0; k < 3; ++k )
        {
            eye[k] = target[k] + (eye[k]-target[k]) * factor;
        }
    }
    aim_camera( target );
    return 1;
}

// Keep the fixed chase path for visibility maps and historical benchmark comparisons.
static const unsigned char *render_intro( int frame, int options, int *section, int *cut )
{
    if ( track_number != 5 || frame < 1 || frame > INTRO_LAST || !load_intro( ) )
    {
        return NULL;
    }
    unsigned long cam = begin_stage( );
    playing_intro = 1;
    static int previous_cut = -2, previous_frame;
    int index = cut ? replay_cut( frame ) : -1;
    const unsigned char *shot = index >= 0 ? replay_data + 4 + index * 6 : NULL;
    int mode = shot ? shot[0] : 1;
    intro_driver = shot ? shot[1] : 6;
    if ( cut )
    {
        *cut = index;
    }
    visibility = !cut && !limits.hide_buildings && !limits.hide_glass && !limits.hide_horizon &&
                 !limits.hide_shadows && !limits.flat_buildings && !limits.flat_walls && !limits.flat_land &&
                 !limits.affine && z_mode == Z_FULL && !limits.road && !limits.scenery && !limits.cars &&
                 !limits.hide_clouds && !limits.light_uv && limits.terrain_mode == LAND_AUTO && limits.model == MODEL_FULL && masks_ready && options == 63 && roof_uv &&
                 track_count == SECTION5 && structure_start[track_count] == 392 ? mask_bits : NULL;
#ifndef MAKE_VISIBILITY
    if ( visibility )
    {
        select_ranges( frame );
    }
#endif
    detail = options >> 3;
    textures = (options >> 2) & 1;
    end_stage( CAMERA, cam );
    unsigned long prep = begin_stage( );
    const unsigned char *block = replay_data + 833 + 496 * frame;
    unsigned field = visibility ? spans[SKY_ID].test * 256 + spans[SKY_ID].limit : 65535;
    // Exclude the same sections as prepare_car before decoding six trigonometric terms.
    int focus = abs( replay_short( block + intro_driver * 30 + 12 ) );
    first_section = focus - (mode == 6 || mode == 4 ? 40 : 6);
    last_section = focus + (mode == 6 ? 6 : 40);
    if ( focus >= SECTION5 )
    {
        return NULL;
    }
    for ( int i = 0; i < 16; ++i )
    {
        if ( !(field & (1u<<i)) )
        {
            continue;
        }
        const unsigned char *driver = block + i * 30;
        int s = abs( replay_short( driver + 12 ) );
        if ( s >= SECTION5 || replay_data[673+i] >= MODELS )
        {
            return NULL;
        }
        damage_pose( i, driver[25]&127, (replay_short( driver + 22 )&1023) * 36, frame );
        if ( section_index( s - first_section ) >= last_section - first_section )
        {
            field &= ~(1u<<i);
            continue;
        }
        if ( !replay_car( &recorded[i], driver, replay_data[673+i] ) )
        {
            return NULL;
        }
    }
    const struct IntroCar *car = &recorded[intro_driver];
    focus_section = car->section;
    *section = focus_section;
    if ( frame == 1 || previous_cut != index || (cut && frame < previous_frame) )
    {
        chase_reset( );
    }
    previous_cut = index;
    previous_frame = frame;
    if ( mode == 0 || mode == 6 )
    {
        mounted_camera( car, mode == 6 );
        field &= ~(1u<<intro_driver);
    }
    else if ( mode != 4 || !tower_camera( car ) )
    {
        int saved = close_view;
        if ( cut )
        {
            close_view = mode == 3;
        }
        chase_camera( car->center, car->basis[0], car->basis[2], car->normal, car->airborne );
        close_view = saved;
        zoom = 120;
    }
    extra_count = 0;
    car_count = 16;
    for ( int i = 0; i < car_count; ++i )
    {
        order[i] = i;
        if ( z_mode != Z_FULL )
        {
            cars[i].distance = -1000;
        }
        if ( !(field & (1u<<i)) )
        {
            cars[i].count = 0;
            cars[i].near_body = 0;
            continue;
        }
        prepare_car( cars + i, recorded[i].section + 0.5f, 0 );
    }
    // The painter's algorithm needs distant cars before the camera car.
    if ( z_mode != Z_FULL )
    {
        sort_grid( );
    }
    end_stage( PREP, prep );
    unsigned long scene = begin_stage( );
    draw( options & 3 );
    if ( mode == 6 && (detail&1) )
    {
        draw_camera_car( intro_driver, car );
    }
    end_stage( SCENE, scene );
    return pixels;
}

// Render one frame using the camera edit stored in the replay header.
const unsigned char *show_intro_frame( int frame, int options, int *section, int *cut )
{
    return render_intro( frame, options, section, cut );
}

// Draw the fixed reference view used to build the visibility masks.
const unsigned char *intro_frame( int frame, int options, int *section )
{
    return render_intro( frame, options, section, NULL );
}

#ifdef SPAN_STATS

// Profile the same warm-up and camera history as maxbench without timing the counters.
static int check_spans( int detailed )
{
    const char *names[] = { "sky", "terrain", "road", "props", "walls", "cars" };
    if ( !detailed )
    {
        puts( "frame,layer,samples,rejected,transparent,written,repeated,perspective,len1,len2,len3_4,len5_8,len9_16,len17_32,len33_64,len65_320" );
    }
    for ( int i = -BENCH_WARM; i < BENCH_SAMPLES; ++i )
    {
        int frame = bench_frame( i + BENCH_WARM, BENCH_STRIDE );
        int section;
        if ( detailed )
        {
            start_objects( );
        }
        memset( span_stats, 0, sizeof( span_stats ) );
        memset( span_written, 0, sizeof( span_written ) );
        if ( !intro_frame( frame, 63, &section ) )
        {
            return 20;
        }
        if ( i < 0 )
        {
            continue;
        }
        if ( detailed )
        {
            finish_objects( frame );
            continue;
        }
        for ( int j = 0; j < SPAN_GROUPS; ++j )
        {
            struct SpanStats *s = span_stats + j;
            s->transparent = s->samples - s->rejected - s->written;
            printf( "%d,%s,%u,%u,%u,%u,%u,%u", frame, names[j], s->samples, s->rejected,
                    s->transparent, s->written, s->repeated, s->perspective );
            for ( int k = 0; k < 8; ++k )
            {
                printf( ",%u", s->lengths[k] );
            }
            putchar( '\n' );
        }
    }
    return face_overflow || ferror( stdout ) ? 20 : 0;
}
#endif

// Capture the same numbered frames as the PC snapshot run.
static int intro_check( int full )
{
    const int samples[] = { 1, 36, 72, 144, 250, 251, 360, 432, 545, 786, 1066, 1300, 1608, 1744, 1799 };
    int index = 0;
    for ( int f = 1; f <= INTRO_LAST; ++f )
    {
        if ( !full && f != samples[index] )
        {
            continue;
        }
        int section;
        if ( !intro_frame( f, 63, &section ) )
        {
            printf( "Intro error %d\n", f );
            return 20;
        }
        if ( f == samples[index] )
        {
            ++index;
            printf( "frame=%d section=%d zoom=%d eye=%.1f,%.1f,%.1f\n", f, section, (int)( zoom ), eye[0], eye[1], eye[2] );
            fflush( stdout );
            if ( !capture( f ) )
            {
                return 20;
            }
        }
    }
    return index == 15 ? 0 : 20;
}
