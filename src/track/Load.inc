#include "Track.h"
#include "Plans.h"
#include <ctype.h>
#include <limits.h>

int track_number, track_count;
struct CrossSection course[MAX_SECTIONS + 1];
struct FlightSection flight_path[MAX_SECTIONS];
struct RacingLine lines[MAX_SECTIONS];
char track_error[96];

struct SectionData
{
    float g[18], outer[12], roof, angles[3], center[3];
    int surface[11], view[3], kind, side, height, ground, ad;
};
static double origin_height;
static struct SectionData input_rows[MAX_SECTIONS];

// Decode one bounded stream from the original PC distribution.
static unsigned char *unpack_file( const char *name, int max_bytes, int *length )
{
    char path[80];
    snprintf( path, sizeof( path ), "FATDATA/%s", name );
    snprintf( track_error, sizeof( track_error ), "BAD DATA %s", name );
    FILE *file = fopen( path, "rb" );
    if ( !file )
    {
        snprintf( track_error, sizeof( track_error ), "MISSING %s", name );
        return NULL;
    }
    unsigned char *in = NULL;
    unsigned char *out = NULL;
    fseek( file, 0, SEEK_END );
    long size = ftell( file );
    if ( size < 5 || size > 2097152 )
    {
        goto bad;
    }
    rewind( file );
    in = malloc( size );
    if ( !in || fread( in, 1, size, file ) != size )
    {
        goto bad;
    }
    unsigned total = in[0] | (in[1]<<8) | (in[2]<<16) | ((unsigned)in[3]<<24);
    if ( !total || total > max_bytes )
    {
        goto bad;
    }
    out = malloc( total + 1 );
    if ( !out )
    {
        goto bad;
    }
    unsigned n = 0;
    for ( int i = 4; i < size && n < total; )
    {
        int tag = in[i++];
        if ( !tag )
        {
            break;
        }
        if ( tag < 64 )
        {
            if ( i + tag > size || n + tag > total )
            {
                goto bad;
            }
            memcpy( out + n, in + i, tag );
            i += tag;
            n += tag;
        }
        else if ( tag < 128 )
        {
            int w = tag & 16 ? 2 : 1;
            int count = (tag&15) + 4 - w;
            if ( n < (tag&32 ? w : 2*w) || n + count * w > total )
            {
                goto bad;
            }
            int value = w == 1 ? out[n-1] : out[n-2] + 256 * out[n-1];
            int delta = tag & 32 ? 0 : value - (w==1 ? out[n-2] : out[n-4]+256*out[n-3]);
            while ( count-- )
            {
                value += delta;
                out[n++] = value;
                if ( w == 2 )
                {
                    out[n++] = (unsigned)value >> 8;
                }
            }
        }
        else
        {
            int offset = (tag&63) + 3;
            int count = 3;
            if ( tag >= 192 )
            {
                if ( i >= size || (tag>=224 && i+1>=size) )
                {
                    goto bad;
                }
                offset = 256 * (tag&(tag>=224 ? 31 : 3)) + in[i++] + 3;
                count = tag >= 224 ? in[i++] + 5 : ((tag>>2)&7) + 4;
            }
            if ( offset > n || n + count > total )
            {
                goto bad;
            }
            while ( count-- )
            {
                out[n] = out[n-offset];
                ++n;
            }
        }
    }
    if ( n != total )
    {
        goto bad;
    }
    out[n] = 0;
    *length = n;
    free( in );
    fclose( file );
    return out;
bad:
    free( in );
    free( out );
    fclose( file );
    return NULL;
}

// Consume one numeric field without crossing a row boundary.
static double field( char **cursor, int *valid )
{
    char *start = *cursor;
    double v = strtod( start, cursor );
    if ( *cursor == start || !isfinite( v ) || v > 2147483647.0 || v < -2147483647.0 )
    {
        *valid = 0;
        return 0;
    }
    return v;
}

// Accept only simple texture filenames relative to FATDATA.
static int bank_name( char *dest, const char *src )
{
    int len = 0;
    while ( *src && !isspace( (unsigned char)*src ) )
    {
        int c = (unsigned char)*src++;
        if ( len >= 30 || (!isalnum( c ) && c!='.' && c!='_') )
        {
            return 0;
        }
        dest[len++] = tolower( c );
    }
    dest[len] = 0;
    return len > 4 && !strcmp( dest + len - 4, ".drh" );
}

#include "Ramps.inc"

