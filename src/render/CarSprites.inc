// Select one of eight camera directions in the car's local horizontal plane.
static const float sprite_angles[8][2] =
{
    { 1, 0 }, { 0.707107f, 0.707107f }, { 0, 1 }, { -0.707107f, 0.707107f },
    { -1, 0 }, { -0.707107f, -0.707107f }, { 0, -1 }, { 0.707107f, -0.707107f }
};

// Project one original model into a transparent tile before clearing the scene.
static const struct SpriteTile *sprite_tile( int driver, int model_id, int angle )
{
#ifdef NO_ZBUFFER
    return NULL;
#else
    static uint8 *pages[MODELS][2][2];
    static struct SpriteTile cache[MODELS][2][8];
    int variant = playing_intro ? (driver&1) : driver / MODELS;
    uint8 **page = &pages[model_id][variant][angle/4];
    if ( !*page )
    {
        *page = calloc( 1, 16384 );
        if ( !*page )
        {
            return NULL;
        }
    }
    uint8 *tile = *page + (angle%4) * 64;
    struct SpriteTile *image = &cache[model_id][variant][angle];
    if ( image->texture )
    {
        return image;
    }
    image->texture = tile;
    image->x0 = 63;
    image->y0 = 63;
    const tCarDesign *model = &CarDesigns[model_id];
    float c = sprite_angles[angle][0], s = sprite_angles[angle][1];
    tPoint xy[88];
    float depths[88];
    for ( int i = 0; i < model->byNumCoords; ++i )
    {
        tVec3 v = model->pCoords[i];
        xy[i].x = (int)( 32.5f + (s*v.fX-c*v.fY) / 32 );
        xy[i].y = (int)( 32.5f - (v.fZ-240) / 32 );
        depths[i] = 4096 + c * v.fX + s * v.fY;
        // Bound the quad with one texel of padding for edge rounding.
        if ( xy[i].x <= image->x0 )
        {
            image->x0 = xy[i].x > 0 ? xy[i].x - 1 : 0;
        }
        if ( xy[i].x >= image->x1 )
        {
            image->x1 = xy[i].x < 64 ? xy[i].x + 1 : 64;
        }
        if ( xy[i].y <= image->y0 )
        {
            image->y0 = xy[i].y > 0 ? xy[i].y - 1 : 0;
        }
        if ( xy[i].y >= image->y1 )
        {
            image->y1 = xy[i].y < 64 ? xy[i].y + 1 : 64;
        }
    }
    struct Rows saved_rows = bounds;
    int saved_half = half_rows;
    uint8 *saved_pixels = scrptr;
    int saved_priority = depth_priority;
#ifdef SWITCHABLE_Z
    int saved_mode = z_mode;
    z_mode = Z_FULL;
#endif
#ifdef SPAN_STATS
    struct SpanStats scratch = { 0 };
    struct SpanStats *saved_stats = current_stats;
    current_stats = &scratch;
#endif
    bounds = (struct Rows){ 0, 64, 0, 64 };
    half_rows = 0;
    winw = 64;
    winh = 64;
    scrptr = pixels;
    depth_priority = 0;
    memset( pixels, 0, 4096 );
    memset( depth_buffer, 0, 4096 * sizeof( depth_buffer[0] ) );
    for ( int i = 0; i < model->byNumPols; ++i )
    {
        const tPolygon *polygon = &model->pPols[i];
        if ( polygon->uiTex & SURFACE_FLAG_SKIP_RENDER )
        {
            continue;
        }
        unsigned surface = car_surface( model, driver, polygon->uiTex );
        int id = surface & 255;
        tPolyParams face;
        face.uiNumVerts = 4;
        face.iSurfaceType = surface;
        float z[4];
        for ( int j = 0; j < 4; ++j )
        {
            int v = polygon->verts[j];
            face.vertices[j] = xy[v];
            z[j] = depths[v];
        }
        int flags = !!(surface&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(surface&SURFACE_FLAG_FLIP_VERT);
        uint8 *texture = (surface&256) && id < 54 ? mapsel[257*(1+model_id)+id] : NULL;
        reflect_uv( flags );
        depth_face( &face, z, texture, id );
        reflect_uv( flags );
    }
    for ( int y = 0; y < 64; ++y )
    {
        memcpy( tile + y * 256, pixels + y * 64, 64 );
    }
    bounds = saved_rows;
    half_rows = saved_half;
    winw = 320;
    winh = 200;
    scrptr = saved_pixels;
    depth_priority = saved_priority;
#ifdef SWITCHABLE_Z
    z_mode = saved_mode;
#endif
#ifdef SPAN_STATS
    current_stats = saved_stats;
    memset( span_written, 0, 4096 * sizeof( span_written[0] ) );
#endif
    return image;
#endif
}

// Keep the billboard facing the camera and rotate its up axis with the banking.
static int sprite_car( struct PreparedCar *car, const struct IntroCar *pose, int driver )
{
    float along = 0, left = 0, u = 0, v = 0;
    for ( int k = 0; k < 3; ++k )
    {
        float ray = car->center[k] - eye[k];
        along += ray * pose->basis[0][k];
        left += ray * pose->basis[1][k];
        u += axes[0][k] * pose->basis[2][k];
        v += axes[1][k] * pose->basis[2][k];
    }
    float norm = u * u + v * v;
    if ( norm < 0.75f || car->airborne )
    {
        return 0;
    }
    float best = -1;
    int angle = 0;
    for ( int i = 0; i < 8; ++i )
    {
        float score = along * sprite_angles[i][0] + left * sprite_angles[i][1];
        if ( score > best )
        {
            best = score;
            angle = i;
        }
    }
    car->sprite = sprite_tile( driver, car->model, angle );
    if ( !car->sprite )
    {
        return 0;
    }
    tPoint origin = project_depth( car->center, car->distance );
    float scale = zoom / car->distance;
    float texel = 32 * scale / sqrtf( norm );
    const struct SpriteTile *tile = car->sprite;
    float cx = origin.x + 240 * u * scale;
    float cy = origin.y - 240 * v * scale;
    tPolyParams *face = car->faces;
    face->uiNumVerts = 4;
    face->iSurfaceType = 0;
    for ( int i = 0; i < 4; ++i )
    {
        float side = ((i == 0 || i == 3 ? tile->x1 : tile->x0)-32) * texel;
        float up = (32-(i < 2 ? tile->y0 : tile->y1)) * texel;
        face->vertices[i].x = (int)( cx + side * v + up * u + 0.5f );
        face->vertices[i].y = (int)( cy + side * u - up * v + 0.5f );
        car->face_z[0][i] = car->distance * 0.97f;
    }
    car->count = 1;
    car->sorted[0] = 0;
    ++perf.commands;
    return 1;
}

// Apply the cropped tile coordinates only for this billboard.
static void draw_sprite( tPolyParams *face, const float *z, const struct SpriteTile *tile )
{
    ++perf.sprite_calls;
    startsx[0] = startsx[3] = (tile->x1<<16) - 4096;
    startsx[1] = startsx[2] = tile->x0 << 16;
    startsy[0] = startsy[1] = tile->y0 << 16;
    startsy[2] = startsy[3] = (tile->y1<<16) - 4096;
    double_sided = 1;
    depth_face( face, z, tile->texture, 0 );
    double_sided = 0;
    startsx[0] = startsx[3] = startsy[2] = startsy[3] = 0x3ff000;
    startsx[1] = startsx[2] = startsy[0] = startsy[1] = 0;
}

// Rotate the selected original car in a preview that fits the existing race buffer.
const unsigned char *garage_model( int model_id, float angle, int large )
{
#ifdef NO_ZBUFFER
    return NULL;
#else
    const tCarDesign *model = &CarDesigns[model_id];
    int width = large ? 320 : 176;
    int height = large ? 200 : 112;
    float c = cosf( angle ), s = sinf( angle );
    tPoint xy[88];
    float depths[88];
    int driver = 0;
    for ( int i = 0; i < model->byNumCoords; ++i )
    {
        tVec3 v = model->pCoords[i];
        float z = c * v.fX + s * v.fY;
        float up = v.fZ - 220;
        depths[i] = 3300 + z * 0.94f - up * 0.342f;
        float scale = (large ? 462 : 258) / depths[i];
        xy[i].x = (int)( width / 2 + (s*v.fX-c*v.fY) * scale );
        xy[i].y = (int)( height / 2 - (up*0.94f+z*0.342f) * scale );
    }
    extern int sending;
    int old_send = sending, old_mips = mip_limit;
    sending = 0;
    mip_limit = 0;

    struct Rows saved_rows = bounds;
    int saved_half = half_rows;
    uint8 *saved_pixels = scrptr;
    int saved_priority = depth_priority;
#ifdef SWITCHABLE_Z
    int saved_mode = z_mode;
    z_mode = Z_FULL;
#endif
#ifdef SPAN_STATS
    struct SpanStats scratch = { 0 };
    struct SpanStats *saved_stats = current_stats;
    current_stats = &scratch;
#endif
    bounds = (struct Rows){ 0, height, 0, width };
    half_rows = 0;
    winw = width;
    winh = height;
    scrptr = pixels;
    depth_priority = 0;
    memset( pixels, 0, width * height );
    memset( depth_buffer, 0, width * height * sizeof( depth_buffer[0] ) );
    for ( int i = 0; i < model->byNumPols; ++i )
    {
        const tPolygon *polygon = &model->pPols[i];
        if ( polygon->uiTex & SURFACE_FLAG_SKIP_RENDER )
        {
            continue;
        }
        unsigned surface = car_surface( model, driver, polygon->uiTex );
        int id = surface & 255;
        tPolyParams face;
        face.uiNumVerts = 4;
        face.iSurfaceType = surface;
        float z[4];
        for ( int j = 0; j < 4; ++j )
        {
            int v = polygon->verts[j];
            face.vertices[j] = xy[v];
            z[j] = depths[v];
        }
        int flags = !!(surface&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(surface&SURFACE_FLAG_FLIP_VERT);
        uint8 *texture = (surface&256) && id < 54 ? mapsel[257*(1+model_id)+id] : NULL;
        reflect_uv( flags );
        depth_face( &face, z, texture, id );
        reflect_uv( flags );
    }
    bounds = saved_rows;
    half_rows = saved_half;
    winw = 320;
    winh = 200;
    scrptr = saved_pixels;
    depth_priority = saved_priority;
#ifdef SWITCHABLE_Z
    z_mode = saved_mode;
#endif
#ifdef SPAN_STATS
    current_stats = saved_stats;
    memset( span_written, 0, width * height * sizeof( span_written[0] ) );
#endif
    sending = old_send;
    mip_limit = old_mips;
    return pixels;
#endif
}
