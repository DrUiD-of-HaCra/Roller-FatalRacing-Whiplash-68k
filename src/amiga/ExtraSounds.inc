// Keep the extra samples optional for existing RC2 installations.
enum { SECOND_ENGINE, SHIFT_SOUND, NEW_LAP, PIT_IN, EXPLOSION, REPAIRED, FINAL_LAP, EXTRA_SOUNDS };
static Uint8 extras[EXTRA_SOUNDS][40000];
static unsigned extra_size[EXTRA_SOUNDS];
static unsigned near_phase, near_step;
static int near_left, near_right;

// Read each converted voice or effect once before opening AHI.
static void load_extra_sounds( void )
{
    const char *names[] = { "engine2.pcm", "grshift.pcm", "newlap.pcm", "pitin.pcm", "explo.pcm", "fixed.pcm", "final1.pcm" };
    for ( int i = 0; i < EXTRA_SOUNDS; ++i )
    {
        FILE *file = fopen( names[i], "rb" );
        if ( file )
        {
            unsigned size = fread( extras[i], 1, sizeof( extras[i] ), file );
            if ( !ferror( file ) && feof( file ) )
            {
                extra_size[i] = size;
            }
            fclose( file );
        }
    }
}

// Mix the nearest rival with attenuation and stereo placement from the race.
static void rival_frame( int *left, int *right )
{
    if ( !near_step || !extra_size[SECOND_ENGINE] )
    {
        return;
    }
    int value = (int)extras[SECOND_ENGINE][near_phase>>8] - 128;
    *left += value * near_left / 128;
    *right += value * near_right / 128;
    near_phase += near_step;
    if ( near_phase >= extra_size[SECOND_ENGINE] * 256 )
    {
        near_phase %= extra_size[SECOND_ENGINE] * 256;
    }
}
