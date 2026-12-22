// Resolve the wheel or paired body variant using the model animation table.
static unsigned car_surface( const tCarDesign *model, int driver, unsigned surface )
{
    if ( !(surface & CAR_FLAG_ANMS_LOOKUP) )
    {
        return surface;
    }
    const tAnimation *animation = &model->pAnms[surface&255];
    int wheel = playing_intro ? recorded[driver].wheel : wheel_frame[driver];
    unsigned variant = playing_intro ? (driver&1) : (driver/MODELS);
    unsigned frame = (surface&255) >= 4 ? variant : wheel;
    return animation->framesAy[frame < animation->uiCount ? frame : 0];
}

int name_x[GRID_SIZE], name_y[GRID_SIZE];
#include "CarSprites.inc"
#include "PrepareMesh.inc"

// Use the complete shell head-on. Exchange the hidden side for two wheels in side views.
static const tCarDesign *reduced_car( int id, const float *center, const float *left, float distance )
{
    enum { POINTS = 14, PANELS = 13 };
    static tCarDesign meshes[MODELS][3];
    static tVec3 points[MODELS][3][POINTS + 8];
    static tPolygon panels[MODELS][3][PANELS];
    float lateral = 0;
    for ( int k = 0; k < 3; ++k )
    {
        lateral += (eye[k]-center[k]) * left[k];
    }
    int side = fabsf( lateral ) < distance * 0.30f ? 0 : (lateral > 0 ? 1 : 2);
    tCarDesign *mesh = &meshes[id][side];
    if ( mesh->pCoords )
    {
        return mesh;
    }

    // Follow the left silhouette from the rear bumper to the nose, then the right.
    static const uint8 source[POINTS] = { 78, 79, 76, 0, 1, 8, 10, 80, 81, 77, 19, 20, 27, 29 };
    // Two side triangles repeat their last corner for the four-point rasterizer.
    static const uint8 corners[PANELS][4] =
    {
        { 8, 1, 0, 7 }, { 9, 2, 1, 8 }, { 10, 3, 2, 9 }, { 11, 4, 3, 10 },
        { 4, 11, 12, 5 }, { 5, 12, 13, 6 }, { 6, 13, 7, 0 },
        { 3, 4, 5, 2 }, { 2, 5, 1, 1 }, { 1, 5, 6, 0 },
        { 11, 10, 9, 12 }, { 12, 9, 8, 8 }, { 12, 8, 7, 13 }
    };
    const tCarDesign *original = &CarDesigns[id];
    int short_body = original->byNumPols == 47;
    int tail = short_body ? 41 : 42;
    int window = short_body ? (original->carType == CAR_MILLION ? 46 : 44) : 45;
    int roof = short_body ? (original->carType == CAR_MILLION ? 44 : 45) : 47;
    int material[PANELS] = { tail + 1, tail, window, roof, 0, 5, short_body ? 23 : 24, 2, 6, 7, 11, 13, 14 };
    *mesh = *original;
    mesh->pCoords = points[id][side];
    mesh->pPols = panels[id][side];
    mesh->byNumCoords = POINTS;
    mesh->byNumPols = 0;
    for ( int i = 0; i < POINTS; ++i )
    {
        mesh->pCoords[i] = original->pCoords[source[i]];
    }
    for ( int i = 0; i < PANELS; ++i )
    {
        if ( (side == 1 && i >= 10) || (side == 2 && i >= 7 && i < 10) )
        {
            continue;
        }
        tPolygon *panel = &mesh->pPols[mesh->byNumPols++];
        memcpy( panel->verts, corners[i], sizeof( panel->verts ) );
        panel->uiTex = original->pPols[material[i]].uiTex;
    }
    if ( side )
    {
        int wheel = (short_body ? 24 : 25) + (side-1) * 2;
        for ( int i = wheel; i < wheel + 2; ++i )
        {
            const tPolygon *tire = &original->pPols[i];
            tPolygon *panel = &mesh->pPols[mesh->byNumPols++];
            panel->uiTex = tire->uiTex;
            for ( int j = 0; j < 4; ++j )
            {
                panel->verts[j] = mesh->byNumCoords;
                mesh->pCoords[mesh->byNumCoords++] = original->pCoords[tire->verts[j]];
            }
        }
    }
    return mesh;
}

// Supply the airborne body transform without lifting the road or shadow.
void flight_pose( int index, int airborne, float height, float pitch, float roll, float heading )
{
    car_heading[index] = heading;
    flying[index] = airborne;
    lift[index] = height;
    air_pitch[index] = pitch;
    air_roll[index] = roll;
}

