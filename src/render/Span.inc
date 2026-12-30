#include "Depth.h"
extern int aga_crop;
#include "Profile.h"
#include "Mipmaps.inc"
static unsigned span_mask;
static int affine_scale;
static float projection_scale;
unsigned char shade_levels[2][256];

int depth_priority;
#ifndef NO_ZBUFFER
struct LandLine land_lines[100];
int land_pairs, land_columns;
#else
enum { land_columns = 0 };
#endif
int perspective_uv, early_span;
unsigned tile_mask = 0x3f3f;
static int weighted_u[4], weighted_v[4];
int double_sided;
#ifndef NO_ZBUFFER
DepthSample depth_buffer[320 * 200];
DepthSample *span_depth = depth_buffer;
#endif
static int vertex_q[4];
static int depth_active, flat_color;
int sending;
extern int (*faces)[24];
static int face_count, tile_count, uploaded, sequence;
static uint8_t *tiles[1024];
static unsigned masks[1024];

// Keep tile dimensions in the lookup key across frames.
static int cache_tile( uint8_t *tex, unsigned mask )
{
    int layer = -1;
    if ( tex )
    {
        for ( layer = 0; layer < tile_count; ++layer )
        {
            if ( tiles[layer] == tex && masks[layer] == mask )
            {
                break;
            }
        }
        if ( layer == tile_count )
        {
            if ( layer >= 1024 || mask > 0x3f7f )
            {
                exit( 20 );
            }
            tiles[layer] = tex;
            masks[layer] = mask;
            ++tile_count;
        }
    }
    return layer;
}

// Append one screen-space face to the scene.
static void submit_face( tPoint *points, int count, uint8_t *tex )
{
    if ( face_count >= 8192 )
    {
        exit( 20 );
    }
    int *out = faces[face_count++];
    int layer = cache_tile( tex, tile_mask );
    *out++ = count;
    *out++ = layer;
    *out++ = flat_color;
    *out++ = perspective_uv;
    for ( int i = 0; i < count; ++i )
    {
        *out++ = points[i].x;
        *out++ = points[i].y;
        *out++ = vertex_q[i];
        *out++ = startsx[i];
        *out++ = startsy[i];
    }
}

// Submit a complete frame through the shared library.
extern void render_native( int, int, int, unsigned char **, unsigned *, unsigned char * );

// Restore the indexed surface for the SDL interface.
void receive_frame( unsigned char *image )
{
    sending = 0;
    render_native( face_count, tile_count, uploaded, tiles, masks, image );
    face_count = 0;
    uploaded = tile_count;
}

// Invalidate cached tiles before loading another course.
void invalidate_tiles( void )
{
    uploaded = tile_count = 0;
}
#ifdef FLAT_MESH

int world_key[8192];

// Store world coordinates for MiniGL and a single sort key for masked surfaces.
void submit_world( const float *points[4], int key, unsigned char *tex, int color )
{
    if ( face_count >= 8192 )
    {
        exit( 20 );
    }
    world_key[face_count] = key;
    int *out = faces[face_count++];
    *out++ = 4;
    *out++ = cache_tile( tex, tile_mask );
    *out++ = color;
    *out++ = color == -2 ? -2 : -1;
    for ( int i = 0; i < 4; ++i )
    {
        memcpy( out, points[i], 3 * sizeof( float ) );
        out += 3;
        *out++ = startsx[i];
        *out++ = startsy[i];
    }
}
#endif


#ifdef SPAN_STATS
struct SpanStats span_stats[SPAN_GROUPS];
unsigned short span_written[320 * 200], span_owner[320 * 200];
int span_group, current_id;
struct SpanStats *current_stats = span_stats;
static int first_span;

// Count repeated writes across all polygon layers, including cutout textures.
static inline void count_write( const uint8_t *dst )
{
    int pixel = dst - scrptr;
    current_stats->repeated += span_written[pixel] != 0;
    ++span_written[pixel];
    span_owner[pixel] = current_id;
    ++current_stats->written;
}
#endif

#include "Inverse.inc"

// Positive subpixel lengths can exceed the viewport after clipping.
static inline double inverse_length( int length )
{
    return length <= 320 ? span_inverse[length] : 0.0;
}

// Keep integer division for out-of-table edges.
static inline int gradient( int delta, int length, double scale )
{
    return length <= 320 ? (int)( delta * scale ) : delta / length;
}

struct Edge
{
    int end, x, u, v, dx, du, dv, q, dq;
};

