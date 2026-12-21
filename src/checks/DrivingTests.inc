// Check wheel, side and roof contact and restoration of steering after a rollover.
static int check_landing( void )
{
    struct Race test;
    restart( &test );
    motor_land( &test.motor, 0, 0, 80 );
    if ( test.motor.car.iStunned || test.motor.car.fHealth != 100 )
    {
        return 0;
    }
    motor_land( &test.motor, 1.570796327f, 0.4f, 80 );
    if ( !test.motor.car.iStunned || test.motor.car.fHealth >= 100 )
    {
        return 0;
    }
    motor_land( &test.motor, -1.570796327f, 0, 80 );
    if ( !test.motor.car.iStunned )
    {
        return 0;
    }
    motor_land( &test.motor, 1.5706f, 0, 80 );
    if ( test.motor.car.iStunned )
    {
        return 0;
    }
    motor_land( &test.motor, 3.14159265f, 0.4f, 80 );
    test.flight.recovery = 1.25f;
    test.flight.landing_roll = 3.14159265f;
    for ( int i = 0; i < 130; ++i )
    {
        drive_motion( &test, 0.01f, 0, 0, 1 );
    }
    return !test.motor.car.iStunned && test.flight.recovery == 0 && test.flight.lift == 0;
}

// Verify that an underpowered launch returns the player to a solid approach.
static int check_missed_jump( void )
{
    struct Race test;
    restart( &test );
    test.distance = course[154].distance - 10;
    test.speed = 3600;
    motor_set_speed( &test.motor, test.speed );
    for ( int step = 0; step < 1100 && !test.flight.recoveries; ++step )
    {
        test.distance += drive_motion( &test, 0.01f, 0, 0, 0 );
    }
    return test.flight.jumps == 1 && test.flight.recoveries == 1 && !test.flight.airborne &&
           test.speed == 0 && test.distance < course[154].distance &&
           !flight_path[(int)( course_position( test.distance ) )].gap;
}

// Exercise every join in both directions and check reverse travel through the start.
static int check_sections( void )
{
    struct Race test;
    restart( &test );
    for ( int i = 0; i < sections; ++i )
    {
        test.distance = course[i+1].distance - 10;
        test.heading = 0;
        test.lane = 0;
        test.distance += move_section( &test, i, 20, 0 );
        if ( fabsf( test.heading + course[i].turn ) > 0.0001f )
        {
            return 0;
        }
        test.distance += move_section( &test, (i+1)%sections, -20 * cosf( test.heading ), -20 * sinf( test.heading ) );
        if ( fabsf( test.distance - (course[i+1].distance-10) ) > 0.2f ||
             fabsf( test.lane ) > 0.1f || fabsf( test.heading ) > 0.0001f )
        {
            return 0;
        }
    }
    return lap_distance( -10 ) == course[sections].distance - 10;
}

// Verify stationary steering and the response to a short moving steering pulse.
static int check_handling( void )
{
    struct Race parked, left, right;
    restart( &parked );
    for ( int i = 0; i < 50; ++i )
    {
        parked.distance += drive_motion( &parked, 0.01f, 0, 0, 1 );
    }
    restart( &left );
    restart( &right );
    left.speed = 6000;
    right.speed = 6000;
    motor_set_speed( &left.motor, left.speed );
    motor_set_speed( &right.motor, right.speed );
    for ( int i = 0; i < 35; ++i )
    {
        left.distance += drive_motion( &left, 0.01f, 0, 0, -1 );
        right.distance += drive_motion( &right, 0.01f, 0, 0, 1 );
    }
    float before = right.lane;
    right.distance += drive_motion( &right, 1.0f / 36, 0, 0, 0 );
    return parked.distance == 0 && parked.lane == 0 && parked.heading == 0 &&
           left.lane < 0 && right.lane > before && before > 0 &&
           left.heading < 0 && right.heading > 0 && right.steering < 1;
}

