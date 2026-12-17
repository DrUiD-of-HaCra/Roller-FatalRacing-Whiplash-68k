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
    const float unit = 6.28318530718f / 16384;
    float roll = replay_short( p + 14 ) * unit;
    float pitch = replay_short( p + 16 ) * unit;
    float yaw = replay_short( p + 18 ) * unit;
    float sy = sinf( yaw ), cy = cosf( yaw );
    float sp = sinf( pitch ), cp = cosf( pitch );
    float sr = sinf( roll ), cr = cosf( roll );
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

// Read the RPM byte of driver 6 from the selected GSS record.
float intro_rpm( int frame )
{
    return replay_data[833+frame*496+6*30+24] / 255.0f;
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

// Draw the original replay using the same geometry and depth buffer as live play.
const unsigned char *intro_frame( int frame, int options, int *section )
{
    if ( track_number != 5 || frame < 1 || frame > INTRO_LAST || !load_intro( ) )
    {
        return NULL;
    }
    unsigned long cam = begin_stage( );
    playing_intro = 1;
    visibility = masks_ready && options == 63 && roof_uv && track_count == SECTION5 &&
                 structure_start[track_count] == 392 ? mask_bits : NULL;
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
    for ( int i = 0; i < 16; ++i )
    {
        if ( !(field & (1u<<i)) )
        {
            continue;
        }
        const unsigned char *driver = block + i * 30;
        damage_pose( i, driver[25]&127, (replay_short( driver + 22 )&1023) * 36, frame );
        if ( !replay_car( &recorded[i], driver, replay_data[673+i] ) )
        {
            return NULL;
        }
    }
    focus_section = recorded[6].section;
    *section = focus_section;
    if ( frame == 1 )
    {
        chase_reset( );
    }
    chase_camera( recorded[6].center, recorded[6].basis[0], recorded[6].basis[2], recorded[6].normal, recorded[6].airborne );
    zoom = 120;
    first_section = focus_section - 6;
    last_section = focus_section + 40;
    extra_count = 0;
    car_count = 16;
    for ( int i = 0; i < car_count; ++i )
    {
        order[i] = i;
        if ( !(field & (1u<<i)) )
        {
            cars[i].count = 0;
            cars[i].near_body = 0;
            continue;
        }
        prepare_car( cars + i, recorded[i].section + 0.5f, 0 );
    }
    end_stage( PREP, prep );
    unsigned long scene = begin_stage( );
    draw( options & 3 );
    end_stage( SCENE, scene );
    return pixels;
}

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