// Advance along one edge and apply the same outside-pixel rule as ROLLER.
static inline int setup_edge( struct Edge *e, const tPoint *points, int count, int dir, int y )
{
    for ( int k = 0; k < count; ++k )
    {
        int a = e->end;
        int b = a + dir;
        if ( b < 0 )
        {
            b = count - 1;
        }
        if ( b == count )
        {
            b = 0;
        }
        e->end = b;
        if ( points[b].y <= y )
        {
            continue;
        }
        int height = points[b].y - points[a].y;
        int skip = y - points[a].y;
        int dx = (points[b].x-points[a].x) * 8192;
        int dq = vertex_q[b] - vertex_q[a];
        int du, dv;
        e->x = points[a].x * 8192;
        e->q = vertex_q[a];
        if ( perspective_uv )
        {
            e->u = weighted_u[a];
            e->v = weighted_v[a];
            du = weighted_u[b] - e->u;
            dv = weighted_v[b] - e->v;
        }
        else
        {
            e->u = startsx[a] * affine_scale;
            e->v = startsy[a] * affine_scale;
            du = (startsx[b]-startsx[a]) * affine_scale;
            dv = (startsy[b]-startsy[a]) * affine_scale;
        }
        // A unit-height edge advances by exactly the endpoint deltas.
        if ( height == 1 )
        {
            e->dx = dx;
            e->dq = dq;
            e->du = du;
            e->dv = dv;
        }
        else if ( height == 2 )
        {
            e->dx = dx / 2;
            e->dq = dq / 2;
            e->du = du / 2;
            e->dv = dv / 2;
        }
        else
        {
            double inv = inverse_length( height );
            e->dx = gradient( dx, height, inv );
            e->dq = gradient( dq, height, inv );
            e->du = gradient( du, height, inv );
            e->dv = gradient( dv, height, inv );
        }
        // Only a clipped start needs to advance from the first vertex.
        if ( skip )
        {
            e->x += skip * e->dx;
            e->q += skip * e->dq;
            e->u += skip * e->du;
            e->v += skip * e->dv;
        }
        return 1;
    }
    return 0;
}

// Step the projected screen coordinate and both texture coordinates.
static inline void advance_edge( struct Edge *e )
{
    e->q += e->dq;
    e->x += e->dx;
    e->u += e->du;
    e->v += e->dv;
}

// Keep roundoff at the outer edge of a 128-texel pair in signed 8.24 range.
static inline int projected_u( float value )
{
    return value > 2146435072.0f ? 2146435072 : value < 0 ? 0 : (int)( value );
}

#if defined( __m68k__ ) && !defined( NO_ZBUFFER ) && !defined( SPAN_STATS )
// Keep the 30-bit reciprocal depth for interpolation. Only narrow the stored key.
#ifdef DEPTH16
#define TEST_DEPTH( step, reject ) \
    "lsl.l #2,%0\n\t" \
    "swap %0\n\t" \
    "add.l " step ",%3\n\t" \
    "cmp.w (%4)+,%0\n\t" \
    "bcs.s " reject "\n\t"
#define WRITE_DEPTH( reg ) "move.w " reg ",-2(%4)\n\t"
#define PRIORITY_INPUT
#else
// Advance Q after saving the current key. CMP refreshes the flags before BLT.
#define TEST_DEPTH( step, reject ) \
    "and.l #-512,%0\n\t" \
    "or.l %[priority],%0\n\t" \
    "add.l " step ",%3\n\t" \
    "cmp.l (%4)+,%0\n\t" \
    "blt.s " reject "\n\t"
#define WRITE_DEPTH( reg ) "move.l " reg ",-4(%4)\n\t"
#define PRIORITY_INPUT [priority] "d"( depth_priority & 511 ),
#endif
#endif

#ifndef NO_ZBUFFER

