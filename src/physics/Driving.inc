// Convert a distance on the current lap to the renderer's fractional section.
static float course_position( float distance )
{
    int low = 0;
    int high = sections;
    while ( high - low > 1 )
    {
        int mid = (low+high) / 2;
        if ( course[mid].distance <= distance )
        {
            low = mid;
        }
        else
        {
            high = mid;
        }
    }
    float position = low + (distance-course[low].distance) / (course[high].distance-course[low].distance);
    return position < sections ? position : 0;
}

// Wrap travel in either direction at the finish line.
static float lap_distance( float distance )
{
    while ( distance < 0 )
    {
        distance += course[sections].distance;
    }
    while ( distance >= course[sections].distance )
    {
        distance -= course[sections].distance;
    }
    return distance;
}

// Leave a lateral clearance for the car on both sides of the roadway.
static float lane_limit( float position )
{
    int i = (int)( position );
    float width = course[i].half_width + (position-i) * (course[i+1].half_width-course[i].half_width);
    return width > 600 ? width - 600 : 0;
}

// Exercise throttle, coasting and brake priority with the interactive integrator.
static int check_controls( void )
{
    for ( int i = 0; i < sections; ++i )
    {
        float length = course[i+1].distance - course[i].distance;
        float mid = course_position( course[i].distance + length * 0.5f );
        if ( mid < i + 0.499f || mid > i + 0.501f || lane_limit( mid ) < 0 )
        {
            return 0;
        }
    }
    if ( lap_distance( course[sections].distance + 100 ) != 100 )
    {
        return 0;
    }
    struct Motor motor = { 0 };
    motor.car.fHealth = 100;
    motor_set_speed( &motor, 0 );
    float speed = 0;
    for ( int i = 0; i < 300; ++i )
    {
        motor_advance( &motor, 0.1f, 1, 0, 0, &speed );
    }
    float peak = speed;
    motor_advance( &motor, 0.5f, 0, 0, 0, &speed );
    if ( !(peak > speed && speed > 0 && motor.car.byGearAyMax > 0) )
    {
        return 0;
    }
    for ( int i = 0; i < 300; ++i )
    {
        motor_advance( &motor, 0.1f, 1, 1, 0, &speed );
    }
    return speed == 0;
}

// Send the four rivals and independent detail switches to the renderer.
extern void race_grid( const float *positions, const float *lanes, int flags );

// Read the physical wall boundary independently of drawing options.
extern float wall_limit( float position, int side, int *solid );

struct Flight
{
    int airborne, jumps, landings, recoveries, roofs, canyon;
    float previous_position, previous_lane;
    float altitude, vertical, horizontal, pitch, roll, spin, lift, launch_distance, air_time;
    float recovery, landing_roll, landing_pitch, world_yaw;
};

struct Race
{
    float distance, lane, speed, time, last;
    float elapsed, best, finish[GRID_SIZE], countdown, repair_ticks;
    int service, complete, lives;
    int spares[GRID_SIZE];
    float waiting[GRID_SIZE];
    int kills[GRID_SIZE], fastest;
    float lap_start[GRID_SIZE], fastest_time;
    int crossed[GRID_SIZE];
    float disabled;
    struct TrafficCar grid[GRID_SIZE];
    int rival_contacts, avoidance;
    float impact_delay[GRID_SIZE][GRID_SIZE];
    struct Motor motor;
    struct Flight flight, rivals[GRID_SIZE-1];
    float steering, heading, lateral_speed, lean;
    int lap, rank, contacts, barriers, on_edge;
    int impact_side;
    float rival_distance[GRID_SIZE-1], lanes[GRID_SIZE-1], positions[GRID_SIZE-1];
};

// Start all entrants on the same lap and reset the stopwatch.
static void restart( struct Race *race )
{
    chase_reset( );
    memset( race, 0, sizeof( *race ) );
    race->motor.car.fHealth = 100;
    race->motor.car.byCarDesignIdx = selected_model;
    motor_set_speed( &race->motor, 0 );
    reset_drivers( );
    race->lap = 1;
    race->lives = 3;
    race->rank = numcars;
    for ( int i = 0; i < numcars - 1; ++i )
    {
        race->grid[i+1].health = 100;
        race->spares[i+1] = 2;
        race->rival_distance[i] = 1700 + 2400 * i;
        race->positions[i] = course_position( race->rival_distance[i] );
        race->lanes[i] = i == 0 ? 0 : (i%2 ? -1400 : 1400);
    }
}

