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
    prepare_strip( strip, s, next, 1 );
    for ( int k = 0; k < 5; ++k )
    {
        int id = material[s][k+6];
        if ( id < 0 || !visible_face( s*16+8+k ) )
        {
            continue;
        }
        draw_strip( strip, k, id, track_uv[s][k+6], k == 2 );
    }
    if ( z_mode == Z_HYBRID )
    {
        bounds = full_rows;
    }
}

// Draw both types of roof and join the banks to their rotated wall tops.
static void draw_walls( int s, int next, int mask, int glass )
{
    for ( int side = 0; side < 2; ++side )
    {
        const struct Wall *wall = &walls[s][side];
        if ( (mask & (1 << side)) && wall->visible && wall->glass == glass && visible_face( s*16+3+side ) )
        {
            int a = side ? s : next;
            int b = side ? next : s;
            const float *points[] = { walls[a][side].top, walls[b][side].top,
                                      road[b][wall->edge], road[a][wall->edge] };
            draw_track_quad( points, glass ? GLASS_SURFACE : material[s][3+side], glass ? 0 : track_uv[s][3+side] );
        }
    }
    if ( !glass && (detail & 4) && material[s][5] >= 0 && visible_face( s*16+5 ) )
    {
        if ( roof_cap[s] )
        {
            const float *cap[] = { terrain[next][1], terrain[next][4], terrain[next][5], terrain[next][0] };
            draw_track_quad( cap, material[s][5], track_uv[s][5] );
        }
        if ( roof_cap[next] && material[next][5] >= 0 )
        {
            const float *cap[] = { terrain[s][4], terrain[s][1], terrain[s][0], terrain[s][5] };
            draw_track_quad( cap, material[next][5], track_uv[next][5] );
        }
        const float *roof[] = { walls[next][0].top, walls[next][1].top, walls[s][1].top, walls[s][0].top };
        perspective_uv = textures && material[s][5] < 512 ? (roof_uv ? 1 : -1) : 0;
        reflect_uv( track_uv[s][5] );
        draw_quad( roof, material[s][5] );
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

static int reverse_sections;

// Draw the buildings assigned to one visible section.
static void draw_structures( int s, unsigned flags )
{
    for ( int f = structure_start[s]; (flags&128) && f < structure_start[s+1]; ++f )
    {
        if ( !visible_face( BUILDING_ID + f ) )
        {
            continue;
        }
        const struct StructureFace *face = &structures[f];
        const float *points[] = { face->corners[0], face->corners[1], face->corners[2], face->corners[3] };
        draw_track_quad( points, face->surface, face->flags );
    }
}

// Draw the visible sections across either side of the lap boundary.
static void draw( int mask )
{
    SPAN_GROUP( SKY_SPANS );
    unsigned long sky_start = begin_stage( );
    int ground_color = scenery[focus_section].ground;
    float sky_up = axes[2][1] * zoom;
    bounds = visibility ? spans[SKY_ID] : full_rows;
    for ( int y = bounds.first + (half_rows&bounds.first); y < bounds.stop; y += 1 + half_rows )
    {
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
    int sprint = !playing_intro && short_view == 2;
    if ( !sprint && (detail&4) && bounds.first < bounds.stop )
    {
        draw_clouds( );
    }
    bounds = full_rows;
    end_stage( SKY, sky_start );
    float scale = 1 / sqrtf( fmaxf( 0.000001f, 1 - axes[2][1]*axes[2][1] ) );
    float forward[] = { axes[2][0] * scale, 0, axes[2][2] * scale };
    float right[] = { forward[2], 0, -forward[0] };
    int far = last_section + extra_count - 1;
    int start = reverse_sections ? first_section : far;
    int stop = reverse_sections ? far + 1 : first_section - 1;
    int delta = reverse_sections ? 1 : -1;
    struct Strip strip;
    strip.next = -1;
    strip.row = 0;
#ifndef NO_ZBUFFER
    if ( z_mode != Z_OFF && half_rows )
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
#ifdef MAKE_VISIBILITY
    memset( owners, -1, sizeof( owners ) );
#endif
    scrptr = pixels;
    scrptr1 = pixels + winw;
    if ( !sprint && (detail&4) )
    {
        SPAN_GROUP( TERRAIN_SPANS );
        unsigned long ground = begin_stage( );
        for ( int i = start; i != stop; i += delta )
        {
            int section = visible_section( i );
            if ( section != first_section - 1 )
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
        end_stage( PROPS, ground );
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
                if ( anchor != first_section - 1 )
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
        if ( !flags )
        {
            continue;
        }
        int next = section_index( s + 1 );
        unsigned long part = begin_stage( );
        depth_priority = far - step;
        if ( z_mode != Z_FULL )
        {
            if ( detail & 4 )
            {
                draw_billboard( s, right, forward );
                if ( !sprint && attached_land[s] )
                {
                    draw_terrain( &roadside, s, next );
                }
            }
            end_stage( PROPS, part );
            part = begin_stage( );
        }
        SPAN_GROUP( ROAD_SPANS );
        if ( flags & 7 )
        {
            prepare_strip( &strip, s, next, 0 );
        }
        if ( z_mode == Z_OFF )
        {
            // Both sides of the road are visible on loops.
            double_sided = 1;
        }
        for ( int e = 0; e < 3; ++e )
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
            draw_strip( &strip, e, material[s][e], track_uv[s][e], 1 );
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
            if ( (detail&4) && structure_start[s+1] - structure_start[s] == 1 )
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
            if ( detail & 4 )
            {
                draw_structures( s, flags );
                if ( visible_face( s*16+6 ) )
                {
                    draw_billboard( s, right, forward );
                }
            }
            end_stage( PROPS, part );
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
            if ( cars[i].count && !flight_path[cars[i].section].gap && !(playing_intro && cars[i].airborne) )
            {
                unsigned long raster = begin_stage( );
                depth_priority = far - cars[i].draw_at;
#ifdef MAKE_VISIBILITY
                active_car = 1u << i;
#endif
                depth_face( &cars[i].shadow, cars[i].shadow_z, NULL, -2 );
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
            if ( cars[i].near_body )
            {
                depth_priority = far - cars[i].draw_at;
                draw_close_model( i, cars[i].model, cars[i].near_vertices );
            }
            if ( cars[i].count )
            {
                depth_priority = far - cars[i].draw_at;
                for ( int j = 0; j < cars[i].count; ++j )
                {
                    int index = cars[i].sorted[j];
                    const float *z = cars[i].face_z[index];
                    tPolyParams face = cars[i].faces[index];
                    unsigned int id = face.iSurfaceType & 255;
                    if ( z_mode == Z_OFF )
                    {
                        double_sided = face.iSurfaceType & (SURFACE_FLAG_FLIP_BACKFACE|SURFACE_FLAG_BACK);
                    }
                    if ( (detail & 2) && (face.iSurfaceType & 256) && id < 54 )
                    {
                        int flags = !!(face.iSurfaceType&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(face.iSurfaceType&SURFACE_FLAG_FLIP_VERT);
                        unsigned long raster = begin_stage( );
                        reflect_uv( flags );
                        depth_face( &face, z, mapsel[257*(1+cars[i].model)+id], 0 );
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
                             depth_passes( lamp.y * 320 + lamp.x, sample_depth( depth_key( cars[i].distance - 900 ) ) ) )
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
            if ( section != first_section - 1 )
            {
                depth_priority = far - i;
                draw_walls( section_index( section ), section_index( section + 1 ), mask, 1 );
            }
        }
        end_stage( WALLS, part );
    }
}