// Sample only even screen columns, retaining the original perspective block boundaries.
static inline void draw_column_pairs( uint8_t *dst, DepthSample *buffer, const uint8_t *tex,
                                      int width, unsigned u, unsigned v, int q, unsigned du, unsigned dv, int dq )
{
    int skip = (int)( dst - scrptr ) & 1;
    int pairs = (width-skip+1) >> 1;
    if ( !pairs )
    {
        return;
    }
    if ( skip )
    {
        ++dst;
        ++buffer;
        u += du;
        v += dv;
        q += dq;
    }
    du += du;
    dv += dv;
    unsigned step = (unsigned)( dq ) * 2;
    // In mixed terrain the two columns can already have different depths.
    if ( land_columns == PAIR_MIXED )
    {
        for ( int i = 0; i < pairs; ++i )
        {
            int key = ordered_depth( q );
            uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & span_mask] : flat_color;
            for ( int j = 0; j < 2; ++j )
            {
                if ( key < buffer[j] )
                {
#ifdef SPAN_STATS
                    ++current_stats->rejected;
#endif
                }
                else if ( color || !tex )
                {
                    dst[j] = !tex && flat_color < 0 ? shade_levels[-flat_color-1][dst[j]] : color;
                    buffer[j] = key;
#ifdef SPAN_STATS
                    count_write( dst + j );
                    ++current_stats->z_written;
#endif
                }
            }
#ifdef SPAN_STATS
            ++current_stats->tested;
            ++current_stats->samples;
#endif
            buffer += 2;
            dst += 2;
            u += du;
            v += dv;
            q += step;
        }
        return;
    }
#if defined( __m68k__ ) && !defined( SPAN_STATS ) && !defined( DEPTH16 )
    if ( tex )
    {
        unsigned index, key;
        int count = pairs - 1;
        __asm__ volatile(
            "1:\n\t"
            "move.l %3,%0\n\t"
            "and.l #-512,%0\n\t"
            "or.l %[priority],%0\n\t"
            "cmp.l (%4),%0\n\t"
            "blt.s 2f\n\t"
            "move.l %0,%[saved]\n\t"
            "move.l %2,%0\n\t"
            "swap %0\n\t"
            "move.l %1,%%d7\n\t"
            "rol.l #8,%%d7\n\t"
            "move.b %%d7,%0\n\t"
            "and.l %[mask],%0\n\t"
            "move.b (%8,%0.l),%0\n\t"
            "beq.s 2f\n\t"
            "move.b %0,(%5)\n\t"
            "move.b %0,1(%5)\n\t"
            "move.l %[saved],(%4)\n\t"
            "move.l %[saved],4(%4)\n"
            "2:\n\t"
            "addq.l #8,%4\n\t"
            "addq.l #2,%5\n\t"
            "add.l %9,%1\n\t"
            "add.l %10,%2\n\t"
            "add.l %11,%3\n\t"
            "dbra %6,1b"
            : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
              "+&a"(buffer), "+&a"(dst), "+&d"(count), [saved] "=&a"(key)
            : "a"(tex), "a"(du), "a"(dv), "a"(step), PRIORITY_INPUT [mask] "d"( span_mask )
            : "d7", "cc", "memory" );
        return;
    }
#endif
    for ( int i = 0; i < pairs; ++i )
    {
        int key = ordered_depth( q );
        if ( key >= *buffer )
        {
            uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & span_mask] : flat_color;
            if ( color || !tex )
            {
                if ( !tex && flat_color < 0 )
                {
                    color = shade_levels[-flat_color-1][*dst];
                }
                dst[0] = color;
                dst[1] = color;
                buffer[0] = key;
                buffer[1] = key;
#ifdef SPAN_STATS
                count_write( dst );
                count_write( dst + 1 );
                ++current_stats->samples;
                ++current_stats->copied;
                current_stats->z_written += 2;
#endif
            }
        }
#ifdef SPAN_STATS
        else
        {
            ++current_stats->rejected;
        }
#endif
        buffer += 2;
        dst += 2;
        u += du;
        v += dv;
        q += step;
    }
}
#endif

