// ROLLER time trials run five laps with a single competitor.
static int lap_limit( void )
{
    return numcars == 1 ? 5 : 3;
}

// Locate the service strip under the car, including tracks with a central strip.
static int pit_strip( int s, float lane )
{
    const struct RacingLine *line = &lines[s];
    unsigned flags = lane < -line->width ? line->left : lane > line->width ? line->right : line->flags;
    return (flags & SURFACE_FLAG_PIT) && !(flags & SURFACE_FLAG_SKIP_RENDER);
}

// Convert the distance at both ends of a step into an interpolated finish time.
static void finish_crossing( struct Race *race, int driver, float before, float after, float dt )
{
    float length = course[sections].distance;
    float goal = lap_limit( ) * length;
    float line = (1+race->crossed[driver]) * length;
    if ( after >= line && before < line && !race->finish[driver] )
    {
        float crossing = race->elapsed - dt * (after-line) / (after-before);
        float lap = crossing - race->lap_start[driver];
        ++race->crossed[driver];
        race->lap_start[driver] = crossing;
        if ( !race->fastest_time || lap < race->fastest_time )
        {
            race->fastest = driver;
            race->fastest_time = lap;
        }
    }
    if ( !race->finish[driver] && before < goal && after >= goal )
    {
        race->finish[driver] = race->elapsed - dt * (after-goal) / (after-before);
    }
}

// Order finishers by time, then the remaining field by distance.
static int place_of( const struct Race *race, int id )
{
    int place = 1;
    float distance = id ? race->rival_distance[id-1] : race->distance;
    for ( int i = 0; i < numcars; ++i )
    {
        float other = i ? race->rival_distance[i-1] : race->distance;
        if ( race->finish[i] || race->finish[id] )
        {
            place += race->finish[i] && (!race->finish[id] || race->finish[i] < race->finish[id] ||
                     (race->finish[i]==race->finish[id] && i<id));
        }
        else
        {
            place += other > distance || (other==distance && i<id);
        }
    }
    return place;
}

// Restore the player to a driveable section without gaining distance.
static void return_to_road( struct Race *race );