// Read road sections and material references before committing a track switch.
static int parse_track( char *text, char *tex, char *bld )
{
    char *line = strtok( text, "\r\n" );
    int ok = 1;
    if ( !line )
    {
        return 0;
    }
    int n = (int)( field( &line, &ok ) );
    field( &line, &ok );
    field( &line, &ok );
    origin_height = field( &line, &ok );
    if ( n < 36 || n > MAX_SECTIONS )
    {
        return 0;
    }
    int ads[MAX_SECTIONS] = { 0 };
    for ( int i = 0; i < n; ++i )
    {
        struct SectionData *s = &input_rows[i];
        line = strtok( NULL, "\r\n" );
        if ( !line )
        {
            return 0;
        }
        for ( int j = 0; j < 18; ++j )
        {
            s->g[j] = field( &line, &ok );
        }
        if ( s->g[6] <= 0 || s->g[1]+s->g[2] <= 0 )
        {
            return 0;
        }
        for ( int j = 14; j <= 16; ++j )
        {
            if ( s->g[j] < 0 || s->g[j] >= 14 )
            {
                return 0;
            }
        }
        line = strtok( NULL, "\r\n" );
        if ( !line )
        {
            return 0;
        }
        for ( int j = 0; j < 11; ++j )
        {
            s->surface[j] = (int)( field( &line, &ok ) );
        }
        for ( int j = 3; j <= 4; ++j )
        {
            if ( s->surface[j] == -1 )
            {
                s->surface[j] = 0;
            }
        }
        s->ground = (int)( field( &line, &ok ) ) & 255;
        s->kind = (int)( field( &line, &ok ) );
        s->side = (int)( field( &line, &ok ) );
        s->height = (int)( field( &line, &ok ) );
        for ( int j = 0; j < 3; ++j )
        {
            s->angles[j] = field( &line, &ok ) * 0.01745329252;
        }
        line = strtok( NULL, "\r\n" );
        if ( !line )
        {
            return 0;
        }
        for ( int j = 0; j < 12; ++j )
        {
            s->outer[j] = field( &line, &ok );
        }
        s->roof = field( &line, &ok );
        for ( int j = 0; j < 3; ++j )
        {
            s->view[j] = (int)( field( &line, &ok ) );
        }
        if ( !ok )
        {
            return 0;
        }
    }
    pending_count = 0;
    int reading_ads = 1, reading_backs = 0, reading_ramps = 0;
    int backs[256] = { 0 };
    while ( (line = strtok( NULL, "\r\n" )) != NULL )
    {
        if ( !strncmp( line, "TEX:", 4 ) )
        {
            if ( !bank_name( tex, line + 4 ) )
            {
                return 0;
            }
        }
        else if ( !strncmp( line, "BLD:", 4 ) )
        {
            if ( !bank_name( bld, line + 4 ) )
            {
                return 0;
            }
        }
        else if ( !strncmp( line, "BACKS:", 6 ) )
        {
            reading_backs = 1;
        }
        else if ( reading_backs )
        {
            int index = (int)( field( &line, &ok ) );
            if ( index < 0 || index >= 256 || !ok )
            {
                reading_backs = 0;
            }
            else
            {
                backs[index] = (int)( field( &line, &ok ) );
            }
        }
        else if ( reading_ramps )
        {
            reading_ramps = parse_ramp( line, n );
            if ( reading_ramps < 0 )
            {
                return 0;
            }
        }
        else if ( reading_ads )
        {
            int id = (int)( field( &line, &ok ) );
            if ( id < 0 || id >= MAX_SECTIONS || !ok )
            {
                reading_ads = 0;
                reading_ramps = 1;
            }
            else
            {
                ads[id] = (int)( field( &line, &ok ) );
            }
        }
    }
    memcpy( texture_back, backs, sizeof( backs ) );
    int index = 0;
    for ( int i = 0; i < n; ++i )
    {
        struct SectionData *s = &input_rows[i];
        s->ad = s->kind >= 0 && s->kind < 256 ? ads[index++] : 0;
    }
    return *tex && *bld ? n : 0;
}

// Wrap angles to the signed interval used by the steering integrator.
static float signed_angle( float degrees )
{
    return (degrees-360.0f*floorf( (degrees+180.0f) / 360.0f )) * 0.01745329252f;
}