// Use a zero-extended long index for the 64- and 128-wide tile masks.
// Sample a clipped span from one tile or a horizontal pair.
// The 68k loops rotate U once so its integer byte can go directly into the index.
// ADD.L advances the high 24 fraction bits. ADDX.B propagates carry into the low
// integer byte and wraps at 256 for positive and negative signed steps.
static inline __attribute__(( always_inline )) void draw_span( const struct Edge *left, const struct Edge *right, uint8_t *row, const uint8_t *tex, int solid, int direct_span, int y )
{
    int x0 = left->x / 8192;
    int x1 = right->x / 8192;
    int first = x0 < 0 ? 0 : x0;
    int end = x1 > winw ? winw : x1;
    if ( aga_crop && winw == 320 )
    {
        first = first < 80 ? 80 : first;
        end = end > 240 ? 240 : end;
    }
    if ( first >= end )
    {
        return;
    }
#ifndef NO_ZBUFFER
    if ( land_columns && (first&1) && end == first + 1 )
    {
        return;
    }
    if ( land_pairs )
    {
        struct LandLine *line = land_lines + (y>>1);
        if ( !line->stop || first < line->start )
        {
            line->start = first;
        }
        if ( end > line->stop )
        {
            line->stop = end;
        }
    }
#endif
#ifdef SPAN_STATS
    int start_x = land_columns ? (first+1)&~1 : first;
    int stop_x = land_columns ? (end+1)&~1 : end;
    int size = land_columns ? (stop_x-start_x)/2 : end - first;
    if ( first_span )
    {
        first_span = 0;
        ++current_stats->covered;
    }
    if ( !current_stats->samples || start_x < current_stats->x0 )
    {
        current_stats->x0 = start_x;
    }
    if ( !current_stats->samples || y < current_stats->y0 )
    {
        current_stats->y0 = y;
    }
    if ( stop_x > current_stats->x1 )
    {
        current_stats->x1 = stop_x;
    }
    if ( y >= current_stats->y1 )
    {
        current_stats->y1 = y + 1;
    }
    if ( depth_active && !direct_span )
    {
        current_stats->tested += size;
    }
    int bin = size <= 1 ? 0 : size <= 2 ? 1 : size <= 4 ? 2 : size <= 8 ? 3 :
              size <= 16 ? 4 : size <= 32 ? 5 : size <= 64 ? 6 : 7;
    ++current_stats->lengths[bin];
    current_stats->samples += size;
    if ( perspective_uv )
    {
        current_stats->perspective += size;
    }
#else
    if ( !tex && direct_span && flat_color >= 0 )
    {
        memset( row + first, flat_color, end - first );
        return;
    }
#if !defined( MAKE_VISIBILITY ) && !defined( NO_ZBUFFER )
    // A single visible sample on the left edge needs no horizontal gradients.
    if ( depth_active && !direct_span && land_columns != PAIR_MIXED && first == x0 && (end - first == 1 || (land_columns && !(first&1) && end - first == 2)) )
    {
        uint8_t *pixel = row + first;
        DepthSample *stored = span_depth + (pixel-scrptr);
        int key = ordered_depth( left->q );
        if ( key >= *stored )
        {
            if ( !tex )
            {
                *pixel = flat_color < 0 ? shade_levels[-flat_color-1][*pixel] : flat_color;
                *stored = key;
                if ( land_columns )
                {
                    pixel[1] = *pixel;
                    stored[1] = key;
                }
                return;
            }
            unsigned u = left->u;
            unsigned v = left->v;
            if ( perspective_uv )
            {
                float scale = projection_scale / left->q;
                u = projected_u( left->u * scale );
                v = (int)( left->v * scale );
            }
            uint8_t color = tex[(((v>>16)&0xff00) | (u>>24)) & span_mask];
            if ( color )
            {
                *pixel = color;
                *stored = key;
                if ( land_columns )
                {
                    pixel[1] = *pixel;
                    stored[1] = key;
                }
            }
        }
        return;
    }
#endif
#endif
#ifndef NO_ZBUFFER
    // A strict upper bound on the reciprocal depth protects ties and sloped strips.
#if defined( MAKE_VISIBILITY ) || defined( SPAN_STATS ) || defined( DEPTH16 )
    if ( early_span && end - first > 1 && end - first <= 16 )
#else
    // Mixed column pairs can touch a pixel just past end. Keep their per-pixel tests.
    if ( depth_active && !direct_span && !land_columns && end - first > 1 )
#endif
    {
        int upper = ordered_depth( left->q > right->q ? left->q : right->q );
        const DepthSample *stored = span_depth + (row-scrptr);
#if defined( __m68k__ ) && !defined( DEPTH16 ) && !defined( SPAN_STATS ) && !defined( MAKE_VISIBILITY )
        // DBGE exits on a possible win or tie. Only exhaustion sets the low word to -1.
        const DepthSample *cursor = stored + first;
        int counter = end - first - 1;
        __asm__ volatile(
            "1:\n\t"
            "cmp.l (%0)+,%2\n\t"
            "dbge %1,1b"
            : "+&a"(cursor), "+&d"(counter)
            : "d"(upper)
            : "cc", "memory" );
        // DBGE leaves the count of pixels after the first possible hit.
        // Rebase affine interpolation only. Perspective spans use the original endpoints.
        if ( !perspective_uv )
        {
            first = end - 1 - counter;
        }
        if ( (short)counter < 0 )
#else
        int x = first;
        while ( x < end && stored[x] > upper )
        {
            ++x;
        }
        if ( x == end )
#endif
        {
#ifdef SPAN_STATS
            current_stats->rejected += end - first;
            current_stats->early += end - first;
#endif
            return;
        }
    }
#endif
    int width = x1 - x0;
    double inv = inverse_length( width );
    int du = gradient( (right->u-left->u), width, inv );
    int dv = gradient( (right->v-left->v), width, inv );
    // The usual unclipped span starts with the exact edge values.
    int offset = first - x0;
    unsigned u = left->u;
    unsigned v = left->v;
    uint8_t *dst = row + first;
    if ( depth_active )
    {
#ifndef NO_ZBUFFER
        DepthSample *buffer = span_depth + (dst-scrptr);
#endif
        int dq = gradient( (right->q-left->q), width, inv );
        int q = left->q;
        if ( offset )
        {
            u += offset * du;
            v += offset * dv;
            q += offset * dq;
        }
        int length = end - first;
        int uq = (int)( u ), vq = (int)( v );
        int duq = du, dvq = dv;
        if ( perspective_uv )
        {
            float start = projection_scale / q;
            u = projected_u( uq * start );
            v = (int)( vq * start );
        }
        do
        {
            int count_px = length;
            int next_u = 0, next_v = 0;
            if ( perspective_uv )
            {
                // Shorten only oblique spans with substantial reciprocal-depth change.
                if ( perspective_uv == 2 )
                {
                    int delta = dq < 0 ? -dq : dq;
                    while ( count_px > 8 && delta * count_px > (q >> 3) )
                    {
                        count_px = (count_px+1) >> 1;
                    }
                }
                // Issue the divide before advancing U and V. The empty asm gives GCC
                // a scheduling dependency without changing the block length.
                float finish = projection_scale / (q+count_px*dq);
#ifdef __m68k__
                __asm__ volatile( "" : "+d"( count_px ) : "f"( finish ) );
#endif
                uq += count_px * duq;
                vq += count_px * dvq;
                next_u = projected_u( uq * finish );
                next_v = (int)( vq * finish );
                // Native 640 and 800 pixel races can exceed the reciprocal table.
                double part = inverse_length( count_px );
                du = gradient( next_u - (int)( u ), count_px, part );
                dv = gradient( next_v - (int)( v ), count_px, part );
            }
#ifndef NO_ZBUFFER
            if ( land_columns )
            {
                draw_column_pairs( dst, buffer, tex, count_px, u, v, q, du, dv, dq );
                dst += count_px;
                buffer += count_px;
                q += count_px * dq;
            }
            else
#endif
#if defined( __m68k__ ) && !defined( SPAN_STATS )
            if ( solid && direct_span )
            {
                unsigned index;
                int count = count_px - 1;
                __asm__ volatile(
                    "rol.l #8,%1\n\t"
                    "1:\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.b %1,%0\n\t"
                    "add.l %7,%2\n\t"
                    "and.l %8,%0\n\t"
                    "add.l %6,%1\n\t"
                    "addx.b %[whole],%1\n\t"
                    "move.b (%5,%0.l),(%3)+\n\t"
                    "dbra %4,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "d"((unsigned)du << 8), "d"(dv), "dm"( span_mask ), [whole] "d"((unsigned)du >> 24)
                    : "cc", "memory" );
                q += count_px * dq;
            }
#ifndef NO_ZBUFFER
            else if ( solid )
            {
                // Draw pairs with one DBRA. Odd spans start at the second sample.
                unsigned index;
                int count = count_px - 1;
#define SOLID_SAMPLE( reject ) \
                    "move.l %3,%0\n\t" \
                    TEST_DEPTH( "%10", reject ) \
                    WRITE_DEPTH( "%0" ) \
                    "move.l %2,%0\n\t" \
                    "swap %0\n\t" \
                    "move.b %1,%0\n\t" \
                    "add.l %9,%2\n\t" \
                    "and.l %[mask],%0\n\t" \
                    "add.l %8,%1\n\t" \
                    "addx.b %[whole],%1\n\t" \
                    "move.b (%7,%0.l),(%5)+\n\t"
#define SKIP_SAMPLE \
                    "addq.l #1,%5\n\t" \
                    "add.l %8,%1\n\t" \
                    "addx.b %[whole],%1\n\t" \
                    "add.l %9,%2\n\t"
                __asm__ volatile(
                    "rol.l #8,%1\n\t"
                    "lsr.w #1,%6\n\t"
                    "bcc.s 3f\n\t"
                    "1:\n\t"
                    SOLID_SAMPLE( "4f" )
                    "3:\n\t"
                    SOLID_SAMPLE( "2f" )
                    "dbra %6,1b\n\t"
                    "bra.s 5f\n\t"
                    "4:\n\t"
                    SKIP_SAMPLE
                    "bra.s 3b\n\t"
                    "2:\n\t"
                    SKIP_SAMPLE
                    "dbra %6,1b\n\t"
                    "5:"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
                      "+&a"(buffer), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "a"((unsigned)du << 8), "a"(dv), "a"(dq), PRIORITY_INPUT [mask] "d"( span_mask ), [whole] "d"((unsigned)du >> 24)
                    : "cc", "memory" );
#undef SKIP_SAMPLE
#undef SOLID_SAMPLE
            }
#endif
            else if ( direct_span && tex )
            {
                unsigned index;
                int count = count_px - 1;
                __asm__ volatile(
                    "rol.l #8,%1\n\t"
                    "1:\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.b %1,%0\n\t"
                    "add.l %7,%2\n\t"
                    "and.l %8,%0\n\t"
                    "add.l %6,%1\n\t"
                    "addx.b %[whole],%1\n\t"
                    "move.b (%5,%0.l),%0\n\t"
                    "beq.s 2f\n\t"
                    "move.b %0,(%3)\n"
                    "2:\n\t"
                    "addq.l #1,%3\n\t"
                    "dbra %4,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "d"((unsigned)du << 8), "d"(dv), "dm"( span_mask ), [whole] "d"((unsigned)du >> 24)
                    : "cc", "memory" );
                q += count_px * dq;
            }
#ifndef NO_ZBUFFER
            else if ( tex )
            {
                // Depth rejection still needs both UV steps. Alpha rejection only skips the store.
                unsigned index, key;
                int count = count_px - 1;
                __asm__ volatile(
                    "rol.l #8,%1\n\t"
                    "1:\n\t"
                    "move.l %3,%0\n\t"
                    TEST_DEPTH( "%11", "2f" )
                    "move.l %0,%[saved]\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.b %1,%0\n\t"
                    "add.l %10,%2\n\t"
                    "and.l %[mask],%0\n\t"
                    "add.l %9,%1\n\t"
                    "addx.b %[whole],%1\n\t"
                    "move.b (%8,%0.l),%0\n\t"
                    "beq.s 3f\n\t"
                    "move.b %0,(%5)+\n\t"
                    WRITE_DEPTH( "%[saved]" )
                    "dbra %6,1b\n\t"
                    "bra.s 4f\n\t"
                    "2:\n\t"
                    "add.l %9,%1\n\t"
                    "addx.b %[whole],%1\n\t"
                    "add.l %10,%2\n\t"
                    "3:\n\t"
                    "addq.l #1,%5\n\t"
                    "dbra %6,1b\n\t"
                    "4:"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
                      "+&a"(buffer), "+&a"(dst), "+&d"(count), [saved] "=&a"(key)
                    : "a"(tex), "a"((unsigned)du << 8), "a"(dv), "a"(dq), PRIORITY_INPUT [mask] "d"( span_mask ), [whole] "d"((unsigned)du >> 24)
                    : "cc", "memory" );
            }
#endif
            else
#endif
            {
                for ( int n = count_px; n > 0; --n )
                {
                    int key = ordered_depth( q );
#ifdef MAKE_VISIBILITY
                    if ( key < *buffer )
                    {
                        depth_conflict( (int)( dst - scrptr ) );
                    }
#endif
#ifdef SPAN_STATS
                    if ( !direct_span && key < *buffer )
                    {
                        ++current_stats->rejected;
                    }
#endif
#ifndef NO_ZBUFFER
                    if ( direct_span || key >= *buffer )
#endif
                    {
                        uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & span_mask] : flat_color;
                        if ( color || !tex )
                        {
#ifdef MAKE_VISIBILITY
                            owners[dst-scrptr] = object_id;
                            touched_cars |= active_car;
#endif
#ifndef NO_ZBUFFER
                            if ( !direct_span )
                            {
                                *buffer = key;
#ifdef SPAN_STATS
                                ++current_stats->z_written;
#endif
                            }
#endif
#ifdef SPAN_STATS
                            count_write( dst );
#endif
                            *dst = !tex && flat_color < 0 ? shade_levels[-flat_color-1][*dst] : color;
                        }
                    }
#ifndef NO_ZBUFFER
                    ++buffer;
#endif
                    ++dst;
                    u += du;
                    v += dv;
                    q += dq;
                }
            }
            u = next_u;
            v = next_v;
            length -= count_px;
        }
        while ( length );
        return;
    }
    u += offset * du;
    v += offset * dv;