// Wrap body yaw while preserving the direction of travel through a full spin.
static float wrap_heading( float angle )
{
    while ( angle > 3.14159265f )
    {
        angle -= 6.28318531f;
    }
    while ( angle < -3.14159265f )
    {
        angle += 6.28318531f;
    }
    return angle;
}

// Project the grounded scansection transform onto the two horizontal road axes.
static float move_section( struct Race *race, int section, float along, float across )
{
    int previous = (section+sections-1) % sections;
    float length = course[section+1].distance - course[section].distance;
    float start = race->lane * course[previous].half_tangent;
    float end = length - race->lane * course[section].half_tangent;
    float offset = lap_distance( race->distance ) - course[section].distance;
    float x = start + offset * (end-start) / length + along;
    float y = race->lane + across;
    float progress = -offset;
    for ( int count = 0; count < sections; ++count )
    {
        previous = (section+sections-1) % sections;
        length = course[section+1].distance - course[section].distance;
        start = y * course[previous].half_tangent;
        end = length - y * course[section].half_tangent;
        if ( end <= start )
        {
            return along;
        }
        if ( x >= start && x < end )
        {
            race->lane = y;
            return progress + (x-start) * length / (end-start);
        }
        int forward = x >= end;
        float turn = forward ? course[section].turn : -course[previous].turn;
        float axis = forward ? x - length : x;
        float cosine = cosf( turn );
        float sine = sinf( turn );
        x = axis * cosine + y * sine;
        y = y * cosine - axis * sine;
        race->heading = wrap_heading( race->heading - turn );
        if ( forward )
        {
            progress += length;
            section = (section+1) % sections;
        }
        else
        {
            section = previous;
            float prior_length = course[section+1].distance - course[section].distance;
            x += prior_length;
            progress -= prior_length;
        }
    }
    return along;
}

// Interpolate the surface under the car in the renderer's vertical coordinates.
static float road_height( float position, float lane )
{
    int s = (int)( position );
    float t = position - s;
    const struct FlightSection *here = &flight_path[s];
    const struct FlightSection *next = &flight_path[(s+1)%sections];
    float slope = track_number == 5 ? here->slope + t * (next->slope-here->slope) :
                  sinf( here->roll + t * wrap_heading( next->roll - here->roll ) );
    return here->height + t * (next->height-here->height) + lane * slope;
}

// Test the changing pitch across a moving ramp joint.
int moving_departure( int ramp, int next, float speed )
{
    unsigned flags = lines[next].flags;
    if ( speed <= 0 || !(flags&SURFACE_FLAG_NON_MAGNETIC) ||
         ((flags&SURFACE_FLAG_PREVENT_JUMP) && speed > 240) )
    {
        return 0;
    }
    float separation = speed * sinf( flight_path[ramp].pitch - flight_path[next].pitch );
    return separation > speed * 0.015f;
}

// Detect a convex takeoff immediately before a gap on a non-magnetic surface.
static int takeoff( int ramp, int next, float speed )
{
    if ( flight_path[next].gap )
    {
        return 1;
    }
    // Apply control.c's non-magnetic and high-speed restrictions at moving crests.
    if ( ramp != next && (flight_path[ramp].moving || flight_path[next].moving) )
    {
        return moving_departure( ramp, next, speed );
    }
    if ( ramp == next || !(lines[ramp].flags&SURFACE_FLAG_NON_MAGNETIC) ||
         flight_path[ramp].pitch - flight_path[next].pitch < 0.5f )
    {
        return 0;
    }
    for ( int j = 1; j <= 4; ++j )
    {
        if ( flight_path[(next+j)%sections].gap )
        {
            return 1;
        }
    }
    return 0;
}

// Project an inverted launch point onto the deck below the ramp.
static float lower_deck( int ramp, float *lane )
{
    const struct RacingLine *start = &lines[ramp];
    if ( start->forward[2] > 0.01f || cosf( flight_path[ramp].pitch ) > -0.95f )
    {
        return 0;
    }
    float x = start->center[0] + start->forward[0] * start->length * 0.5f;
    float z = start->center[1] + start->forward[1] * start->length * 0.5f;
    for ( int i = ramp + 1; i < sections && i < ramp + 96; ++i )
    {
        const struct RacingLine *end = &lines[i];
        if ( flight_path[i].gap || end->center[2] >= start->center[2] )
        {
            continue;
        }
        float dx = x - end->center[0];
        float dz = z - end->center[1];
        float along = dx * end->forward[0] + dz * end->forward[1];
        float side = dx * end->lateral[0] + dz * end->lateral[1];
        if ( fabsf( along ) <= end->length * 0.5f && fabsf( side ) < end->width )
        {
            *lane -= side;
            return course[i].distance + end->length * 0.5f + along - course[ramp+1].distance;
        }
    }
    return 0;
}

