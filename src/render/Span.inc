#include "Depth.h"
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
#endif
static int vertex_q[4];
static int depth_active, flat_color;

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
        int delta = points[b].x - points[a].x;
        int skip = y - points[a].y;
        e->dx = delta * 8192 / height;
        e->dq = (vertex_q[b]-vertex_q[a]) / height;
        e->q = vertex_q[a] + skip * e->dq;
        e->x = points[a].x * 8192 + skip * e->dx;
        if ( perspective_uv )
        {
            e->du = (weighted_u[b]-weighted_u[a]) / height;
            e->dv = (weighted_v[b]-weighted_v[a]) / height;
            e->u = weighted_u[a] + skip * e->du;
            e->v = weighted_v[a] + skip * e->dv;
            return 1;
        }
        e->du = (startsx[b]-startsx[a]) * 256 / height;
        e->dv = (startsy[b]-startsy[a]) * 256 / height;
        e->u = startsx[a] * 256 + skip * e->du;
        e->v = startsy[a] * 256 + skip * e->dv;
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
#define TEST_DEPTH \
    "lsl.l #2,%0\n\t" \
    "swap %0\n\t" \
    "cmp.w (%4)+,%0\n\t" \
    "bcs.s 2f\n\t"
#define WRITE_DEPTH( reg ) "move.w " reg ",-2(%4)\n\t"
#define PRIORITY_INPUT
#else
#define TEST_DEPTH \
    "and.l #-512,%0\n\t" \
    "or.l %[priority],%0\n\t" \
    "cmp.l (%4)+,%0\n\t" \
    "blt.s 2f\n\t"
#define WRITE_DEPTH( reg ) "move.l " reg ",-4(%4)\n\t"
#define PRIORITY_INPUT [priority] "d"(depth_priority),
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
            uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & tile_mask] : flat_color;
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
            "and.w %[mask],%0\n\t"
            "move.b (%8,%0.w),%0\n\t"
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
            : "a"(tex), "a"(du), "a"(dv), "a"(step), PRIORITY_INPUT [mask] "d"((unsigned short)tile_mask)
            : "d7", "cc", "memory" );
        return;
    }