#if defined( __m68k__ ) && !defined( SPAN_STATS )
    unsigned index;
    int count = end - first - 1;
    if ( solid )
    {
        __asm__ volatile(
            "rol.l #8,%1\n\t"
            "1:\n\t"
            "move.l %2,%0\n\t"
            "swap %0\n\t"
            "move.b %1,%0\n\t"
            "add.l %8,%2\n\t"
            "and.l #0x3f3f,%0\n\t"
            "add.l %7,%1\n\t"
            "addx.b %[whole],%1\n\t"
            "move.b (%6,%0.l),(%3)+\n\t"
            "dbra %4,1b"
            : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
            : "0"(0), "a"(tex), "d"((unsigned)du << 8), "d"(dv), [whole] "d"((unsigned)du >> 24)
            : "cc", "memory" );
        return;
    }
    // The counter starts at length minus one. Odd runs enter the second pixel.
    __asm__ volatile(
        "rol.l #8,%1\n\t"
        "lsr.w #1,%4\n\t"
        "bcc.s 3f\n\t"
        "1:\n\t"
        "move.l %2,%0\n\t"
        "swap %0\n\t"
        "move.b %1,%0\n\t"
        "add.l %8,%2\n\t"
        "and.l #0x3f3f,%0\n\t"
        "add.l %7,%1\n\t"
        "addx.b %[whole],%1\n\t"
        "move.b (%6,%0.l),%0\n\t"
        "beq.s 2f\n\t"
        "move.b %0,(%3)\n"
        "2:\n\t"
        "addq.l #1,%3\n\t"
        "3:\n\t"
        "move.l %2,%0\n\t"
        "swap %0\n\t"
        "move.b %1,%0\n\t"
        "add.l %8,%2\n\t"
        "and.l #0x3f3f,%0\n\t"
        "add.l %7,%1\n\t"
        "addx.b %[whole],%1\n\t"
        "move.b (%6,%0.l),%0\n\t"
        "beq.s 2f\n\t"
        "move.b %0,(%3)\n"
        "2:\n\t"
        "addq.l #1,%3\n\t"
        "dbra %4,1b"
        : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
        : "0"(0), "a"(tex), "d"((unsigned)du << 8), "d"(dv), [whole] "d"((unsigned)du >> 24)
        : "cc", "memory" );
