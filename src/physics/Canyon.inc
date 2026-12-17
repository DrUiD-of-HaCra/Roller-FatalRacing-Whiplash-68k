// Recognize the long straight gap and its uphill landing in the original TRACK5.
static int canyon( int ramp )
{
    return track_number == 5 && sections == 367 && ramp == 153 && flight_path[154].gap && !flight_path[173].gap;
}

// Keep the lap, but allow a standing start well before the final approach.
static float retry_distance( float launch_distance )
{
    float local = lap_distance( launch_distance );
    if ( canyon( 153 ) && local >= course[154].distance && local < course[173].distance )
    {
        return launch_distance - local + course[96].distance;
    }
    return launch_distance - 36000;
}

// Limit excessive lift and time one barrel roll to the landing crest.
static void limit_arc( struct Flight *flight, float position )
{
    float run = -(position-154) * flight_path[154].run;
    int crest = 173;
    while ( crest < 190 && flight_path[crest+1].height > flight_path[crest].height )
    {
        ++crest;
    }
    for ( int i = 154; i < crest; ++i )
    {
        run += flight_path[i].run;
    }
    if ( flight->horizontal > 0 && run > 0 )
    {
        float ticks = run / flight->horizontal;
        float limit = (flight_path[crest].height-flight->altitude) / ticks + 1.5f * (ticks+1);
        flight->vertical = fminf( flight->vertical, limit );
        flight->spin = (6.28318530718f-flight->roll) / ticks;
        flight->pitch = atan2f( flight->vertical, flight->horizontal );
    }
}

// Convert horizontal travel into track distance across sloped sections of the straight jump.
static float airborne_step( const struct Flight *flight, int section, float distance, float forward )
{
    if ( !flight->canyon || section < 154 || section >= 190 || forward <= 0 )
    {
        return forward;
    }
    float offset = lap_distance( distance ) - course[section].distance;
    float advance = 0;
    while ( section < 190 )
    {
        float length = course[section+1].distance - course[section].distance;
        float remaining = length - offset;
        float horizontal = flight_path[section].run * remaining / length;
        if ( forward < horizontal )
        {
            return advance + forward * length / flight_path[section].run;
        }
        advance += remaining;
        forward -= horizontal;
        offset = 0;
        ++section;
    }
    return advance + forward;
}

// Intersect the descending flight segment with the solid deck at the car's crossing point.
static int deck_contact( struct Flight *flight, float position, float lane, float before )
{
    float from = flight->previous_position;
    float old_lane = flight->previous_lane;
    flight->previous_position = position;
    flight->previous_lane = lane;
    if ( position < 173 || position < from || position >= 190 || flight->lift > 0 )
    {
        return 0;
    }
    float start = fmaxf( from, 173 );
    float t = position > from ? (start-from) / (position-from) : 0;
    float side = old_lane + t * (lane-old_lane);
    float height = before + t * (flight->altitude-before) - road_height( start, side );
    if ( height < 0 )
    {
        return 0;
    }
    float fraction = height > flight->lift ? height / (height-flight->lift) : 0;
    float at = start + fraction * (position-start);
    float across = side + fraction * (lane-side);
    int solid;
    float edge = wall_limit( at, across >= 0, &solid ) + 600;
    return !flight_path[(int)( at )].gap && fabsf( across ) <= edge;
}