// Hold right into the banked tunnel bend at four entry speeds.
static int check_tunnel_steering( void )
{
    int ok = 1;
    for ( int speed = 5000; speed <= 20000; speed += 5000 )
    {
        struct Race race;
        restart( &race );
        race.distance = course[23].distance + lines[23].length * 0.5f;
        race.speed = speed;
        motor_set_speed( &race.motor, race.speed );
        for ( int i = 0; i < 35; ++i )
        {
            race.distance += drive_motion( &race, 0.01f, 1, 0, 1 );
        }
        printf( "bend=23 speed=%d lane=%.1f\n", speed, race.lane );
        ok = ok && race.lane > 0;
    }
    return ok;
}

// Check both directions of travel, including slip at the TRACK5 ramp lip.
int check_motion( void )
{
    int steering = check_handling( ) && check_tunnel_steering( );
    int joins = check_sections( );
    int recovery = check_missed_jump( );
    int landing = check_landing( );
    printf( "steering=%d joins=%d missed=%d landing=%d\n", steering, joins, recovery, landing );
    int ok = steering && joins && recovery && landing;
    int banks = 0;
    for ( int i = 0; i < sections; ++i )
    {
        if ( fabsf( flight_path[i].slope ) > 0.02f )
        {
            ++banks;
            if ( course[i].bank * flight_path[i].slope >= 0 )
            {
                ok = 0;
            }
        }
    }
    printf( "banked=%d\n", banks );
    for ( int sign = -1; sign <= 1; ++sign )
    {
        struct Race test;
        restart( &test );
        test.distance = course[154].distance - 10;
        test.speed = 13000;
        motor_set_speed( &test.motor, test.speed );
        test.heading = sign * 0.05f;
        test.distance += drive_motion( &test, 0.01f, 0, 0, 0 );
        float yaw = wrap_heading( test.flight.world_yaw - flight_path[153].yaw );
        float speed = hypotf( test.flight.horizontal, test.flight.vertical );
        for ( int step = 0; step < 60; ++step )
        {
            test.distance += drive_motion( &test, 0.01f, 0, 0, -sign );
        }
        printf( "ramp=%d yaw=%.4f lane=%.2f speed=%.2f air=%d\n",
                sign, yaw, test.lane, speed, test.flight.airborne );
        if ( !test.flight.airborne || fabsf( speed - 13000.0f / 36 ) > 0.5f ||
             (sign && (sign*yaw<=0 || sign*test.lane<=0)) || (!sign && fabsf( test.lane ) > 0.1f) )
        {
            ok = 0;
        }
    }
    struct Race slip;
    restart( &slip );
    slip.distance = course[154].distance - 10;
    slip.speed = 13000;
    motor_set_speed( &slip.motor, slip.speed );
    slip.heading = 0.04f;
    slip.motor.slip = 240;
    slip.distance += drive_motion( &slip, 0.01f, 0, 0, 0 );
    float yaw = wrap_heading( slip.flight.world_yaw - flight_path[153].yaw );
    printf( "sliding body=%.4f travel=%.4f\n", slip.heading, yaw );
    return ok && banks && slip.heading > 0 && yaw < 0;
}