// Set transient car effects from the simulation before rendering.
void race_effects( int brake, float dust, float heading, float lean )
{
    player_heading = heading;
    player_lean = lean;
    braking = brake;
    dust_time = dust;
}

// Set an indexed pixel only when its effect falls inside the framebuffer.
static void dot( int x, int y, int color )
{
    if ( x >= 0 && x < 320 && y >= 0 && y < 200 )
    {
        effect_pixel( x, y, color, 0, 0 );
    }
}

struct TireMark
{
    float point[2][3];
    int section, linked;
};

static struct TireMark marks[32];
static int next_mark, mark_count, slipping, connected;
static float sparks;

// Reset short-lived effects when changing the track or restarting the race.
void clear_marks( void )
{
    mark_count = 0;
    connected = 0;
    sparks = 0;
}

// Feed the tire contact state and impact time to the renderer.
void tire_effects( int slide, float impact )
{
    slipping = slide;
    sparks = impact;
    if ( !slide )
    {
        connected = 0;
    }
}

// Project the short tire traces back onto the section that received them.
static void draw_marks( int section )
{
    for ( int i = 0; i + 1 < mark_count; ++i )
    {
        const struct TireMark *a = &marks[(next_mark-1-i)&31];
        const struct TireMark *b = &marks[(next_mark-2-i)&31];
        if ( !a->linked || a->section != section )
        {
            continue;
        }
        for ( int wheel = 0; wheel < 2; ++wheel )
        {
            if ( view_depth( a->point[wheel] ) < 1200 || view_depth( b->point[wheel] ) < 1200 )
            {
                continue;
            }
            tPoint p = project( a->point[wheel] );
            tPoint q = project( b->point[wheel] );
            int dx = q.x - p.x;
            int dy = q.y - p.y;
            int steps = abs( dx ) > abs( dy ) ? abs( dx ) : abs( dy );
            if ( steps > 0 && steps < 100 )
            {
                int qa = depth_key( view_depth( a->point[wheel] ) );
                int qb = depth_key( view_depth( b->point[wheel] ) );
                for ( int j = 0; j < steps; ++j )
                {
                    int x = p.x + j * dx / steps;
                    int y = p.y + j * dy / steps;
                    int depth = sample_depth( qa + j * ((qb-qa)/steps) );
                    for ( int k = x; k <= x + 1; ++k )
                    {
                        if ( k >= 0 && k < 320 && y >= 0 && y < 200 && effect_visible( k, y, depth ) )
                        {
                            effect_pixel( k, y, 8, depth, 1 );
                        }
                    }
                }
            }
        }
    }
}

// Supply race positions and independent visibility choices for the next frame.
void race_grid( const float *positions, const float *lanes, int flags )
{
    memcpy( rival_positions, positions, (numcars-1) * sizeof( float ) );
    memcpy( rival_lanes, lanes, (numcars-1) * sizeof( float ) );
    detail = flags;
    live_grid = 1;
}

// Keep a generous margin around the model and its projected shadow.
static int outside_camera( const float *center, float distance, float radius )
{
    float dx = center[0] - eye[0];
    float dy = center[1] - eye[1];
    float dz = center[2] - eye[2];
    float x = dx * axes[0][0] + dy * axes[0][1] + dz * axes[0][2];
    float far = distance + radius;
    if ( (fabsf( x )-radius) * zoom > 162 * far )
    {
        return 1;
    }
    float y = dx * axes[1][0] + dy * axes[1][1] + dz * axes[1][2];
    return (fabsf( y )-radius) * zoom > 118 * far;
}