// Place the shared building models at the anchors stored in the TRK file.
static void place_scenery( float yaw0 )
{
    int used = 0;
    for ( int i = 0; i < track_count; ++i )
    {
        const struct SectionData *s = &input_rows[i];
        const float *next = input_rows[(i+1)%track_count].center;
        float dx = next[0] - s->center[0];
        float dz = next[2] - s->center[2];
        float scale = (s->kind>=256 ? 32 : 16);
        float offset = s->side * scale / fmaxf( 1, sqrtf( dx*dx + dz*dz ) );
        struct Scenery *item = &scenery[i];
        item->ground = s->ground;
        item->kind = s->kind;
        item->tile = -1;
        item->center[0] = s->center[0] - offset * dz;
        item->center[1] = s->center[1] + s->height * scale;
        item->center[2] = s->center[2] + offset * dx;
        structure_start[i] = used;
        if ( s->kind < 0 || s->kind >= 17 )
        {
            continue;
        }
        float cy = cosf( s->angles[0] ), sy = sinf( s->angles[0] );
        float cp = cosf( s->angles[1] ), sp = sinf( s->angles[1] );
        float cr = cosf( s->angles[2] ), sr = sinf( s->angles[2] );
        if ( (s->kind==9 || s->kind==15) && (s->ad&256) && (s->ad&255) < BldTextures )
        {
            item->tile = s->ad & 255;
            item->flags = !!(s->ad&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(s->ad&SURFACE_FLAG_FLIP_VERT);
            float half = s->kind == 9 ? 846.767f : 1520.672f;
            float bottom = s->kind == 9 ? -84.984f : -152.619f;
            float h = (s->kind == 9 ? 1614.759f : 2899.875f) - bottom;
            item->center[1] += bottom;
            item->u[0] = half * cr;
            item->u[1] = -half * sp * sr;
            item->u[2] = half * sr * cp;
            item->v[0] = -h * sr;
            item->v[1] = -h * sp * cr;
            item->v[2] = h * cr * cp;
        }
        for ( int j = plan_start[s->kind]; j < plan_start[s->kind+1]; ++j )
        {
            int m = plans[j].surface;
            if ( m & 512 )
            {
                m = s->ad;
            }
            if ( m & 0x20000 )
            {
                continue;
            }
            struct StructureFace *face = &structures[used++];
            int tile = m & 255;
            face->flags = !!(m&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(m&SURFACE_FLAG_FLIP_VERT);
            face->surface = ((m&256) && tile<BldTextures ? 256 : 512) + tile;
            for ( int k = 0; k < 4; ++k )
            {
                const float *v = plans[j].corners[k];
                float f = cy * cp * v[0] + (cy*sp*sr-sy*cr) * v[1] + (-cy*sp*cr-sy*sr) * v[2];
                float r = sy * cp * v[0] + (sy*sp*sr+cy*cr) * v[1] + (-sy*sp*cr+cy*sr) * v[2];
                face->corners[k][0] = item->center[0] + f * sinf( yaw0 ) - r * cosf( yaw0 );
                face->corners[k][1] = item->center[1] + sp * v[0] - sr * cp * v[1] + cr * cp * v[2];
                face->corners[k][2] = item->center[2] + f * cosf( yaw0 ) + r * sinf( yaw0 );
            }
        }
    }
    structure_start[track_count] = used;
}

struct Basis
{
    double x, y, z, ch, sh, cp, sp, cr, sr;
};

// Rotate a local cross-section point into the same frame as the track center.
static void cross_point( float *point, const struct Basis *b, double left, double height )
{
    double lateral = left * b->cr + height * b->sr;
    double up = height * b->cr - left * b->sr;
    double forward = -up * b->sp;
    point[0] = b->x - lateral * b->ch - forward * b->sh;
    point[1] = b->y + up * b->cp;
    point[2] = b->z - lateral * b->sh + forward * b->ch;
}

// Build the two outer terraces on each side and their shared floor.
static void make_ground( int i, struct Basis b )
{
    const struct SectionData *s = &input_rows[i];
    const float *g = s->g;
    int attached = s->surface[8] == -2;
    attached_land[i] = attached;
    if ( !attached )
    {
        b.y = -origin_height - 2600;
        b.cr = 1;
        b.sr = 0;
    }
    for ( int side = 0; side < 2; ++side )
    {
        int edge = side ? 3 : 2;
        int sign = side ? -1 : 1;
        int hidden = s->surface[side*2] < 0;
        double width = g[1+side] + (attached || hidden ? g[side*3] : s->outer[edge]);
        double height = hidden ? 0 : (attached ? g[4+side] : s->outer[edge+6]);
        for ( int layer = 0; layer < 3; ++layer )
        {
            int k = edge - sign * layer;
            if ( layer )
            {
                width += s->outer[k];
                height += s->outer[k+6];
            }
            cross_point( terrain[i][k], &b, sign * width, height );
        }
        if ( attached )
        {
            memcpy( terrain[i][edge], road[i][side*3], sizeof( terrain[i][edge] ) );
        }
    }
}

// Build the road, driving lines, collision surfaces and flight path at load time.
static void make_course( void )
{
    glass_count = 0;
    memcpy( reverse_tile, texture_back, sizeof( reverse_tile ) );
    const double rad = 0.017453292519943295;
    double yaw0 = input_rows[0].g[7] * rad;
    double x = 0, y = 0, z = 4200, distance = 0;
    for ( int i = 0; i < track_count; ++i )
    {
        struct SectionData *s = &input_rows[i];
        const float *g = s->g;
        const float *prev = input_rows[i ? i-1 : 0].g;
        const float *next = input_rows[(i+1)%track_count].g;
        double yaw = yaw0 - g[7] * rad;
        double pitch = g[8] * rad;
        double roll = g[9] * rad;
        double h = prev[7] * rad + signed_angle( g[7] - prev[7] ) * 0.5 - yaw0;
        double p = prev[8] * rad + signed_angle( g[8] - prev[8] ) * 0.5;
        double offsets[4] = { g[1]+g[0], g[1], -g[2], -g[2]-g[3] };
        struct Basis b = { x, y-2600, z, cos( h ), sin( h ), cos( p ), sin( p ), cos( roll ), sin( roll ) };
        for ( int j = 0; j < 4; ++j )
        {
            double height = j == 0 ? g[4] : (j==3 ? g[5] : 0);
            cross_point( road[i][j], &b, offsets[j], height );
            lines[i].lane[j] = -g[10+j];
        }
        make_ground( i, b );
        int flags = s->surface[1];
        float turn = signed_angle( g[7] - next[7] );
        course[i] = (struct CrossSection){ distance, (g[1]+g[2])*0.5, -3*sin( pitch ),
            -3*sin( roll )*cos( pitch ), turn, tanf( turn * 0.5f ), g[14], g[15], g[16] };
        flight_path[i] = (struct FlightSection){ y, signed_angle( g[8] ), signed_angle( g[9] ),
            yaw, b.sr*b.cp, !!(flags&s->surface[0]&s->surface[2]&SURFACE_FLAG_SKIP_RENDER) && g[6] > 1 };
        flight_path[i].run = g[6] * fabs( cos( pitch ) );
        lines[i].flags = flags;
        lines[i].speed = g[17];
        lines[i].width = course[i].half_width;
        lines[i].length = g[6];
        view[i].length = s->view[0] >= 8 && s->view[0] <= 128 ? s->view[0] : 32;
        view[i].start = s->view[1];
        view[i].extra = s->view[1] >= 0 && s->view[1] < track_count &&
                        s->view[2] >= 8 && s->view[2] <= 128 ? s->view[2] : 0;
        roof_cap[i] = s->surface[5] < -1;
        no_ground[i] = s->surface[8] == -1;
        for ( int j = 0; j < 11; ++j )
        {
            int raw = s->surface[j];
            int code = abs( raw );
            int tile = code & 255;
            if ( !(code&256) || tile >= NoOfTextures )
            {
                tile += 512;
            }
            if ( raw == -1 || (code&0x20000) || (j==8 && raw==-2) ||
                 (j==5 && (!s->surface[3] || !s->surface[4])) )
            {
                tile = -1;
            }
            track_uv[i][j] = !!(code&0x1000) + 2 * !!(code&0x40000);
            if ( tile >= 0 && tile + 1 < NoOfTextures && (code & SURFACE_FLAG_TEXTURE_PAIR) )
            {
                track_uv[i][j] |= 4;
            }
            if ( tile >= 0 && tile < 256 && (code&SURFACE_FLAG_BACK) && reverse_tile[tile] )
            {
                track_uv[i][j] |= 8;
            }
            material[i][j] = tile;
        }
        for ( int side = 0; side < 2; ++side )
        {
            int raw = s->surface[3+side];
            struct Wall *wall = &walls[i][side];
            wall->edge = side ? (raw<0 ? 2 : 3) : (raw<0 ? 1 : 0);
            wall->visible = raw != 0 && material[i][3+side] >= 0;
            wall->glass = !!(abs( raw ) & SURFACE_FLAG_TRANSPARENT);
            glass_count += wall->glass && wall->visible;
            wall->width = (g[1]+g[2]) * 0.5 + (raw<0 ? 0 : g[side*3]);
            cross_point( wall->top, &b, offsets[wall->edge], s->roof + (raw<0 ? 0 : g[4+side]) );
        }
        double dx = g[6] * cos( pitch ) * sin( yaw );
        double dy = g[6] * sin( pitch );
        double dz = g[6] * cos( pitch ) * cos( yaw );
        s->center[0] = x + dx * 0.5;
        s->center[1] = y - 2600 + dy * 0.5;
        s->center[2] = z + dz * 0.5;
        x += dx;
        y += dy;
        z += dz;
        lines[i].left = s->surface[0];
        lines[i].right = s->surface[2];
        lines[i].shoulder[0] = g[0];
        lines[i].shoulder[1] = g[3];
        lines[i].center[0] = x - dx * 0.5;
        lines[i].center[1] = z - dz * 0.5;
        lines[i].center[2] = y - dy * 0.5;
        lines[i].forward[0] = dx / g[6];
        lines[i].forward[1] = dz / g[6];
        lines[i].forward[2] = dy / g[6];
        lines[i].lateral[0] = -cos( yaw ) * cos( roll ) + sin( yaw ) * sin( pitch ) * sin( roll );
        lines[i].lateral[1] = sin( yaw ) * cos( roll ) + cos( yaw ) * sin( pitch ) * sin( roll );
        lines[i].lateral[2] = -cos( pitch ) * sin( roll );
        distance += g[6];
    }
    course[track_count] = course[0];
    course[track_count].distance = distance;
    place_scenery( yaw0 );
}

// Convert consecutive 64 by 64 tiles to the four-column ROLLER texture layout.
static void pack_bank( unsigned char *dest, const unsigned char *src, int count )
{
    for ( int tile = 0; tile < count; ++tile )
    {
        for ( int y = 0; y < 64; ++y )
        {
            memcpy( dest + (tile/4)*16384 + (tile%4)*64 + y*256, src + tile*4096 + y*64, 64 );
        }
    }
}

// Decode both texture banks before touching the currently displayed track.
int change_track( int number )
{

    // Drop the previous course's cached textures.
    extern void invalidate_tiles( void );
    invalidate_tiles( );
    char name[32], tex[32] = "", bld[32] = "building.drh";
    int size, bytes, bbytes;
#ifdef WHIPLASH_DEMO
    if ( number != FIRST_TRACK )
#else
    if ( number < FIRST_TRACK || number > LAST_TRACK )
#endif
    {
        return 0;
    }
    snprintf( name, sizeof( name ), "track%d.trk", number );
    unsigned char *raw = unpack_file( name, 1048576, &size );
    if ( !raw )
    {
        return 0;
    }
    int count = parse_track( (char *)raw, tex, bld );
    free( raw );
    if ( !count )
    {
        return 0;
    }
    unsigned char *tiles = unpack_file( tex, sizeof( atlas ), &bytes );
    if ( !tiles || bytes % 4096 )
    {
        free( tiles );
        return 0;
    }
    unsigned char *buildings = unpack_file( bld, 45 * 4096, &bbytes );
    if ( !buildings || bbytes % 4096 )
    {
        free( tiles );
        free( buildings );
        return 0;
    }
    track_number = number;
    track_count = count;
    NoOfTextures = bytes / 4096;
    BldTextures = bbytes / 4096;
    pack_bank( atlas, tiles, NoOfTextures );
    pack_bank( building_atlas, buildings, BldTextures );
    free( tiles );
    free( buildings );
    setmapsel( building_atlas, 17, 0, BldTextures );
    setmapsel( atlas, 0, 0, NoOfTextures );
    load_mips( 0, tex, NoOfTextures );
    load_mips( 17, bld, BldTextures );
    // Pairs crossing a tile row need a contiguous 128-pixel span.
    for ( int i = 0; i + 1 < NoOfTextures; ++i )
    {
        pair_tile[i] = mapsel[i];
        if ( (i&3) == 3 )
        {
            uint8 *pair = wrapped_pairs + (i/8)*16384 + ((i/4)&1)*128;
            pair_tile[i] = pair;
            for ( int y = 0; y < 64; ++y )
            {
                memcpy( pair + y*256, mapsel[i] + y*256, 64 );
                memcpy( pair + y*256 + 64, mapsel[i+1] + y*256, 64 );
            }
        }
    }
    make_course( );
    bind_ramps( );
    track_error[0] = 0;
    return 1;
}
