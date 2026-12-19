enum { SECTION5 = 367, VIS_BYTES = SECTION5 * 2 + 64, BUILDING_ID = SECTION5 * 16 };
enum { FACE_IDS = VIS_BYTES * 8, SKY_ID = FACE_IDS };
static const unsigned char *visibility;
static int masks_ready, order_ready;
static unsigned char mask_bits[VIS_BYTES];
static struct Rows spans[FACE_IDS + 1];
static const struct Rows full_rows = { 0, 200, 0, 200 };
struct Rows bounds = { 0, 200, 0, 200 };

struct Record
{
    unsigned char high, low;
    struct Rows rows;
};

static struct Record records[276167 + INTRO_LAST];
static int positions[INTRO_LAST + 1];

#ifdef MAKE_VISIBILITY
int object_id, owners[320 * 200];
unsigned active_car, touched_cars;
static int testing;

// Extend an exclusive row interval to include the new scanline.
static void include_row( unsigned char *first, unsigned char *stop, int y )
{
    if ( y < *first )
    {
        *first = y;
    }
    if ( y >= *stop )
    {
        *stop = y + 1;
    }
}

// Mark both faces which need depth ordering on this row.
void depth_conflict( int pixel )
{
    if ( testing )
    {
        int ids[] = { object_id, owners[pixel] };
        for ( int i = 0; i < 2; ++i )
        {
            if ( ids[i] >= 0 )
            {
                struct Rows *r = spans + ids[i];
                include_row( &r->test, &r->limit, pixel / 320 );
            }
        }
    }
}

// Bound each visible surface and the uncovered background.
static void finish_visibility( void )
{
    if ( visibility )
    {
        return;
    }
    memset( mask_bits, 0, sizeof( mask_bits ) );
    for ( int i = 0; i <= FACE_IDS; ++i )
    {
        spans[i] = (struct Rows){ 200, 0, 200, 0 };
    }
    for ( int i = 0; i < 320 * 200; ++i )
    {
        int id = owners[i] < 0 ? SKY_ID : owners[i];
        include_row( &spans[id].first, &spans[id].stop, i / 320 );
        if ( id != SKY_ID )
        {
            mask_bits[id>>3] |= 1 << (id&7);
            if ( id >= BUILDING_ID )
            {
                int s = 0;
                while ( structure_start[s+1] <= id - BUILDING_ID )
                {
                    ++s;
                }
                mask_bits[2*s] |= 128;
            }
        }
    }
}

// Store one interval for each visible face and a final background record.
static int emit_ranges( int frame )
{
    int at = positions[frame-1];
    for ( int id = 0; id <= FACE_IDS; ++id )
    {
        if ( id == SKY_ID || (mask_bits[id>>3] & (1<<(id&7))) )
        {
            if ( at >= sizeof( records ) / sizeof( records[0] ) )
            {
                return 0;
            }
            records[at++] = (struct Record){ id >> 8, id & 255, spans[id] };
        }
    }
    positions[frame] = at;
    return 1;
}
#else

// Restore one frame without scanning all the surfaces of the course.
static void select_ranges( int frame )
{
    memset( mask_bits, 0, sizeof( mask_bits ) );
    for ( int i = positions[frame-1]; i < positions[frame]; ++i )
    {
        const struct Record *entry = records + i;
        int id = entry->high * 256 + entry->low;
        spans[id] = entry->rows;
        if ( id < SKY_ID )
        {
            mask_bits[id>>3] |= 1 << (id&7);
        }
    }
}
#endif

// Restrict both edge traversal and depth comparisons to the needed rows.
static inline int visible_face( int id )
{
#ifdef MAKE_VISIBILITY
    object_id = id;
#endif
    check_box = hints && !(hints[id>>3] & (1<<(id&7)));
    if ( !visibility )
    {
        return 1;
    }
    if ( !(visibility[id>>3] & (1<<(id&7))) )
    {
        return 0;
    }
    bounds = spans[id];
    if ( !order_ready )
    {
        bounds.test = 0;
        bounds.limit = 200;
    }
    return 1;
}
