#include "Depth.h"
unsigned char shade_levels[2][256];

int depth_priority;
int perspective_uv;
unsigned tile_mask = 0x3f3f;
static int weighted_u[4], weighted_v[4];
int depth_buffer[320 * 200];
static int vertex_q[4];
static int depth_active, flat_color;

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

// Sample a clipped span from one tile or a horizontal pair.
static inline void draw_span( const struct Edge *left, const struct Edge *right, uint8_t *row, const uint8_t *tex, int solid, int direct_span )
{
    int x0 = left->x / 8192;
    int x1 = right->x / 8192;
    int first = x0 < 0 ? 0 : x0;
    int end = x1 > winw ? winw : x1;
    if ( first >= end )
    {
        return;
    }
    if ( !tex && direct_span && flat_color >= 0 )
    {
        memset( row + first, flat_color, end - first );
        return;
    }
    int width = x1 - x0;
    int du = (right->u-left->u) / width;
    int dv = (right->v-left->v) / width;
    unsigned u = left->u + (first-x0) * du;
    unsigned v = left->v + (first-x0) * dv;
    uint8_t *dst = row + first;
    if ( depth_active )
    {
        int *buffer = depth_buffer + (dst-scrptr);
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
#ifdef __m68k__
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
            else if ( solid )
            {
                unsigned index;
                int count = count_px - 1;
                __asm__ volatile(
                    "1:\n\t"
                    "move.l %3,%0\n\t"
                    "and.l #-512,%0\n\t"
                    "or.l %11,%0\n\t"
                    "cmp.l (%4),%0\n\t"
                    "blt.s 2f\n\t"
                    "move.l %0,(%4)\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.l %1,%%d7\n\t"
                    "rol.l #8,%%d7\n\t"
                    "move.b %%d7,%0\n\t"
                    "and.w %12,%0\n\t"
                    "move.b (%7,%0.w),(%5)\n"
                    "2:\n\t"
                    "addq.l #4,%4\n\t"
                    "addq.l #1,%5\n\t"
                    "add.l %8,%1\n\t"
                    "add.l %9,%2\n\t"
                    "add.l %10,%3\n\t"
                    "dbra %6,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
                      "+&a"(buffer), "+&a"(dst), "+&d"(count)
                    : "a"(tex), "g"(du), "g"(dv), "g"(dq), "dm"(depth_priority), "dm"((unsigned short)tile_mask)
                    : "d7", "cc", "memory" );
            }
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
            else if ( tex )
            {
                unsigned index, key;
                int count = count_px - 1;
                __asm__ volatile(
                    "1:\n\t"
                    "move.l %3,%0\n\t"
                    "and.l #-512,%0\n\t"
                    "or.l %12,%0\n\t"
                    "cmp.l (%4),%0\n\t"
                    "blt.s 2f\n\t"
                    "move.l %0,%[saved]\n\t"
                    "move.l %2,%0\n\t"
                    "swap %0\n\t"
                    "move.l %1,%%d7\n\t"
                    "rol.l #8,%%d7\n\t"
                    "move.b %%d7,%0\n\t"
                    "and.w %13,%0\n\t"
                    "move.b (%8,%0.w),%0\n\t"
                    "beq.s 2f\n\t"
                    "move.b %0,(%5)\n\t"
                    "move.l %[saved],(%4)\n"
                    "2:\n\t"
                    "addq.l #4,%4\n\t"
                    "addq.l #1,%5\n\t"
                    "add.l %9,%1\n\t"
                    "add.l %10,%2\n\t"
                    "add.l %11,%3\n\t"
                    "dbra %6,1b"
                    : "=&d"(index), "+&d"(u), "+&d"(v), "+&d"(q),
                      "+&a"(buffer), "+&a"(dst), "+&d"(count), [saved] "=&a"(key)
                    : "a"(tex), "g"(du), "g"(dv), "g"(dq), "dm"(depth_priority), "dm"((unsigned short)tile_mask)
                    : "d7", "cc", "memory" );
            }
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
                    if ( direct_span || key >= *buffer )
                    {
                        uint8_t color = tex ? tex[(((v>>16)&0xff00) | (u>>24)) & tile_mask] : flat_color;
                        if ( color || !tex )
                        {
#ifdef MAKE_VISIBILITY
                            owners[dst-scrptr] = object_id;
                            touched_cars |= active_car;
#endif
                            if ( !direct_span )
                            {
                                *buffer = key;
                            }
                            *dst = !tex && flat_color < 0 ? shade_levels[-flat_color-1][*dst] : color;
                        }
                    }
                    ++buffer;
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
#ifdef __m68k__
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
            *dst = color;
        }
        ++dst;
        u += du;
        v += dv;
    }
#endif
}

// Walk convex edges with fixed-point interpolation and preserve transparent texels.
void polyt( tPoint *points, int count, uint8_t *tex )
{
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
    int y = points[top].y < bounds.first ? bounds.first : points[top].y;
    if ( bottom > bounds.stop )
    {
        bottom = bounds.stop;
    }
    if ( (!tex && !depth_active) || hi <= 0 || lo >= winw || y >= winh || bottom <= y )
    {
        return;
    }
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
                draw_span( &l, &r, row, tex, solid, y < bounds.test || y >= bounds.limit );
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
    for ( int i = 0; i < face->uiNumVerts; ++i )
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