#else
    for ( int n = end - first; n > 0; --n )
    {
        uint8_t color = tex[((v>>16)&0x3f00) | ((u>>24)&63)];
        if ( color )
        {
#ifdef SPAN_STATS
            count_write( dst );
#endif
            *dst = color;
        }
        ++dst;
        u += du;
        v += dv;
    }
#endif
}

#undef TEST_DEPTH
#undef WRITE_DEPTH
#undef PRIORITY_INPUT

// Walk convex edges with fixed-point interpolation and preserve transparent texels.
void polyt( tPoint *points, int count, uint8_t *tex )
{
    tPoint scaled[4];
    int row_scale = 1;
    if ( winw > 320 )
    {
        if ( count > 4 )
        {
            exit( 20 );
        }
        row_scale = winh / 200;
        for ( int i = 0; i < count; ++i )
        {
            int x = points[i].x;
            scaled[i].x = winw == 640 ? x * 2 : (x*5+1) >> 1;
            scaled[i].y = points[i].y * row_scale;
        }
        points = scaled;
    }
#ifdef SPAN_STATS
    first_span = 1;
#endif
    int top = 0;
    int bottom = points[0].y;
    int lo = points[0].x;
    int hi = lo;
    unsigned winding = 0;
    for ( int i = 0; i < count; ++i )
    {
        int j = i + 1 == count ? 0 : i + 1;
        int x = points[i].x;
        int y = points[i].y;
        if ( y < points[top].y )
        {
            top = i;
        }
        if ( y > bottom )
        {
            bottom = y;
        }
        if ( x < lo )
        {
            lo = x;
        }
        if ( x > hi )
        {
            hi = x;
        }
        winding += (unsigned)( points[j].x - x ) * (points[j].y+y);
    }
#ifdef SPAN_STATS
    select_polygon( (int)( winding ) < 0 );
    ++current_stats->polygons;
#endif
    int y = points[top].y < (bounds.first*row_scale) ? (bounds.first*row_scale) : points[top].y;
    if ( bottom > (bounds.stop*row_scale) )
    {
        bottom = (bounds.stop*row_scale);
    }
    if ( aga_crop && winw == 320 )
    {
        y = y < 50 ? 50 : y;
        bottom = bottom > 150 ? 150 : bottom;
        if ( hi <= 80 || lo >= 240 )
        {
            return;
        }
    }
    if ( (!tex && !depth_active) || hi <= 0 || lo >= winw || y >= winh || bottom <= y )
    {
        return;
    }
    // The projected Y axis points down. Keep shadows and two-sided materials.
    if ( z_mode == Z_OFF && depth_active && !double_sided && flat_color >= 0 && (int)( winding ) < 0 )
    {
        return;
    }
    if ( sending && depth_active && count >= 3 && count <= 4 )
    {
        submit_face( points, count, tex );
        return;
    }
    int depth_limit = z_mode == Z_OFF ? 0 : (bounds.limit*row_scale);
    // Untagged textures such as generated billboards always retain the alpha test.
    int solid = 0;
    int level = 0;
    if ( tex && active_map >= 0 )
    {
        int wide = tile_mask == 0x3f7f;
        struct MipChain *chain = &mip_tiles[active_map];
        if ( mip_limit && chain->level[0] && (!wide || chain->level[6]) )
        {
            level = mip_level( winding, count, wide );
            if ( level )
            {
                tex = chain->level[level-1];
            }
        }
        // A wide tile spans two maps until the last mip combines them into one byte.
        unsigned coverage = solid_levels[active_map];
        if ( wide && level < 7 )
        {
            coverage &= active_map < 255 ? solid_levels[active_map + 1] : 0;
        }
        solid = (coverage >> level) & 1;
        if ( measuring )
        {
            ++perf.mip_faces[level];
            unsigned width = (wide ? 128 : 64) >> level;
            if ( width > perf.mip_seen[active_group] )
            {
                perf.mip_seen[active_group] = width;
            }
        }
    }
    // Preserve the packed 8.24 span loops and the original clipping coordinates.
    static const float projection_scales[] =
    {
        1073741824.0f, 536870912.0f, 268435456.0f, 134217728.0f,
        67108864.0f, 33554432.0f, 16777216.0f, 8388608.0f
    };
    span_mask = ((tile_mask&255)>>level) | (((tile_mask>>8)>>level)<<8);
    affine_scale = 256 >> level;
    projection_scale = projection_scales[level];
    int dir = (int)( winding ) > 0 ? 1 : -1;
    struct Edge l, r;
    l.end = top;
    r.end = top;
    uint8_t *row = scrptr + y * winw;
    int stop = bottom < winh ? bottom : winh;
    int first = 1;
    while ( y < stop )
    {
        if ( first || points[l.end].y == y )
        {
            if ( !setup_edge( &l, points, count, dir, y ) )
            {
                return;
            }
            if ( !depth_active && l.dx < 0 )
            {
                advance_edge( &l );
            }
        }
        if ( first || points[r.end].y == y )
        {
            if ( !setup_edge( &r, points, count, -dir, y ) )
            {
                return;
            }
            if ( !depth_active && r.dx > 0 )
            {
                advance_edge( &r );
            }
        }
        first = 0;
        int limit = points[l.end].y < points[r.end].y ? points[l.end].y : points[r.end].y;
        do
        {
            if ( !half_rows || !(y&1) )
            {
                draw_span( &l, &r, row, tex, solid, y < (bounds.test*row_scale) || y >= depth_limit, y );
            }
            advance_edge( &l );
            advance_edge( &r );
            row += winw;
            ++y;
        }
        while ( y < limit && y < stop );
    }
}

// Use the same fixed-point edges for flat colors, opaque surfaces and cutouts.
void depth_face( tPolyParams *face, const float *z, uint8 *tile, int color )
{
    int vertices = face->uiNumVerts;
    if ( !sending && z_mode == Z_OFF && !perspective_uv )
    {
        vertices = 0;
    }
    for ( int i = 0; i < vertices; ++i )
    {
        vertex_q[i] = depth_key( z[i] );
        if ( perspective_uv )
        {
            float factor = vertex_q[i] / 4194304.0f;
            weighted_u[i] = (int)( startsx[i] * factor );
            weighted_v[i] = (int)( startsy[i] * factor );
        }
    }
    flat_color = color;
    depth_active = 1;
    polyt( face->vertices, face->uiNumVerts, tile );
    depth_active = 0;
}
