// Store the best clean solo lap for each circuit in integer milliseconds.
struct TrialTimes
{
    unsigned version, best[24], model[24];
};
static struct TrialTimes records;
static int trial_invalid;

// Read one table for the entire season, accepting only known car models.
static void read_times( const char *path )
{
    if ( !get_record( path, &records, sizeof( records ) ) || records.version != 1 )
    {
        memset( &records, 0, sizeof( records ) );
        records.version = 1;
    }
    for ( int i = 0; i < 24; ++i )
    {
        if ( records.model[i] >= MODELS )
        {
            records.best[i] = 0;
            records.model[i] = 0;
        }
    }
}

// Report a failed write without claiming that the lap is persistent.
static int save_lap( const char *path, int track, unsigned model, float time )
{
    if ( track < FIRST_TRACK || track > LAST_TRACK || model >= MODELS || !(time > 0 && time < 86400) )
    {
        return 0;
    }
    unsigned ms = (unsigned)( time * 1000 + 0.5f );
    int i = track - 1;
    if ( !ms || (records.best[i] && records.best[i] <= ms) )
    {
        return 0;
    }
    struct TrialTimes next = records;
    next.best[i] = ms;
    next.model[i] = model;
    if ( !put_record( path, &next, sizeof( next ) ) )
    {
        return -1;
    }
    records = next;
    return 1;
}