#endif
    for ( int i = 0; i < pairs; ++i )
    {
        int key = ordered_depth( q );
        if ( key >= *buffer )
        {
            uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & tile_mask] : flat_color;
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

// Sample a clipped span from one tile or a horizontal pair.
static inline void draw_span( const struct Edge *left, const struct Edge *right, uint8_t *row, const uint8_t *tex, int solid, int direct_span, int y )
{
    int x0 = left->x / 8192;
    int x1 = right->x / 8192;
    int first = x0 < 0 ? 0 : x0;
    int end = x1 > winw ? winw : x1;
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
        DepthSample *stored = depth_buffer + (pixel-scrptr);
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
                float scale = 1073741824.0f / left->q;
                u = projected_u( left->u * scale );
                v = (int)( left->v * scale );
            }
            uint8_t color = tex[(((v>>16)&0xff00) | (u>>24)) & tile_mask];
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
    if ( early_span && end - first > 1 && end - first <= 16 )
    {
        int upper = ordered_depth( left->q > right->q ? left->q : right->q );
        const DepthSample *stored = depth_buffer + (row-scrptr);
        int x = first;
        while ( x < end && stored[x] > upper )
        {
            ++x;
        }
        if ( x == end )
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
    int du = (right->u-left->u) / width;
    int dv = (right->v-left->v) / width;
    unsigned u = left->u + (first-x0) * du;
    unsigned v = left->v + (first-x0) * dv;
    uint8_t *dst = row + first;
    if ( depth_active )
    {
#ifndef NO_ZBUFFER
        DepthSample *buffer = depth_buffer + (dst-scrptr);
#endif
        int dq = (right->q-left->q) / width;
        int q = left->q + (first-x0) * dq;
        int length = end - first;
        int uq = (int)( u ), vq = (int)( v );
        int duq = du, dvq = dv;
        if ( perspective_uv )
        {
            float start = 1073741824.0f / q;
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
                uq += count_px * duq;
                vq += count_px * dvq;
                float finish = 1073741824.0f / (q+count_px*dq);
                next_u = projected_u( uq * finish );
                next_v = (int)( vq * finish );
                du = (next_u-(int)( u )) / count_px;
                dv = (next_v-(int)( v )) / count_px;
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
                    "1:\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.l %1,%%d7\n\t"
                    "rol.l #8,%%d7\n\t"
                    "move.b %%d7,%0\n\t"
                    "and.w %8,%0\n\t"
                    "move.b (%5,%0.w),(%3)+\n\t"
                    "add.l %6,%1\n\t"
                    "add.l %7,%2\n\t"
                    "dbra %4,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "d"(du), "d"(dv), "dm"((unsigned short)tile_mask)
                    : "d7", "cc", "memory" );
                q += count_px * dq;
            }
#ifndef NO_ZBUFFER
            else if ( solid )
            {
                unsigned index;
                int count = count_px - 1;
                __asm__ volatile(
                    "1:\n\t"
                    "move.l %3,%0\n\t"
                    TEST_DEPTH
                    WRITE_DEPTH( "%0" )
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.l %1,%%d7\n\t"
                    "rol.l #8,%%d7\n\t"
                    "move.b %%d7,%0\n\t"
                    "and.w %[mask],%0\n\t"
                    "move.b (%7,%0.w),(%5)\n"
                    "2:\n\t"
                    "addq.l #1,%5\n\t"
                    "add.l %8,%1\n\t"
                    "add.l %9,%2\n\t"
                    "add.l %10,%3\n\t"
                    "dbra %6,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
                      "+&a"(buffer), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "a"(du), "a"(dv), "a"(dq), PRIORITY_INPUT [mask] "d"((unsigned short)tile_mask)
                    : "d7", "cc", "memory" );
            }
#endif
            else if ( direct_span && tex )
            {
                unsigned index;
                int count = count_px - 1;
                __asm__ volatile(
                    "1:\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.l %1,%%d7\n\t"
                    "rol.l #8,%%d7\n\t"
                    "move.b %%d7,%0\n\t"
                    "and.w %8,%0\n\t"
                    "move.b (%5,%0.w),%0\n\t"
                    "beq.s 2f\n\t"
                    "move.b %0,(%3)\n"
                    "2:\n\t"
                    "addq.l #1,%3\n\t"
                    "add.l %6,%1\n\t"
                    "add.l %7,%2\n\t"
                    "dbra %4,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "d"(du), "d"(dv), "dm"((unsigned short)tile_mask)
                    : "d7", "cc", "memory" );
                q += count_px * dq;
            }
#ifndef NO_ZBUFFER
            else if ( tex )
            {
                unsigned index, key;
                int count = count_px - 1;
                __asm__ volatile(
                    "1:\n\t"
                    "move.l %3,%0\n\t"
                    TEST_DEPTH
                    "move.l %0,%[saved]\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.l %1,%%d7\n\t"
                    "rol.l #8,%%d7\n\t"
                    "move.b %%d7,%0\n\t"
                    "and.w %[mask],%0\n\t"
                    "move.b (%8,%0.w),%0\n\t"
                    "beq.s 2f\n\t"
                    "move.b %0,(%5)\n\t"
                    WRITE_DEPTH( "%[saved]" )
                    "2:\n\t"
                    "addq.l #1,%5\n\t"
                    "add.l %9,%1\n\t"
                    "add.l %10,%2\n\t"
                    "add.l %11,%3\n\t"
                    "dbra %6,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
                      "+&a"(buffer), "+&a"(dst), "+&d"(count), [saved] "=&a"(key)
                    : "a"(tex), "a"(du), "a"(dv), "a"(dq), PRIORITY_INPUT [mask] "d"((unsigned short)tile_mask)
                    : "d7", "cc", "memory" );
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
                        uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & tile_mask] : flat_color;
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
#if defined( __m68k__ ) && !defined( SPAN_STATS )
    unsigned index;
    int count = end - first - 1;
    if ( solid )
    {
        __asm__ volatile(
            "1:\n\t"
            "move.l %2,%0\n\t"
            "swap %0\n\t"
            "move.l %1,%%d7\n\t"
            "rol.l #8,%%d7\n\t"
            "move.b %%d7,%0\n\t"
            "and.w #0x3f3f,%0\n\t"
            "move.b (%6,%0.w),(%3)+\n\t"
            "add.l %7,%1\n\t"
            "add.l %8,%2\n\t"
            "dbra %4,1b"
            : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
            : "0"(0), "a"(tex), "d"(du), "d"(dv)
            : "d7", "cc", "memory" );
        return;
    }
    __asm__ volatile(
        "1:\n\t"
        "move.l %2,%0\n\t"
        "swap %0\n\t"
        "move.l %1,%%d7\n\t"
        "rol.l #8,%%d7\n\t"
        "move.b %%d7,%0\n\t"
        "and.w #0x3f3f,%0\n\t"
        "move.b (%6,%0.w),%0\n\t"
        "beq.s 2f\n\t"
        "move.b %0,(%3)\n"
        "2:\n\t"
        "addq.l #1,%3\n\t"
        "add.l %7,%1\n\t"
        "add.l %8,%2\n\t"
        "dbra %4,1b"
        : "=&d"(index), "+&d"(u), "+&d"(v), "+&a"(dst), "+&d"(count)
        : "0"(0), "a"(tex), "d"(du), "d"(dv)
        : "d7", "cc", "memory" );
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
    int y = points[top].y < bounds.first ? bounds.first : points[top].y;
    if ( bottom > bounds.stop )
    {
        bottom = bounds.stop;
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
    int depth_limit = z_mode == Z_OFF ? 0 : bounds.limit;
    unsigned key = (((uintptr_t)tex>>6)^((uintptr_t)tex>>14)) & 1023;
    int solid = tex && solid_tiles[key] == tex;
    if ( depth_active && tile_mask == 0x3f7f )
    {
        uintptr_t second = (uintptr_t)tex + 64;
        solid = solid && solid_tiles[((second>>6)^(second>>14))&1023] == (uint8_t *)second;
    }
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
                draw_span( &l, &r, row, tex, solid, y < bounds.test || y >= depth_limit, y );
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
    if ( z_mode == Z_OFF && !perspective_uv )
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
