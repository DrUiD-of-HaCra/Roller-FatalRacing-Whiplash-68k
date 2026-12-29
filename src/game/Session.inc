// Start the interactive countdown and place each opponent on the grid.
static void start_grid( struct Race *race, int replay )
{
    reset_ramps( );
    trial_invalid = 0;
    tape_begin( );
    counted = 0;
    restart( race );
    motor_shift( &race->motor, 0, 0 );
    clear_marks( );
    race->countdown = replay ? 0 : 3;
}

// Restore the player to a driveable section without gaining distance.
static void return_to_road( struct Race *race )
{
    int s = (int)( course_position( lap_distance( race->distance ) ) );
    if ( race->flight.airborne )
    {
        race->distance = retry_distance( race->flight.launch_distance );
    }
    else if ( flight_path[s].gap )
    {
        race->distance = retry_distance( race->distance );
    }
    chase_reset( );
    clear_marks( );
    int recoveries = race->flight.recoveries + 1;
    int landings = race->flight.landings;
    int jumps = race->flight.jumps;
    int roofs = race->flight.roofs;
    memset( &race->flight, 0, sizeof( race->flight ) );
    race->flight.recoveries = recoveries;
    race->flight.landings = landings;
    race->flight.jumps = jumps;
    race->flight.roofs = roofs;
    float health = race->motor.car.fHealth;
    memset( &race->motor, 0, sizeof( race->motor ) );
    race->motor.car.fHealth = health;
    race->motor.car.byCarDesignIdx = selected_model;
    motor_set_speed( &race->motor, 0 );
    race->speed = 0;
    race->lane = 0;
    race->steering = 0;
    race->heading = 0;
    race->lean = 0;
    race->lateral_speed = 0;
    race->on_edge = 0;
}

// Apply the original print_damage palette rules to the PANEL2 instruments.
static void instruments( SDL_Surface *screen, const tCar *car )
{
    const struct PanelSprite *dial = &position_art[0];
    int damage = (int)( (100-car->fHealth) * 0.13f );
    int rpm = (int)( car->fRPMRatio * 48 );
    unsigned char colors[256];
    for ( int i = 1; i < 49; ++i )
    {
        colors[i] = i > rpm ? 0xed : 0xf3;
    }
    for ( int i = 49; i < 256; ++i )
    {
        colors[i] = damage >= dam_remap[i] ? i : 0x7b;
    }
    const unsigned char *src = dial->data;
    for ( int y = 0; y < dial->h; ++y )
    {
        for ( int x = 0; x < dial->w; ++x )
        {
            unsigned char pixel = *src++;
            if ( pixel )
            {
                ui_pixel( screen, 240 + x, 128 + y, colors[pixel] );
            }
        }
    }
    int speed = (int)( fabsf( car->fFinalSpeed ) / 3 );
    int x = 316;
    do
    {
        int digit = 9 + speed % 10;
        x -= position_art[digit].w - 1;
        panel_block( screen, digit, x, 155 );
        speed /= 10;
    }
    while ( speed && x > 260 );
    panel_block( screen, 33, 295, 172 );
    int gear = (signed char)car->byGearAyMax + 3;
    if ( gear >= 1 && gear <= 8 )
    {
        panel_block( screen, gear, 306, 181 );
    }
}

static int compact_hud = 1, panel_hidden, name_mode = 1, view_size = 4;