#include "Canyon.inc"

// Carry the ramp velocity and roll momentum into airborne control.
static void launch( struct Flight *flight, int ramp, float position, float lane,
                    float speed, float heading, float distance )
{
    if ( canyon( ramp ) )
    {
        const struct FlightSection *surface = &flight_path[ramp];
        float cp = cosf( surface->pitch );
        float sp = sinf( surface->pitch );
        float across = sinf( heading );
        float along = cosf( heading );
        float right = cosf( surface->roll ) * across;
        float up = sinf( surface->roll ) * across;
        float forward = cp * along - sp * up;
        flight->world_yaw = surface->yaw + atan2f( right, forward );
        flight->vertical = speed * (sp*along+cp*up);
        flight->horizontal = speed * sqrtf( forward * forward + right * right );
        flight->altitude = road_height( position, lane );
        flight->pitch = atan2f( flight->vertical, flight->horizontal );
    }
    else
    {
        float pitch = flight_path[ramp].pitch * cosf( heading );
        flight->vertical = speed * sinf( pitch );
        flight->horizontal = speed * fabsf( cosf( pitch ) );
        flight->altitude = road_height( position, lane );
        flight->pitch = pitch;
    }
    flight->roll = flight_path[(int)( position )].roll;
    flight->spin = wrap_heading( flight->roll - flight_path[ramp].roll ) * speed / 720;
    flight->canyon = canyon( ramp );
    if ( flight->canyon )
    {
        flight->previous_position = position;
        flight->previous_lane = lane;
        limit_arc( flight, position );
    }
    flight->launch_distance = distance;
    flight->air_time = 0;
    flight->airborne = 1;
    ++flight->jumps;
}

// Integrate the same airborne trajectory for all five entrants.
static int touchdown( struct Flight *flight, float position, float lane, float dt )
{
    int s = (int)( position );
    float ticks = dt * 36;
    float before = flight->altitude;
    flight->altitude += ticks * (flight->vertical-1.5f*(ticks+1));
    flight->vertical -= 3 * ticks;
    flight->air_time += dt;
    flight->roll = wrap_heading( flight->roll + ticks * flight->spin );
    flight->pitch = atan2f( flight->vertical, flight->horizontal );
    flight->lift = flight->altitude - road_height( position, lane );
    float normal = flight->vertical * cosf( flight_path[s].pitch ) -
                   flight->horizontal * sinf( flight_path[s].pitch );
    if ( flight->canyon )
    {
        if ( !deck_contact( flight, position, lane, before ) )
        {
            return 0;
        }
    }
    else if ( flight_path[s].gap || flight->lift > 0 || flight->lift < 2 * normal - 250 ||
         normal > 0 || fabsf( lane ) > course[s].half_width || flight->air_time <= 0.02f )
    {
        return 0;
    }
    flight->airborne = 0;
    flight->lift = 0;
    ++flight->landings;
    flight->landing_roll = wrap_heading( flight->roll - flight_path[s].roll );
    flight->landing_pitch = wrap_heading( flight->pitch - flight_path[s].pitch );
    if ( fabsf( flight->landing_roll ) >= 1.570796327f )
    {
        ++flight->roofs;
        flight->recovery = 1.25f;
    }
    return 1;
}

// Hold an inverted car on its roof, then roll it back onto its wheels.
static void recover_roof( struct Flight *flight, int section, float dt )
{
    flight->recovery = fmaxf( 0, flight->recovery - dt );
    float sign = flight->landing_roll < 0 ? -1 : 1;
    float blend = fminf( 1, flight->recovery / 0.45f );
    float angle = sign * 3.14159265f * blend;
    if ( flight->recovery > 1 )
    {
        angle += (flight->landing_roll-sign*3.14159265f) * (flight->recovery-1) * 4;
    }
    flight->roll = flight_path[section].roll + angle;
    flight->pitch = flight_path[section].pitch;
    flight->lift = 430 * fabsf( sinf( angle ) ) + 460 * fmaxf( 0, -cosf( angle ) );
}

