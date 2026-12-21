// Select one audible rival and a single event before entering the audio lock.
static void race_sound( const struct Race *race, int previous_lap, int service, int lives, int gear, int repaired )
{
    int volume = 0, pan = 0, step = 0;
    int event = -1;
    if ( !intro_number && !race->complete && !race->countdown )
    {
        float nearest = 10000;
        float length = course[sections].distance;
        for ( int i = 1; i < numcars; ++i )
        {
            const struct TrafficCar *car = race->grid + i;
            float gap = fabsf( car->distance - race->grid[0].distance );
            float side = car->lane - race->lane;
            float distance = fminf( gap, length-gap ) + 0.5f * fabsf( side );
            if ( distance < nearest && car->health > 0 )
            {
                nearest = distance;
                volume = (int)( (10000-distance) * 0.0025f );
                pan = (int)fmaxf( -16, fminf( 16, side / 128 ) );
                step = 140 + (int)fminf( 360, fabsf( car->forward ) * 0.015f );
            }
        }
        if ( race->lives < lives )
        {
            event = EXPLOSION;
        }
        else if ( race->lap > previous_lap )
        {
            event = race->lap == lap_limit( ) ? FINAL_LAP : NEW_LAP;
        }
        else if ( race->service && !service )
        {
            event = PIT_IN;
        }
        else if ( repaired )
        {
            event = REPAIRED;
        }
        else if ( gear != race->motor.car.byGearAyMax )
        {
            event = SHIFT_SOUND;
        }
    }
    SDL_LockAudio( );
    near_left = volume * (16-pan) / 32;
    near_right = volume * (16+pan) / 32;
    near_step = step;
    if ( event >= 0 && extra_size[event] && (!cue_left || event != SHIFT_SOUND) )
    {
        cue = extras[event];
        cue_left = extra_size[event];
    }
    SDL_UnlockAudio( );
}