// Keep the DOS compact instruments clear of the lower left circuit map.
static int compact_panel( SDL_Surface *screen, const struct Race *race )
{
    const tCar *car = &race->motor.car;
    char text[32];
    static int lap, rank, lives, mph, shift, previous_level[2];
    int changed = 0;
    if ( !sprite_active || sprite_reset || lap != race->lap || rank != race->rank || lives != race->lives )
    {
        lap = race->lap;
        rank = race->rank;
        lives = race->lives;
        changed |= 4;
        snprintf( text, sizeof( text ), " LAP %2d ", lap );
        label( screen, 286, 12, text );
        snprintf( text, sizeof( text ), " POS %2d ", rank );
        label( screen, 286, 20, text );
        snprintf( text, sizeof( text ), " CARS %d ", lives );
        label( screen, 286, 28, text );
    }
    if ( !sprite_active || sprite_reset )
    {
        label( screen, 287, 168, " D " );
        label( screen, 287, 176, " R " );
    }
    for ( int i = 0; i < 2; ++i )
    {
        float level = i ? car->fRPMRatio : 1 - car->fHealth * 0.01f;
        int n = (int)( fminf( 1, fmaxf( 0, level ) ) * 19 );
        if ( sprite_active && !sprite_reset && previous_level[i] == n )
        {
            continue;
        }
        changed |= 2;
        previous_level[i] = n;
        video_box( screen, 296, 167 + i * 8, 22, 7, dark );
        video_box( screen, 297, 168 + i * 8, 20, 5, 0x7d );
        video_box( screen, 297, 168 + i * 8, n, 5, i ? 0xf3 : 0xe7 );
    }
    int gear = (signed char)car->byGearAyMax;
    if ( !sprite_active || sprite_reset || shift != gear )
    {
        changed |= 2;
        shift = gear;
        snprintf( text, sizeof( text ), " GEAR %c ", gear < 0 ? (gear == -1 ? 'N' : 'R') : '1' + gear );
        label( screen, 286, 184, text );
    }
    int speed = (int)( fabsf( car->fFinalSpeed ) / 3 );
    if ( !sprite_active || sprite_reset || mph != speed )
    {
        changed |= 2;
        mph = speed;
        snprintf( text, sizeof( text ), " %3d MPH ", speed );
        label( screen, 282, 192, text );
    }
    return changed;
}


// Draw the speed, transmission, damage, race lights and final standings.
static void hud( SDL_Surface *screen, const struct Race *race )
{
    char line[80];
    const tCar *car = &race->motor.car;
    if ( !panel_hidden && compact_hud )
    {
        if ( !sprite_active )
        {
            compact_panel( screen, race );
        }
    }
    else if ( !panel_hidden )
    {
        panel_block( screen, 21, 0, 8 );
        int digit = 22 + race->rank % 10;
        int x = 59 - position_art[digit].w / 2;
        if ( race->rank > 9 )
        {
            x += 6;
            panel_block( screen, 23, x - 13, 12 );
        }
        panel_block( screen, digit, x, 12 );
        snprintf( line, sizeof( line ), " LAP %d/%d  TIME %.2f  LAST %.2f  BEST %.2f ",
                  race->lap, lap_limit( ), race->time, race->last, race->best );
        label( screen, 2, 3, line );
        instruments( screen, car );
        if ( manual )
        {
            label( screen, 266, 120, " MANUAL " );
        }
        snprintf( line, sizeof( line ), " CARS %d ", race->lives );
        label( screen, 2, 51, line );
    }
    if ( race->lives <= 0 )
    {
        label( screen, 104, 65, " OUT OF CARS - SPACE TO RETRY " );
    }
    else if ( race->disabled > 0 )
    {
        label( screen, 112, 65, " CAR REPLACEMENT " );
    }
    else if ( race->complete )
    {
        snprintf( line, sizeof( line ), " FINISH  P%d  %.2f S ", race->rank, race->finish[0] );
        label( screen, 116, 38, line );
        for ( int i = 0; i < numcars; ++i )
        {
            int place = place_of( race, i );
            char result[24] = "RACING";
            if ( race->finish[i] )
            {
                snprintf( result, sizeof( result ), "%.2f S", race->finish[i] );
            }
            snprintf( line, sizeof( line ), " %d  %s %d  %-10s ", place, i ? "CAR" : "YOU", i + 1, result );
            label( screen, 116, 43 + place * 8, line );
        }
        label( screen, 116, 183, " SPACE TO RACE AGAIN " );
    }
    else if ( race->countdown > 0 )
    {
        int count = (int)( ceilf( race->countdown ) );
        static const char *names[] = { "AUTO", "DESILVA", "PULSE", "GLOBAL", "MILLION", "MISSION", "ZIZIN", "REISE" };
        if ( numcars == 1 )
        {
            snprintf( line, sizeof( line ), " F7 %s   SOLO ", names[selected_model] );
        }
        else
        {
            snprintf( line, sizeof( line ), " F7 %s   F8 %d CARS ", names[selected_model], numcars );
        }
        if ( !compact_hud )
        {
            label( screen, 110, 75, line );
        }
        snprintf( line, sizeof( line ), " START IN %d ", count );
        label( screen, 136, 65, line );
        video_box( screen, 140, 50, 40, 10, dark );
        for ( int j = 0; j < count; ++j )
        {
            video_box( screen, 142 + 13 * j, 50, 10, 10, bright );
        }
    }
    else if ( race->elapsed < 1 )
    {
        label( screen, 150, 65, " GO " );
    }
    else if ( race->service )
    {
        label( screen, 120, 65, race->speed == 0 ? " PIT SERVICE " : " STOP FOR REPAIRS " );
    }
}

