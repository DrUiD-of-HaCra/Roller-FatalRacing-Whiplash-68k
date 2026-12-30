#ifndef NO_ZBUFFER

// Duplicate only covered terrain samples, leaving sky and clouds at full resolution.
static void finish_terrain( void )
{
    for ( int y = 0; y < 100; ++y )
    {
        const struct LandLine *line = land_lines + y;
        if ( !line->stop )
        {
            continue;
        }
        int offset = y * 640 + line->start;
        int width = line->stop - line->start;
        uint8 *color = pixels + offset;
        DepthSample *depth = depth_buffer + offset;
        for ( int x = 0; x < width; ++x )
        {
            DepthSample z = depth[x];
            if ( z )
            {
                depth[320+x] = z;
                color[320+x] = color[x];
#ifdef SPAN_STATS
                int target = offset + x + 320;
                int id = span_owner[target-320];
                struct SpanStats *stats = object_log ? &objects[id] : &span_stats[TERRAIN_SPANS];
                ++stats->samples;
                ++stats->written;
                ++stats->z_written;
                ++stats->copied;
                stats->repeated += span_written[target] != 0;
                ++span_written[target];
                span_owner[target] = id;
                if ( stats->y1 < 2 * y + 2 )
                {
                    stats->y1 = 2 * y + 2;
                }
#endif
            }
        }
    }
}
#endif

// Draw the valley floor and the four outer wall strips behind the road.
static void draw_terrain( struct Strip *strip, int s, int next )
{
    if ( no_ground[s] || no_ground[next] )
    {
        return;
    }
    if ( z_mode == Z_HYBRID )
    {
        // Keep Z on intersections with another range of the course.
        bounds.limit = extra_count ? 200 : 0;
    }
    OBJECT_STATS( LAND_OBJ, s, view_depth( road[s][1] ) );
    light_terrain = limits.light_uv;
    prepare_strip( strip, s, next, 1 );
    for ( int k = 0; k < 5; ++k )
    {
        int id = material[s][k+6];
        if ( id < 0 || !visible_face( s*16+8+k ) )
        {
            continue;
        }
        draw_strip( strip, k, id, track_uv[s][k+6], k == 2, MIP_BG );
    }
    light_terrain = 0;
    if ( z_mode == Z_HYBRID )
    {
        bounds = full_rows;
    }
}

// Draw both types of roof and join the banks to their rotated wall tops.
static void draw_walls( int s, int next, int mask, int glass )
{
    if ( glass && limits.hide_glass )
    {
        return;
    }
    OBJECT_STATS( WALL_OBJ, s, view_depth( road[s][1] ) );
    for ( int side = 0; side < 2; ++side )
    {
        const struct Wall *wall = &walls[s][side];
        if ( (mask & (1 << side)) && wall->visible && wall->glass == glass && visible_face( s*16+3+side ) )
        {
            int a = side ? s : next;
            int b = side ? next : s;
            const float *points[] = { walls[a][side].top, walls[b][side].top,
                                      road[b][wall->edge], road[a][wall->edge] };
            draw_track_quad( points, glass ? GLASS_SURFACE : material[s][3+side], glass ? 0 : track_uv[s][3+side], MIP_WALLS );
        }
    }
    if ( !glass && (detail & 4) && material[s][5] >= 0 && visible_face( s*16+5 ) )
    {
        if ( roof_cap[s] )
        {
            const float *cap[] = { terrain[next][1], terrain[next][4], terrain[next][5], terrain[next][0] };
            draw_track_quad( cap, material[s][5], track_uv[s][5], MIP_WALLS );
        }
        if ( roof_cap[next] && material[next][5] >= 0 )
        {
            const float *cap[] = { terrain[s][4], terrain[s][1], terrain[s][0], terrain[s][5] };
            draw_track_quad( cap, material[next][5], track_uv[next][5], MIP_WALLS );
        }
        const float *roof[] = { walls[next][0].top, walls[next][1].top, walls[s][1].top, walls[s][0].top };
        perspective_uv = !limits.flat_walls && material[s][5] < 512 ? (roof_uv ? 1 : -1) : 0;
        reflect_uv( track_uv[s][5] );
        draw_quad( roof, material[s][5], MIP_WALLS );
        reflect_uv( track_uv[s][5] );
        perspective_uv = 0;
    }
}