// Integrate ROLLER gravity and angular momentum until contact with solid road.
static float fly( struct Race *race, int section, float dt )
{
    float ticks = dt * 36;
    float forward = race->flight.horizontal * ticks;
    float direction = race->heading - race->motor.slip * (6.28318530718f/16384);
    if ( race->flight.canyon )
    {
        direction = race->flight.world_yaw - flight_path[section].yaw;
    }
    float along = airborne_step( &race->flight, section, race->distance, forward * cosf( direction ) );
    float travel = move_section( race, section, along, forward * sinf( direction ) );
    race->lateral_speed = race->flight.horizontal * 36 * sinf( direction );
    float position = course_position( lap_distance( race->distance + travel ) );
    int s = (int)( position );
    if ( touchdown( &race->flight, position, race->lane, dt ) )
    {
        float impact = race->flight.horizontal * sinf( flight_path[s].pitch ) -
                       race->flight.vertical * cosf( flight_path[s].pitch );
        motor_land( &race->motor, race->flight.landing_roll, race->flight.landing_pitch, impact );
        if ( race->flight.recovery > 0 )
        {
            recover_roof( &race->flight, s, 0 );
        }
        race->speed = 36 * fmaxf( 0, race->flight.horizontal * cosf( flight_path[s].pitch ) +
                                    race->flight.vertical * sinf( flight_path[s].pitch ) );
        motor_set_speed( &race->motor, race->speed );
        race->motor.slip = 0;
    }
    else if ( race->flight.lift < -2200 || race->flight.air_time > 10 || fabsf( race->lane ) > 16000 )
    {
        float reset = retry_distance( race->flight.launch_distance ) - race->distance;
        race->flight.airborne = 0;
        race->flight.lift = 0;
        race->speed = 0;
        race->lane = 0;
        race->heading = 0;
        float health = race->motor.car.fHealth;
        int model = race->motor.car.byCarDesignIdx;
        memset( &race->motor, 0, sizeof( race->motor ) );
        race->motor.car.fHealth = health;
        race->motor.car.byCarDesignIdx = model;
        race->steering = 0;
        race->on_edge = 0;
        race->lean = 0;
        race->lateral_speed = 0;
        motor_set_speed( &race->motor, 0 );
        chase_reset( );
        ++race->flight.recoveries;
        return reset;
    }
    return travel;
}

// Integrate steering response, heading relative to the bend and tire grip.
static float drive_motion( struct Race *race, float dt, int throttle, int brake, int steer )
{

    float position = course_position( lap_distance( race->distance ) );
    int s = (int)( position );
    if ( race->flight.airborne )
    {
        return fly( race, s, dt );
    }
    if ( race->flight.recovery > 0 )
    {
        recover_roof( &race->flight, s, dt );
        race->speed = fmaxf( 0, race->speed - 2 * 36 * 36 * dt );
        motor_set_speed( &race->motor, race->speed );
        if ( race->flight.recovery == 0 )
        {
            race->motor.car.iStunned = 0;
        }
        return move_section( race, s, race->speed * dt * cosf( race->heading ), race->speed * dt * sinf( race->heading ) );
    }
    float width = course[s].half_width + (position-s) * (course[s+1].half_width-course[s].half_width);
    race->motor.surface_index = course[s].center_grip;
    if ( race->lane < -width )
    {
        race->motor.surface_index = course[s].left_grip;
    }
    else if ( race->lane > width )
    {
        race->motor.surface_index = course[s].right_grip;
    }
    race->motor.bank_force = course[s].bank * cosf( race->heading ) - course[s].gravity * sinf( race->heading );
    race->motor.steer_key = steer;
    float travel = motor_advance( &race->motor, dt, throttle, brake, course[s].gravity, &race->speed );
    race->steering = race->motor.wheel_fraction;
    float fraction = race->speed / 9000.0f;
    race->heading = wrap_heading( race->heading + race->motor.yaw_step * (6.28318530718f/16384) );
    float direction = race->heading - race->motor.slip * (6.28318530718f/16384);
    race->lateral_speed = race->speed * sinf( direction );

    race->lean += (-0.095f*race->steering*fraction-race->lean) * (6*dt/(1+6*dt));
    float advance = move_section( race, s, travel * cosf( direction ), travel * sinf( direction ) );
    float next = course_position( lap_distance( race->distance + advance ) );
    if ( takeoff( s, (int)( next ), race->speed / 36 ) )
    {
        launch( &race->flight, s, next, race->lane, race->speed / 36, canyon( s ) ? direction : race->heading, race->distance + advance );
        advance += lower_deck( s, &race->lane );
    }
    return advance;
}