// Project the original Auto mesh and depth-sort its faces for this camera.
static void prepare_car( struct PreparedCar *car, float progress, float lane )
{
    int driver = (int)( car - cars );
    const struct IntroCar *pose = recorded + driver;
    int model_id = playing_intro ? pose->model : model_for( driver );
    car->model = model_id;
    car->airborne = playing_intro ? pose->airborne : flying[driver];
    const tCarDesign *model = &CarDesigns[model_id];
    int s = (int)progress;
    float fraction = progress - s;
    float center[3];
    if ( playing_intro )
    {
        memcpy( center, pose->center, sizeof( center ) );
    }
    else
    {
        road_point( center, s, fraction, lane );
    }
    name_x[driver] = -1;
    car->section = s;
    car->count = 0;
    car->distance = view_depth( center );
    car->near_body = 0;
    car->sprite = NULL;
    car->reduced = 0;
    int rival = driver != (playing_intro ? intro_driver : 0);
    if ( rival && limits.cars && car->distance > limits.cars * 1000 )
    {
        return;
    }
    if ( section_index( s - first_section ) >= last_section - first_section || car->distance < -900 )
    {
        return;
    }
    if ( (playing_intro || (driver && !car->airborne)) &&
         (!damage_active || condition[driver] >= 32) &&
         outside_camera( center, car->distance, playing_intro ? 1600 : 6000 ) )
    {
        return;
    }
    if ( !playing_intro && driver && car->distance > 1200 && car->distance < 18000 )
    {
        tPoint p = project( center );
        name_x[driver] = p.x;
        name_y[driver] = p.y - (int)( 115000 / car->distance );
    }
    car->near_body = car->distance < 1100;
    int index = section_index( s - first_section );
    struct IntroCar body;
    float heading = 0;
    if ( !playing_intro )
    {
        heading = driver ? (live_grid ? car_heading[driver] : 0) : player_heading;
        vehicle_axes( &body, flight_path[s].yaw, flight_path[s].pitch, road_roll( s, fraction ), heading );
        pose = &body;
    }
    int overlap = fraction * lines[s].length < 950 && index > 0;
    car->draw_at = index <= 6 ? first_section : first_section + index - overlap;
    car->shadow.uiNumVerts = 4;
    car->shadow.iSurfaceType = 8;
    for ( int j = 0; j < 4; ++j )
    {
        float side = j < 2 ? -430 : 430;
        float along = j == 0 || j == 3 ? -750 : 750;
        float ground[3];
        if ( playing_intro )
        {
            side = j < 2 ? -345 : 345;
            along = j == 0 || j == 3 ? -670 : 670;
            float height = 0;
            for ( int k = 0; k < 3; ++k )
            {
                ground[k] = along * pose->basis[0][k] - side * pose->basis[1][k];
                height += ground[k] * pose->normal[k];
            }
            for ( int k = 0; k < 3; ++k )
            {
                ground[k] += center[k] + (8-height) * pose->normal[k];
            }
        }
        else
        {
            for ( int k = 0; k < 3; ++k )
            {
                ground[k] = center[k] + along * pose->basis[0][k] - side * pose->basis[1][k] +
                            8 * pose->basis[2][k];
            }
        }
        float z = view_depth( ground );
        if ( !gpu_active || playing_intro )
        {
            car->shadow.vertices[j] = project_depth( ground, z );
        }
        else
        {
            memcpy( shadow_points[driver][j], ground, sizeof( ground ) );
        }
        car->shadow_z[j] = z * 0.975f;
        if ( j == 0 || j == 3 )
        {
            if ( !playing_intro && !driver && slipping )
            {
                memcpy( marks[next_mark].point[j == 3], ground, sizeof( ground ) );
            }
            if ( !playing_intro && (!driver || effect_time < brake_until[driver]) )
            {
                for ( int k = 0; k < 3; ++k )
                {
                    ground[k] += 260 * pose->basis[2][k];
                }
                car->lamps[j == 3] = project( ground );
            }
        }
    }
    if ( !playing_intro && !driver && slipping )
    {
        marks[next_mark].section = s;
        marks[next_mark].linked = connected;
        connected = 1;
        next_mark = (next_mark+1) & 31;
        if ( mark_count < 32 )
        {
            ++mark_count;
        }
    }
    if ( !playing_intro && car->airborne )
    {
        vehicle_axes( &body, flight_path[s].yaw + heading, air_pitch[driver], air_roll[driver], 0 );
        center[1] += lift[driver];
    }
    else if ( !playing_intro && !driver && player_lean != 0 )
    {
        lean_body( &body, player_lean );
    }
    memcpy( car->center, center, sizeof( center ) );
    memcpy( car->forward, pose->basis[0], sizeof( car->forward ) );
    int distant = rival && limits.model && car->distance >= limits.threshold * 1000;
    if ( distant && (limits.model == MODEL_SPRITE || limits.model == MODEL_CHAIN) &&
         (detail&2) && sprite_car( car, pose, driver ) )
    {
        return;
    }
    if ( rival && !car->airborne && (limits.model == MODEL_CHAIN || limits.model == MODEL_MESH) &&
         car->distance >= mesh_threshold( ) * 1000 )
    {
        model = reduced_car( model_id, center, pose->basis[1], car->distance );
        car->reduced = model->byNumPols;
    }
    if ( gpu_active && !playing_intro && (car->reduced || !distant || car->near_body) && (detail&1) )
    {
        const tCarDesign *lod = model;
        if ( rival && !car->airborne && car->distance >= 14000 && !limits.model )
        {
            lod = reduced_car( model_id, center, pose->basis[1], car->distance );
        }
        car->count = queue_body( driver, pose, center, model_id, lod );
        if ( car->count )
        {
            car->near_body = 0;
            return;
        }
    }
    tPoint screen[88];
    float depth[88];
    for ( int i = 0; i < model->byNumCoords; ++i )
    {
        tVec3 v = model->pCoords[i];
        float world[3];
        for ( int k = 0; k < 3; ++k )
        {
            world[k] = center[k] + v.fX * pose->basis[0][k] + v.fY * pose->basis[1][k] + v.fZ * pose->basis[2][k];
        }
        if ( car->near_body )
        {
            memcpy( car->near_vertices[i], world, sizeof( world ) );
            continue;
        }
        depth[i] = view_depth( world );
        screen[i] = project_depth( world, depth[i] );
    }
    if ( car->near_body )
    {
        return;
    }
    unsigned long command_start = begin_stage( );
    for ( int i = 0; i < model->byNumPols; ++i )
    {
        const tPolygon *polygon = &model->pPols[i];
        if ( polygon->uiTex & SURFACE_FLAG_SKIP_RENDER )
        {
            continue;
        }
        // A projected quad on one row or column cannot produce a span.
        // Keep the first command so the shadow and effects retain their anchor.
        if ( car->count )
        {
            const tPoint *a = screen + polygon->verts[0];
            const tPoint *b = screen + polygon->verts[1];
            const tPoint *c = screen + polygon->verts[2];
            const tPoint *d = screen + polygon->verts[3];
            if ( (a->y == b->y && a->y == c->y && a->y == d->y) ||
                 (a->x == b->x && a->x == c->x && a->x == d->x) )
            {
                continue;
            }
        }
        if ( distant && limits.model == MODEL_SIMPLE && car->count )
        {
            // Drop minor faces only when their projected extent is at most two pixels.
            tPoint a = screen[polygon->verts[0]];
            int corner = 1;
            for ( ; corner < 4; ++corner )
            {
                tPoint b = screen[polygon->verts[corner]];
                if ( abs( b.x - a.x ) > 1 || abs( b.y - a.y ) > 1 )
                {
                    break;
                }
            }
            if ( corner == 4 )
            {
                continue;
            }
        }
        tPolyParams face;
        face.uiNumVerts = 4;
        face.iSurfaceType = car_surface( model, driver, polygon->uiTex );
        float z = 0;
        for ( int j = 0; j < 4; ++j )
        {
            int idx = polygon->verts[j];
            face.vertices[j] = screen[idx];
            car->face_z[car->count][j] = depth[idx] * 0.97f;
            z += depth[idx];
        }
        car->faces[car->count] = face;
        car->depths[car->count] = z;
        car->sorted[car->count] = car->count;
        ++car->count;
    }
    perf.commands += car->count;
    end_stage( COMMANDS, command_start );
    unsigned long sorted = begin_stage( );
    for ( int i = 1; i < car->count; ++i )
    {
        float z = car->depths[i];
        int index = i;
        while ( index > 0 && car->depths[car->sorted[index-1]] < z )
        {
            car->sorted[index] = car->sorted[index-1];
            --index;
        }
        car->sorted[index] = i;
    }
    end_stage( SORT, sorted );
}

// Draw the grid in descending camera distance.
static void sort_grid( void )
{
    unsigned long sorting = begin_stage( );
    for ( int i = 0; i < car_count; ++i )
    {
        int j = i;
        while ( j > 0 && cars[order[j-1]].distance < cars[i].distance )
        {
            order[j] = order[j-1];
            --j;
        }
        order[j] = i;
    }
    end_stage( SORT, sorting );
}

// Place the player and rivals along the centerline, alternating the rival lanes.
static void prepare_grid( int rivals, float player, float lane, float motion )
{
    car_count = rivals + 1;
    if ( close_view >= 2 )
    {
        cars[0].near_body = 0;
        cars[0].count = 0;
        cars[0].distance = 0;
    }
    else
    {
        prepare_car( &cars[0], player, lane );
    }
    for ( int i = 1; i < car_count; ++i )
    {
        float position = 1.5f + i * 1.7f + motion;
        float offset = (i%2) ? -1450.0f : 1450.0f;
        prepare_car( &cars[i], live_grid ? rival_positions[i-1] : position, live_grid ? rival_lanes[i-1] : offset );
    }
    sort_grid( );
}
