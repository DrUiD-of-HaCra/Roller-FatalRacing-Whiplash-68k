// Exercise menu commands, solo laps and the input tape without touching player saves.
int check_solo( void )
{
    struct RaceMenu menu = { 1, 0, 5, 0, 5, 0, 0, 0, 4, 4 };
    if ( pad_command( PLAY, 0, 0, 0 ) != SDLK_ESCAPE ||
         pad_command( BLUE, 1, 0, 0 ) != SDLK_ESCAPE ||
         pad_command( GREEN, 0, 0, 0 ) != SDLK_F3 ||
         pad_command( YELLOW, 0, 0, 0 ) != SDLK_BACKSPACE ||
         pad_command( RED, 0, 0, 1 ) != SDLK_SPACE )
    {
        return 20;
    }
    for ( int i = 0; i < 3; ++i )
    {
        menu_input( &menu, pad_command( PAD_DOWN, 1, 0, 0 ) );
    }
    menu_input( &menu, pad_command( PAD_LEFT, 1, 0, 0 ) );
    if ( menu.mode != MODE_COUNT || !menu_input( &menu, pad_command( RED, 1, 0, 0 ) ) ||
         !apply_menu( &menu ) || numcars != 1 || cup.series )
    {
        return 20;
    }
    puts( "Pad menu and solo grid OK" );
    struct Race test = { 0 };
    float length = course[track_count].distance;
    for ( int lap = 1; lap <= 5; ++lap )
    {
        test.elapsed = lap * 60;
        finish_crossing( &test, 0, lap * length - 10, lap * length + 10, 0.01f );
        if ( !!test.finish[0] != (lap == 5) )
        {
            return 20;
        }
    }
    struct Race race;
    start_grid( &race, 0 );
    int shifted = 0;
    for ( int i = 0; i < 1000; ++i )
    {
        int gas = 1, brake = 0, steer = 0;
        manual = i >= 350 && i < 850;
        shift_request = (i == 500) - (i == 700);
        input_tick( &race, &gas, &brake, &steer );
        shifted |= i == 500 && race.motor.car.byGearAyMax == 1;
    }
    float distance = race.distance;
    if ( !shifted || distance <= 0 || !save_tape( "qaSolo.rpl" ) || !load_tape( "qaSolo.rpl" ) )
    {
        printf( "Shift=%d distance=%.2f\n", shifted, distance );
        return 20;
    }
    playback = 1;
    start_grid( &race, 0 );
    while ( cursor < tape.count )
    {
        int gas = 0, brake = 0, steer = 0;
        input_tick( &race, &gas, &brake, &steer );
    }
    printf( "Solo distance=%.3f replay=%.3f\n", distance, race.distance );
    if ( distance != race.distance || race.rank != 1 || race.contacts )
    {
        return 20;
    }
    playback = 0;
    records = (struct TrialTimes){ 1 };
    if ( save_lap( "qaTrial.dat", 5, 2, 45.25f ) != 1 ||
         save_lap( "qaTrial.dat", 5, 1, 46.0f ) != 0 ||
         save_lap( "qaTrial.dat", 5, 4, 44.5f ) != 1 )
    {
        return 20;
    }
    read_times( "qaTrial.dat" );
    printf( "Record=%u car=%u\n", records.best[4], records.model[4] );
    return records.best[4] == 44500 && records.model[4] == 4 ? 0 : 20;
}