// Render a section outside the main range only once, behind the local course.
static int visible_section( int step )
{
    if ( step < last_section )
    {
        return step;
    }
    int s = section_index( extra_start + step - last_section );
    return section_index( s - first_section ) < last_section - first_section ? first_section - 1 : s + SECTION_COUNT;
}

#ifndef NO_ZBUFFER

// Keep the nearest sections intact. Group distant surfaces before drawing the near ones.
static void draw_adaptive_land( int start, int stop, int delta, int far )
{
    // The main and extra ranges are each capped at 128 sections, plus five behind.
    int sections[3][MAX_SECTIONS];
    int count[3] = { 0, 0, 0 };
    for ( int step = start; step != stop; step += delta )
    {
        int section = visible_section( step );
        if ( section == first_section - 1 || !in_range( step, limits.scenery ) )
        {
            continue;
        }
        int s = section_index( section );
        int next = section_index( s + 1 );
        if ( no_ground[s] || no_ground[next] )
        {
            continue;
        }
        int group = 2;
        if ( view_depth( road[s][1] ) >= 6000 && view_depth( road[next][1] ) >= 6000 )
        {
            group = attached_land[s] ? 1 : 0;
        }
        sections[group][count[group]++] = step;
    }
    for ( int group = 0; group < 3; ++group )
    {
        if ( !count[group] )
        {
            continue;
        }
        struct Strip strip;
        strip.next = -1;
        strip.row = 0;
        land_pairs = group == 0;
        half_rows = land_pairs;
        land_columns = group == 1 ? (count[0] ? PAIR_MIXED : PAIR_EQUAL) : 0;
        if ( land_pairs )
        {
            memset( land_lines, 0, sizeof( land_lines ) );
        }
        for ( int j = 0; j < count[group]; ++j )
        {
            int step = sections[group][j];
            int s = section_index( visible_section( step ) );
            depth_priority = far - step;
            draw_terrain( &strip, s, section_index( s + 1 ) );
        }
        if ( land_pairs )
        {
            finish_terrain( );
        }
    }
    land_columns = 0;
    land_pairs = 0;
    half_rows = 0;
}
#endif

static int reverse_sections;

// Skid marks use raw depth ties. Preserve their original order while in view.
static int visible_marks( void )
{
    for ( int i = 0; i + 1 < mark_count; ++i )
    {
        const struct TireMark *mark = &marks[(next_mark-1-i)&31];
        if ( !mark->linked )
        {
            continue;
        }
        if ( section_index( mark->section - first_section ) < last_section - first_section ||
             (extra_count && section_index( mark->section - extra_start ) < extra_count) )
        {
            return 1;
        }
    }
    return 0;
}

// Draw the buildings assigned to one visible section.
static void draw_structures( int s, unsigned flags )
{
    if ( limits.hide_buildings )
    {
        return;
    }
    OBJECT_STATS( BUILDING_OBJ, s, view_depth( road[s][1] ) );
    for ( int f = structure_start[s]; (flags&128) && f < structure_start[s+1]; ++f )
    {
        if ( !visible_face( BUILDING_ID + f ) )
        {
            continue;
        }
        const struct StructureFace *face = &structures[f];
        const float *points[] = { face->corners[0], face->corners[1], face->corners[2], face->corners[3] };
        int surface = face->surface;
        if ( limits.flat_buildings && (surface < 512 || surface >= EXPLICIT_MAP) )
        {
            surface = 512 + (surface&255);
        }
        else if ( surface < 512 )
        {
            surface = EXPLICIT_MAP + (surface >= 256 ? 17*257+(surface&255) : surface);
        }
        draw_track_quad( points, surface, face->flags, MIP_BG );
    }
}