// Advance the session, handle lateral impacts and rank by total race distance.
static void race_tick( struct Race *race, float dt, int throttle, int brake, int steer )
{
    float length = course[sections].distance;
    if ( race->complete )
    {
        return;
    }
    if ( race->countdown > 0 )
    {
        race->countdown = fmaxf( 0, race->countdown - dt );
        return;
    }
    advance_ramps( (int)( dt * 1000 + 0.5f ) );
    race->elapsed += dt;
    if ( !race->disabled && race->motor.car.fHealth <= 0 )
    {
        --race->lives;
        if ( race->lives <= 0 )
        {
            race->complete = 1;
            return;
        }
        return_to_road( race );
        race->motor.car.fHealth = 100;
        race->disabled = 2;
    }
    float before = race->distance;
    float travel = 0;
    if ( race->disabled > 0 )
    {
        race->disabled = fmaxf( 0, race->disabled - dt );
    }
    else
    {
        travel = drive_motion( race, dt, throttle, brake, steer );
    }
    race->distance += travel;
    float local = lap_distance( race->distance );
    race->time += dt;
    int current = (int)( course_position( local ) );
    race->service = !race->flight.airborne && pit_strip( current, race->lane );
    if ( race->service && race->speed == 0 )
    {
        race->repair_ticks += dt * 36;
        while ( race->repair_ticks >= 1 )
        {
            race->motor.car.fHealth = fminf( 100, race->motor.car.fHealth + 0.5f );
            race->repair_ticks -= 1;
        }
    }
    else
    {
        race->repair_ticks = 0;
    }
    finish_crossing( race, 0, before, race->distance, dt );
    int lap = 1 + (int)( race->distance / length );
    if ( lap > race->lap )
    {
        float remainder = travel > 0 ? dt * local / travel : 0;
        race->last = race->time - remainder;
        if ( !race->best || race->last < race->best )
        {
            race->best = race->last;
        }
        race->time = remainder;
        race->lap = lap;
    }
    int solid;
    float limit = wall_limit( course_position( local ), race->lane >= 0, &solid );
    int edge = race->lane > limit || race->lane < -limit;
    if ( edge && !race->flight.airborne )
    {
        race->lane = race->lane > 0 ? limit : -limit;
        if ( solid && !race->on_edge )
        {
            int section = (int)( course_position( local ) );
            int right = race->lane > 0;
            int wall;
            float start = wall_limit( section, right, &wall );
            float middle = wall_limit( section + 0.5f, right, &wall );
            float slope = 2 * (middle-start) / (course[section+1].distance-course[section].distance);
            motor_hit_wall( &race->motor, right, atanf( right ? slope : -slope ), &race->heading, &race->speed );
            float direction = race->heading - race->motor.slip * (6.28318530718f/16384);
            race->lateral_speed = race->speed * sinf( direction );
            ++race->barriers;
            race->impact_side = right ? 1 : -1;
        }
    }
    race->on_edge = edge && solid && !race->flight.airborne;
    struct TrafficCar *player = &race->grid[0];
    float direction = race->heading - race->motor.slip * (6.28318530718f/16384);
    player->distance = local;
    player->lane = race->lane;
    player->forward = race->speed * cosf( direction );
    player->sideways = race->speed * sinf( direction );
    player->heading = race->heading;
    player->health = race->motor.car.fHealth;
    player->clear = race->flight.airborne;
    player->altitude = race->flight.altitude;
    player->spin = race->motor.car.iJumpMomentum;
    float totals[GRID_SIZE];
    totals[0] = race->distance;
    memcpy( totals + 1, race->rival_distance, (numcars-1) * sizeof( float ) );
    for ( int i = 0; i < numcars; ++i )
    {
        struct TrafficCar *body = &race->grid[i];
        float total = totals[i];
        body->distance = lap_distance( total );
        body->lane = i ? race->lanes[i-1] : race->lane;
        body->section = i ? (int)( race->positions[i-1] ) : current;
        body->lap = 1 + (int)( total / length );
        body->rank = 0;
        for ( int j = 0; j < i; ++j )
        {
            if ( totals[j] >= total )
            {
                ++body->rank;
            }
            else
            {
                ++race->grid[j].rank;
            }
        }
    }
    race->rank = 1;
    for ( int i = 0; i < numcars - 1; ++i )
    {
        float old = race->rival_distance[i];
        advance_rival( race, i, dt );
        finish_crossing( race, i + 1, old, race->rival_distance[i], dt );
    }
    for ( int i = 0; i < numcars - 1; ++i )
    {
        float bound = lane_limit( race->positions[i] );
        if ( race->grid[i+1].pit || split_road( (int)( race->positions[i] ) ) )
        {
            const struct RacingLine *line = &lines[(int)( race->positions[i] )];
            int side = race->lanes[i] > 0;
            if ( split_road( (int)( race->positions[i] ) ) || ((side ? line->right : line->left)&SURFACE_FLAG_PIT) )
            {
                bound += line->shoulder[side];
            }
        }
        if ( race->lanes[i] > bound )
        {
            race->lanes[i] = bound;
        }
        if ( race->lanes[i] < -bound )
        {
            race->lanes[i] = -bound;
        }
        struct TrafficCar *rival = &race->grid[i+1];
        rival->distance = lap_distance( race->rival_distance[i] );
        rival->lane = race->lanes[i];
        rival->clear = race->rivals[i].airborne;
        rival->altitude = race->rivals[i].altitude;
        rival->heading = rival->rotation + atan2f( rival->sideways, fmaxf( 1, rival->forward ) );
        race->rank += race->rival_distance[i] > race->distance;
    }
    unsigned long collisions = begin_stage( );
    if ( race->finish[0] )
    {
        race->rank = place_of( race, 0 );
        race->complete = 1;
        race->lap = lap_limit( );
    }
    int hit = 0;
    for ( int i = 0; i < numcars - 1; ++i )
    {
        if ( (!i && race->disabled) || race->grid[i].health <= 0 )
        {
            continue;
        }
        for ( int j = i + 1; j < numcars; ++j )
        {
            if ( race->grid[j].health <= 0 )
            {
                continue;
            }
            float gap = race->grid[j].distance - race->grid[i].distance;
            if ( fabsf( gap ) > length * 0.5f )
            {
                gap += gap > 0 ? -length : length;
            }
            if ( fabsf( gap ) > 2400 )
            {
                continue;
            }
            float *delay = &race->impact_delay[i][j];
            float health_a = race->grid[i].health;
            float health_b = race->grid[j].health;
            if ( collide_pair( &race->grid[i], &race->grid[j], i, j, gap, race->elapsed >= *delay ) )
            {
                if ( race->grid[i].clear )
                {
                    struct Flight *first = i ? &race->rivals[i-1] : &race->flight;
                    struct Flight *second = &race->rivals[j-1];
                    first->horizontal = race->grid[i].forward / 36;
                    second->horizontal = race->grid[j].forward / 36;
                }
                if ( i == 0 )
                {
                    if ( race->elapsed >= *delay )
                    {
                        ++race->contacts;
                        float offset = race->grid[j].lane - player->lane;
                        race->impact_side = (offset > 0) - (offset < 0);
                    }
                    hit = 1;
                }
                else
                {
                    race->rival_contacts += race->elapsed >= *delay;
                }
                race->kills[i] += health_b > 0 && race->grid[j].health <= 0;
                race->kills[j] += health_a > 0 && race->grid[i].health <= 0;
                *delay = race->elapsed + 0.25f;
            }
        }
    }
    if ( hit )
    {
        race->speed = sqrtf( player->forward * player->forward + player->sideways * player->sideways );
        race->motor.car.iJumpMomentum = player->spin;
        race->motor.car.fHealth = player->health;
        motor_set_speed( &race->motor, race->speed );
        race->lateral_speed = player->sideways;
        race->motor.slip = (int)( wrap_heading( race->heading - atan2f( player->sideways, player->forward ) ) * (16384/6.28318530718f) );
    }
    end_stage( COLLISION, collisions );
    ++perf.steps;
}