// Let each opponent build up speed on the approach and cross the gap ballistically.
static void advance_rival( struct Race *race, int i, float dt )
{
    struct Flight *flight = &race->rivals[i];
    struct TrafficCar *car = &race->grid[i+1];
    int section = car->section;
    float speed = car->forward;
    if ( car->health <= 0 )
    {
        car->forward = 0;
        car->sideways = 0;
        if ( race->spares[i+1] && (race->waiting[i+1] += dt) >= 2 )
        {
            --race->spares[i+1];
            race->waiting[i+1] = 0;
            if ( flight->airborne )
            {
                race->rival_distance[i] = retry_distance( flight->launch_distance );
                race->positions[i] = course_position( lap_distance( race->rival_distance[i] ) );
            }
            memset( flight, 0, sizeof( *flight ) );
            race->lanes[i] = 0;
            car->rotation = 0;
            car->spin = 0;
            car->health = 100;
        }
        return;
    }
    if ( !flight->airborne )
    {
        unsigned long ai_begin = begin_stage( );
        race->avoidance += drive_rival( race->grid, i + 1, course[sections].distance, race->elapsed, dt );
        end_stage( AI, ai_begin );
        speed = car->forward;
        if ( flight->recovery > 0 )
        {
            speed = 0;
        }
        race->lanes[i] += car->sideways * dt;
    }
    if ( flight->airborne )
    {
        speed = flight->horizontal * 36;
    }
    car->forward = speed;
    float advance = speed * dt;
    if ( flight->airborne )
    {
        advance = airborne_step( flight, section, race->rival_distance[i], advance );
    }
    race->rival_distance[i] += advance;
    float projected = race->rival_distance[i];
    float position = course_position( lap_distance( projected ) );
    int s = (int)( position );
    if ( flight->airborne )
    {
        if ( touchdown( flight, position, race->lanes[i], dt ) )
        {
            float impact = flight->horizontal * sinf( flight_path[s].pitch ) -
                           flight->vertical * cosf( flight_path[s].pitch );
            float loss = motor_landing_loss( model_for( i ), impact, flight->landing_pitch );
            car->health = fmaxf( 0, car->health - loss );
            car->forward = 36 * fmaxf( 0, flight->horizontal * cosf( flight_path[s].pitch ) +
                                         flight->vertical * sinf( flight_path[s].pitch ) );
        }
        else if ( flight->lift < -2200 || flight->air_time > 10 )
        {
            flight->airborne = 0;
            flight->lift = 0;
            ++flight->recoveries;
            car->rotation = 0;
            car->spin = 0;
            race->rival_distance[i] = retry_distance( flight->launch_distance );
            race->lanes[i] = 0;
            car->forward = 0;
            car->sideways = 0;
        }
    }
    else if ( takeoff( section, s, speed / 36 ) )
    {
        launch( flight, section, position, race->lanes[i], speed / 36, 0, race->rival_distance[i] );
        race->rival_distance[i] += lower_deck( section, &race->lanes[i] );
    }
    if ( flight->recovery > 0 )
    {
        recover_roof( flight, s, dt );
    }
    race->positions[i] = projected == race->rival_distance[i] ? position :
                         course_position( lap_distance( race->rival_distance[i] ) );
}

// Verify an overtake decision and an isolated impact between two rivals.
static int check_traffic( void )
{
    struct TrafficCar grid[GRID_SIZE] = { 0 };
    struct TrafficCar *a = &grid[1];
    struct TrafficCar *b = &grid[2];
    a->forward = 10500;
    b->forward = 5500;
    a->health = b->health = 100;
    a->section = sections - 1;
    a->distance = course[sections].distance - 900;
    b->distance = 200;
    grid[0].clear = 1;
    for ( int i = 3; i < numcars; ++i )
    {
        grid[i].clear = 1;
    }
    reset_drivers( );
    if ( !drive_rival( grid, 1, course[sections].distance, 1, 0.03f ) )
    {
        return 0;
    }
    a->forward = 10500;
    a->sideways = 0;
    b->clear = 1;
    if ( collide_pair( a, b, 1, 2, 1100, 1 ) )
    {
        return 0;
    }
    b->clear = 0;
    struct TrafficCar first = *a;
    struct TrafficCar second = *b;
    first.clear = 1;
    second.clear = 1;
    first.altitude = 5000;
    second.altitude = 5500;
    if ( collide_pair( &first, &second, 1, 2, 900, 1 ) )
    {
        return 0;
    }
    second.altitude = 5200;
    if ( !collide_pair( &first, &second, 1, 2, 900, 1 ) )
    {
        return 0;
    }
    first = *a;
    second = *b;
    second.lane = 200;
    if ( !collide_pair( &first, &second, 1, 2, 900, 1 ) || !first.spin )
    {
        return 0;
    }
    int spin = first.spin;
    first = *a;
    second = *b;
    second.lane = -200;
    if ( !collide_pair( &first, &second, 1, 2, 900, 1 ) || first.spin != -spin )
    {
        return 0;
    }
    return collide_pair( a, b, 1, 2, 1100, 1 ) && !a->spin && !b->spin && a->forward < 10500 && b->forward > 5500 &&
           a->health < 100 && b->health < 100 && !collide_pair( a, b, 1, 2, 1100, 1 );
}