// Draw the visible sections across either side of the lap boundary.
static void draw( int mask )
{
    extern int aga_crop;
    SPAN_GROUP( SKY_SPANS );
    unsigned long sky_start = begin_stage( );
    int ground_color = scenery[focus_section].ground;
    float sky_up = axes[2][1] * zoom;
    bounds = visibility ? spans[SKY_ID] : full_rows;
    if ( aga_crop )
    {
        bounds.first = 50;
        bounds.stop = 150;
    }
    for ( int y = bounds.first + (half_rows&bounds.first); y < bounds.stop; y += 1 + half_rows )
    {
        if ( limits.hide_horizon )
        {
            memset( pixels + y * 320, 0x91, 320 );
            continue;
        }
        float up = sky_up + axes[1][1] * (84-y);
        if ( fabsf( axes[0][1] ) < 0.0001f )
        {
            memset( pixels + y * 320, up > 0 ? 0x91 : ground_color, 320 );
        }
        else
        {
            int split = (int)( fminf( 320, fmaxf( 0, 159 - up / axes[0][1] ) ) );
            memset( pixels + y * 320, axes[0][1] < 0 ? 0x91 : ground_color, split );
            memset( pixels + y * 320 + split, axes[0][1] > 0 ? 0x91 : ground_color, 320 - split );
        }
    }
    terrain_rows = 0;
    terrain_width = 0;
    terrain_active = LAND_AUTO;
    int sprint = !playing_intro && short_view == 2;
    if ( !sprint && !limits.hide_clouds && (detail&4) && bounds.first < bounds.stop )
    {
        draw_clouds( );
    }
    bounds = full_rows;
    end_stage( SKY, sky_start );
    float scale = 1 / sqrtf( fmaxf( 0.000001f, 1 - axes[2][1]*axes[2][1] ) );
    float forward[] = { axes[2][0] * scale, 0, axes[2][2] * scale };
    float right[] = { forward[2], 0, -forward[0] };
    int far = last_section + extra_count - 1;
    int terrain_on = !sprint && (detail&4);
#ifndef NO_ZBUFFER
    if ( terrain_on && !half_rows && !visibility && z_mode == Z_FULL )
    {
        terrain_active = limits.terrain_mode;
        // Reduced terrain modes use fixed 320-wide scratch buffers.
        if ( large_image && !playing_intro && terrain_active != LAND_FRONT )
        {
            terrain_active = LAND_AUTO;
        }
    }
#endif
#if defined( DEPTH16 ) || defined( MAKE_VISIBILITY )
    if ( terrain_active == LAND_FRONT )
    {
        terrain_active = LAND_AUTO;
    }
#endif
    if ( terrain_active == LAND_FRONT && !playing_intro && visible_marks( ) )
    {
        terrain_active = LAND_AUTO;
    }
    int front = terrain_active == LAND_FRONT;
    int ascending = reverse_sections != front;
    int start = ascending ? first_section : far;
    int stop = ascending ? far + 1 : first_section - 1;
    int delta = ascending ? 1 : -1;
    struct Strip strip;
    strip.next = -1;
    strip.row = 0;
#ifdef MAKE_VISIBILITY
    memset( owners, -1, sizeof( owners ) );
#endif
    scrptr = pixels;
    scrptr1 = pixels + winw;
    if ( large_image && !playing_intro )
    {
        begin_large_raster( );
    }
#ifndef NO_ZBUFFER
    // Native races clear large_depth in begin_large_raster. Only the base raster uses depth_buffer.
    else if ( z_mode != Z_OFF && aga_crop )
    {
        for ( int y = 50; y < 150; y += 1 + half_rows )
        {
            memset( depth_buffer + y * 320 + 80, 0, 160 * sizeof( depth_buffer[0] ) );
        }
    }
    else if ( z_mode != Z_OFF && half_rows )
    {
        for ( int y = 0; y < 200; y += 2 )
        {
            memset( depth_buffer + y * 320, 0, 320 * sizeof( depth_buffer[0] ) );
        }
    }
    else if ( z_mode != Z_OFF )
    {
        memset( depth_buffer, 0, sizeof( depth_buffer ) );
    }
#endif
#ifndef NO_ZBUFFER
    if ( terrain_active == LAND_ADAPT )
    {
        SPAN_GROUP( TERRAIN_SPANS );
        unsigned long ground = begin_stage( );
        draw_adaptive_land( start, stop, delta, far );
        end_stage( TERRAIN, ground );
    }
    else
#endif
    if ( front )
    {
        terrain_width = 320;
        terrain_rows = 200;
    }
    else if ( terrain_on )
    {
        SPAN_GROUP( TERRAIN_SPANS );
        unsigned long ground = begin_stage( );
        terrain_width = 320;
#ifndef NO_ZBUFFER
        // At this point only terrain can populate the freshly cleared depth buffer.
        land_pairs = terrain_active == LAND_ROWS;
        land_columns = terrain_active == LAND_COLUMNS ? PAIR_EQUAL : 0;
        if ( land_columns )
        {
            terrain_width = 160;
        }
        if ( land_pairs )
        {
            memset( land_lines, 0, sizeof( land_lines ) );
            half_rows = 1;
        }
#endif
        terrain_rows = half_rows ? 100 : 200;
        for ( int i = start; i != stop; i += delta )
        {
            int section = visible_section( i );
            if ( section != first_section - 1 && in_range( i, limits.scenery ) )
            {
                depth_priority = far - i;
                int s = section_index( section );
                // Detached terrain belongs behind the entire course.
                if ( z_mode != Z_FULL ? !attached_land[s] : (!visibility || visibility[2*s+1]) )
                {
                    draw_terrain( &strip, s, section_index( s + 1 ) );
                }
            }
        }
#ifndef NO_ZBUFFER
        land_columns = 0;
        if ( land_pairs )
        {
            half_rows = 0;
            land_pairs = 0;
            finish_terrain( );
        }
#endif
        end_stage( TERRAIN, ground );
    }
    struct Strip roadside;
    roadside.next = -1;
    roadside.row = 0;
    int building_step = far;
    strip.next = -1;
    for ( int step = start; step != stop; step += delta )
    {
        // Large buildings can extend into the next section. Paint them before its
        // roadside panels, even across a skipped section in the extra view range.
        if ( z_mode != Z_FULL && (detail&4) )
        {
            unsigned long props = begin_stage( );
            while ( building_step >= first_section && building_step >= step - 1 )
            {
                int anchor = visible_section( building_step );
                --building_step;
                if ( anchor != first_section - 1 && in_range( building_step + 1, limits.scenery ) )
                {
                    int id = section_index( anchor );
                    if ( structure_start[id+1] - structure_start[id] > 1 )
                    {
                        depth_priority = far - building_step - 1;
                        draw_structures( id, 255 );
                    }
                }
            }
            end_stage( PROPS, props );
        }
        int section = visible_section( step );
        if ( section == first_section - 1 )
        {
            continue;
        }
        int s = section_index( section );
        unsigned flags = visibility ? visibility[2*s] : 255;
        int road_visible = in_range( step, limits.road );
        int show_props = (detail&4) && in_range( step, limits.scenery );
        if ( !flags || (!road_visible && !show_props) )
        {
            continue;
        }
        int next = section_index( s + 1 );
        unsigned long part = begin_stage( );
        depth_priority = far - step;
        if ( front && show_props )
        {
            SPAN_GROUP( TERRAIN_SPANS );
            early_span = 1;
            draw_terrain( &roadside, s, next );
            early_span = 0;
            end_stage( TERRAIN, part );
            part = begin_stage( );
        }
        if ( z_mode != Z_FULL )
        {
            if ( show_props )
            {
                draw_billboard( s, right, forward );
                if ( !sprint && attached_land[s] )
                {
                    end_stage( PROPS, part );
                    part = begin_stage( );
                    SPAN_GROUP( TERRAIN_SPANS );
                    draw_terrain( &roadside, s, next );
                    end_stage( TERRAIN, part );
                    part = begin_stage( );
                }
            }
            end_stage( PROPS, part );
            part = begin_stage( );
        }
        SPAN_GROUP( ROAD_SPANS );
        OBJECT_STATS( ROAD_OBJ, s, view_depth( road[s][1] ) );
        if ( road_visible && (flags&7) )
        {
            prepare_strip( &strip, s, next, 0 );
        }
        if ( z_mode == Z_OFF )
        {
            // Both sides of the road are visible on loops.
            double_sided = 1;
        }
        for ( int e = 0; e < (road_visible ? 3 : 0); ++e )
        {
            if ( material[s][e] < 0 || !visible_face( s*16+e ) )
            {
                continue;
            }
            if ( z_mode == Z_HYBRID )
            {
                // Only the center may bypass Z. Both shoulders still occlude walls.
                bounds.limit = e == 1 && !extra_count ? 0 : 200;
            }
            draw_strip( &strip, e, material[s][e], track_uv[s][e], 1, MIP_ROAD );
            if ( z_mode == Z_HYBRID )
            {
                bounds = full_rows;
            }
        }
        if ( z_mode == Z_OFF )
        {
            double_sided = 0;
        }
        end_stage( ROAD, part );
        if ( z_mode != Z_FULL )
        {
            // Single panels sit in front of their own verge and behind the barrier.
            if ( show_props && structure_start[s+1] - structure_start[s] == 1 )
            {
                part = begin_stage( );
                draw_structures( s, flags );
                end_stage( PROPS, part );
            }
        }
        else
        {
            part = begin_stage( );
            SPAN_GROUP( PROP_SPANS );
            if ( show_props )
            {
                // In FRONT, nearby geometry often covers entire building spans.
                early_span = front;
                draw_structures( s, flags );
                early_span = 0;
                if ( visible_face( s*16+6 ) )
                {
                    draw_billboard( s, right, forward );
                }
            }
            end_stage( PROPS, part );
        }
        if ( !road_visible )
        {
            continue;
        }
        if ( !playing_intro && mark_count && !flight_path[s].gap )
        {
            draw_marks( s );
        }
        part = begin_stage( );
        SPAN_GROUP( WALL_SPANS );
        draw_walls( s, next, mask, 0 );
        end_stage( WALLS, part );
    }
#ifdef MAKE_VISIBILITY
    finish_visibility( );
    object_id = -1;
#endif
    bounds = full_rows;
    if ( detail & 1 )
    {
        unsigned long part = begin_stage( );
        SPAN_GROUP( CAR_SPANS );
        // Shade the completed road before drawing the entire field.
        for ( int i = 0; i < car_count; ++i )
        {
            if ( !limits.hide_shadows && cars[i].count && !flight_path[cars[i].section].gap && !(playing_intro && cars[i].airborne) )
            {
                unsigned long raster = begin_stage( );
                depth_priority = far - cars[i].draw_at;
#ifdef MAKE_VISIBILITY
                active_car = 1u << i;
#endif
                OBJECT_STATS( SHADOW_OBJ, i, cars[i].distance );
                if ( sending )
                {
                    const float *corners[] = { shadow_points[i][0], shadow_points[i][1], shadow_points[i][2], shadow_points[i][3] };
                    submit_world( corners, depth_key( cars[i].distance ), NULL, -2 );
                }
                else
                {
                    depth_face( &cars[i].shadow, cars[i].shadow_z, NULL, -2 );
                }
                ++perf.flat;
                end_stage( FLAT, raster );
            }
        }
        for ( int slot = 0; slot < car_count; ++slot )
        {
            int i = order[slot];
#ifdef MAKE_VISIBILITY
            active_car = 1u << i;
#endif
            OBJECT_STATS( CAR_OBJ, i, cars[i].distance );
            if ( cars[i].near_body )
            {
                depth_priority = far - cars[i].draw_at;
                draw_close_model( i, cars[i].model, cars[i].near_vertices );
            }
            if ( cars[i].count )
            {
                depth_priority = far - cars[i].draw_at;
                for ( int j = 0; (!sending || !in_batch[i]) && j < cars[i].count; ++j )
                {
                    int index = cars[i].sorted[j];
                    const float *z = cars[i].face_z[index];
                    tPolyParams face = cars[i].faces[index];
                    unsigned int id = face.iSurfaceType & 255;
                    if ( z_mode == Z_OFF )
                    {
                        double_sided = face.iSurfaceType & (SURFACE_FLAG_FLIP_BACKFACE|SURFACE_FLAG_BACK);
                    }
                    if ( cars[i].sprite )
                    {
                        unsigned long raster = begin_stage( );
                        draw_sprite( &face, z, cars[i].sprite );
                        ++perf.textured;
                        end_stage( TEX, raster );
                    }
                    else if ( (detail & 2) && (face.iSurfaceType & 256) && id < 54 )
                    {
                        int flags = !!(face.iSurfaceType&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(face.iSurfaceType&SURFACE_FLAG_FLIP_VERT);
                        unsigned long raster = begin_stage( );
                        reflect_uv( flags );
                        int map = 257 * (1+cars[i].model) + id;
                        mapped_face( &face, z, mapsel[map], map, MIP_CARS );
                        reflect_uv( flags );
                        ++perf.textured;
                        end_stage( TEX, raster );
                    }
                    else
                    {
                        unsigned long raster = begin_stage( );
                        depth_face( &face, z, NULL, id );
                        ++perf.flat;
                        end_stage( FLAT, raster );
                    }
                }
                if ( z_mode == Z_OFF )
                {
                    double_sided = 0;
                }
                damage_trail( i );
                if ( !playing_intro && !flying[i] && (i ? effect_time < brake_until[i] : braking) &&
                     cars[i].distance > 1100 && cars[i].distance < 32000 )
                {
                    for ( int j = 0; j < 2; ++j )
                    {
                        tPoint lamp = cars[i].lamps[j];
                        if ( (unsigned)lamp.x < 320 && (unsigned)lamp.y < 200 &&
                             effect_visible( lamp.x, lamp.y, sample_depth( depth_key( cars[i].distance - 900 ) ) ) )
                        {
                            dot( lamp.x, lamp.y, 0xe7 );
                        }
                    }
                }
                if ( !playing_intro && !i && !flying[0] && sparks > 0 )
                {
                    float age = 0.35f - sparks;
                    for ( int j = 0; j < 14; ++j )
                    {
                        tPoint lamp = cars[0].lamps[j%2];
                        int x = lamp.x + (int)( (j%2 ? 1 : -1) * (30+j*6) * age );
                        int y = lamp.y + (int)( age * (260*age-60-(j%5)*16) );
                        dot( x, y, 0xe7 + j % 3 );
                    }
                }
                if ( !playing_intro && i == 0 && !flying[0] && (dust_time > 0 || slipping) )
                {
                    for ( int j = 0; j < 12; ++j )
                    {
                        tPoint lamp = cars[i].lamps[j%2];
                        int age = slipping ? next_mark % 12 : (int)( (0.8f-dust_time)*24 );
                        dot( lamp.x + (j%2 ? 1 : -1)*(j%4+age/2), lamp.y - (j*7+age)%11, 0x78 + j%4 );
                    }
                }
            }
        }
        end_stage( CARS, part );
    }
#ifdef MAKE_VISIBILITY
    active_car = 0;
#endif
    SPAN_GROUP( WALL_SPANS );
    if ( glass_count )
    {
        unsigned long part = begin_stage( );
        for ( int i = far; i >= first_section; --i )
        {
            int section = visible_section( i );
            if ( section != first_section - 1 && in_range( i, limits.road ) )
            {
                depth_priority = far - i;
                draw_walls( section_index( section ), section_index( section + 1 ), mask, 1 );
            }
        }
        end_stage( WALLS, part );
    }
}
