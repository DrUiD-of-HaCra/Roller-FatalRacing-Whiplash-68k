#ifdef SPAN_STATS
enum { OBJECT_SLOTS = OBJECT_KINDS * MAX_SECTIONS };
static struct SpanStats objects[OBJECT_SLOTS];
static int object_log;
int object_grid;
static int face_log, face_count, face_object, face_distance;
int face_overflow;
static int parent[OBJECT_SLOTS], reversed_face[OBJECT_SLOTS];

// Reuse the object buffers as a per-polygon log in full-resolution captures.
void select_polygon( int negative )
{
    if ( !face_log || !object_log )
    {
        return;
    }
    if ( face_count >= OBJECT_SLOTS )
    {
        face_overflow = 1;
        return;
    }
    current_id = face_count++;
    parent[current_id] = face_object;
    reversed_face[current_id] = negative;
    current_stats = &objects[current_id];
    current_stats->distance = face_distance;
}

// Keep legacy spancheck totals separate from per-object analysis.
void select_object( int kind, int id, int distance )
{
    if ( !object_log )
    {
        current_stats = &span_stats[span_group];
        return;
    }
    current_id = kind * MAX_SECTIONS + id;
    if ( face_log )
    {
        face_object = current_id;
        face_distance = distance;
        return;
    }
    current_stats = &objects[current_id];
    current_stats->distance = distance;
}

// Clear counters before drawing one scene, excluding the background fill and UI.
void start_objects( void )
{
    memset( objects, 0, sizeof( objects ) );
    memset( span_written, 0, sizeof( span_written ) );
    object_log = 1;
    face_count = 0;
}

// Report the last polygon writer and a complete distribution of writes per pixel.
void finish_objects( int frame )
{
    static const char *names[] = { "cloud", "terrain", "road", "building", "sign", "wall", "car", "shadow" };
    static int header;
    static unsigned histogram[65536];
    if ( face_log )
    {
        if ( !header )
        {
            puts( "frame,kind,id,distance,negative,samples,tested,rejected,written,final,width,height,early" );
            header = 1;
        }
        for ( int i = 0; i < 320 * 200; ++i )
        {
            if ( span_written[i] )
            {
                ++objects[span_owner[i]].final;
            }
        }
        for ( int i = 0; i < face_count; ++i )
        {
            const struct SpanStats *s = &objects[i];
            printf( "%d,%s,%d,%d,%d,%u,%u,%u,%u,%u,%d,%d,%u\n", frame,
                    names[parent[i]/MAX_SECTIONS], parent[i] % MAX_SECTIONS, s->distance,
                    reversed_face[i], s->samples, s->tested, s->rejected, s->written, s->final,
                    s->x1 - s->x0, s->y1 - s->y0, s->early );
        }
        object_log = 0;
        return;
    }
    if ( !header )
    {
        puts( "frame,kind,id,distance,polys,covered,samples,tested,rejected,z_written,transparent,written,repeated,final,width,height,perspective,len1,len2,len3_4,len5_8,len9_16,len17_32,len33_64,len65_320,mesh_faces,copied,early" );
        header = 1;
    }
    int maximum = 0;
    for ( int i = 0; i < 320 * 200; ++i )
    {
        int n = span_written[i];
        ++histogram[n];
        if ( n )
        {
            ++objects[span_owner[i]].final;
        }
        if ( n > maximum )
        {
            maximum = n;
        }
    }
    for ( int i = 0; i <= maximum; ++i )
    {
        if ( histogram[i] )
        {
            printf( "%d,fill,%d,0,0,0,0,0,0,0,0,0,0,%u,0,0,0,0,0,0,0,0,0,0,0,0,0,0\n", frame, i, histogram[i] );
            histogram[i] = 0;
        }
    }
    for ( int i = 0; i < OBJECT_SLOTS; ++i )
    {
        const struct SpanStats *s = &objects[i];
        if ( !s->polygons )
        {
            continue;
        }
        printf( "%d,%s,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%u",
                frame, names[i/MAX_SECTIONS], i % MAX_SECTIONS, s->distance, s->polygons, s->covered,
                s->samples, s->tested, s->rejected, s->z_written, s->samples - s->rejected - s->written,
                s->written, s->repeated, s->final, s->x1 - s->x0, s->y1 - s->y0, s->perspective );
        for ( int j = 0; j < 8; ++j )
        {
            printf( ",%u", s->lengths[j] );
        }
        int faces = 0;
        if ( i / MAX_SECTIONS == CAR_OBJ )
        {
            const struct PreparedCar *car = &cars[i%MAX_SECTIONS];
            faces = car->sprite ? 1 : (car->reduced ? car->reduced : CarDesigns[car->model].byNumPols);
        }
        printf( ",%d,%u,%u\n", faces, s->copied, s->early );
    }
    object_log = 0;
}
#endif