// Run a deterministic race using the replay controls without video or sound.
int test_session( void )
{
    int size = numcars;
    int bad = cup_test( );
    numcars = size;
    if ( bad || tape_test( ) )
    {
        return 20;
    }
    struct Race race;
    start_grid( &race, 1 );
    for ( int i = 0; i < 3; ++i )
    {
        race.grid[1].health = 0;
        for ( int step = 0; step < 201; ++step )
        {
            advance_rival( &race, 0, 0.01f );
        }
        if ( race.grid[1].health != (i == 2 ? 0 : 100) )
        {
            return 20;
        }
    }
    start_grid( &race, 0 );
    race_tick( &race, 0.01f, 1, 0, 0 );
    if ( race.distance || race.elapsed || race.countdown >= 3 )
    {
        return 20;
    }
    race.countdown = 0;
    race.distance = course[40].distance;
    race.lane = -3000;
    race.motor.car.fHealth = 50;
    for ( int tick = 0; tick < 3; ++tick )
    {
        race_tick( &race, 0.01f, 0, 0, 0 );
    }
    printf( "service=%d health=%.2f\n", race.service, race.motor.car.fHealth );
    if ( !race.service || race.motor.car.fHealth != 50.5f )
    {
        return 20;
    }
    return_to_road( &race );
    if ( race.speed || race.lane || race.motor.car.fHealth != 50.5f || race.flight.recoveries != 1 )
    {
        return 20;
    }
    race.motor.car.fHealth = 0;
    race_tick( &race, 0.01f, 1, 0, 0 );
    if ( race.lives != 2 || !race.disabled || race.motor.car.fHealth != 100 )
    {
        return 20;
    }
    if ( !check_traffic( ) || !check_player_impact( ) || !check_landing( ) || !check_missed_jump( ) )
    {
        return 20;
    }
    puts( "traffic, impact, landing, missed jump OK" );
    start_grid( &race, 1 );
    for ( int i = 0; i < 20000 && !race.complete; ++i )
    {
        int section = (int)( course_position( lap_distance( race.distance ) ) );
        float aim = course[section].turn * 0.5f - race.lane / 5500;
        float error = wrap_heading( aim - race.heading ) - 0.12f * race.steering;
        int brake = section >= 130 && section < 154 && race.speed > 13000;
        race_tick( &race, 0.01f, !brake, brake, (error>0.025f) - (error<-0.025f) );
    }
    printf( "complete=%d rank=%d best=%.3f elapsed=%.3f contacts=%d rivals=%d avoidance=%d\n",
            race.complete, race.rank, race.best, race.elapsed, race.contacts, race.rival_contacts, race.avoidance );
    int places = 0;
    for ( int i = 0; i < numcars; ++i )
    {
        int pos = place_of( &race, i );
        places |= 1 << pos;
        printf( "driver=%d place=%d finish=%.3f\n", i, pos, race.finish[i] );
    }
    float stopped = race.elapsed;
    race_tick( &race, 0.01f, 1, 0, 0 );
    return race.complete && race.elapsed == stopped && race.best > 0 && places == (2<<numcars)-2 && race.avoidance ? 0 : 20;
}
