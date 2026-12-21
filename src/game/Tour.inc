// The score table is shared with ROLLER frontend_data.c.
static const int awards[16] = { 25, 18, 16, 14, 12, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };

struct Cup
{
    unsigned generation, series, round, model, grid, score[16];
};
static struct Cup cup;
static int counted, saved_round;

// Check a fixed-size record before accepting its contents.
static unsigned signature( const void *data, unsigned length )
{
    const unsigned char *p = data;
    unsigned hash = 2166136261u;
    while ( length-- )
    {
        hash = (hash ^ *p++) * 16777619u;
    }
    return hash;
}

// Write a record with its checksum last so a short write is detectable.
static int put_record( const char *path, const void *data, unsigned length )
{
    FILE *f = fopen( path, "wb" );
    if ( !f )
    {
        return 0;
    }
    unsigned hash = signature( data, length );
    int ok = fwrite( data, length, 1, f ) == 1 && fwrite( &hash, sizeof( hash ), 1, f ) == 1;
    return fclose( f ) == 0 && ok;
}

// Require an exact size, including the final checksum.
static int get_record( const char *path, void *data, unsigned length )
{
    FILE *f = fopen( path, "rb" );
    if ( !f )
    {
        return 0;
    }
    unsigned hash;
    int ok = fread( data, length, 1, f ) == 1 && fread( &hash, sizeof( hash ), 1, f ) == 1 &&
             fgetc( f ) == EOF && hash == signature( data, length );
    fclose( f );
    return ok;
}

// Keep single-car time trials out of championship saves.
static int valid_grid( unsigned grid )
{
    return grid == 2 || grid == 5 || grid == 8 || grid == 16;
}

// Retrieve the latest intact checkpoint from alternating files.
static struct Cup read_cup( const char *a, const char *b )
{
    struct Cup best = { 0 };
    for ( int i = 0; i < 2; ++i )
    {
        struct Cup next;
        if ( get_record( i ? b : a, &next, sizeof( next ) ) && next.generation > best.generation &&
             next.series >= 1 && next.series <= 3 && next.round <= 8 && next.model < MODELS &&
             valid_grid( next.grid ) )
        {
            best = next;
        }
    }
    return best;
}

// Commit the current results without overwriting the last intact round.
static int checkpoint( struct Cup *state, const char *a, const char *b )
{
    struct Cup next = *state;
    ++next.generation;
    if ( !put_record( next.generation & 1 ? a : b, &next, sizeof( next ) ) )
    {
        return 0;
    }
    *state = next;
    return 1;
}

// Score once at the player's finish, ordering unfinished rivals by distance.
static void score_round( struct Cup *state, const struct Race *race )
{
    for ( int i = 0; i < numcars; ++i )
    {
        state->score[i] += awards[place_of( race, i )-1] + race->kills[i] +
                           (race->fastest_time > 0 && i == race->fastest);
    }
    ++state->round;
}

// Resolve tied scores in grid order.
static int standing( const struct Cup *state, int driver )
{
    int place = 1;
    for ( int i = 0; i < (int)state->grid; ++i )
    {
        place += state->score[i] > state->score[driver] ||
                 (state->score[i]==state->score[driver] && i<driver);
    }
    return place;
}

// Validate standings, bonuses, round rotation and fallback after a torn write.
static int cup_test( void )
{
    numcars = 16;
    struct Cup state = { 0, 3, 0, 7, 16, { 0 } };
    struct Race test = { 0 };
    for ( int i = 0; i < 16; ++i )
    {
        test.finish[i] = 100 + i;
    }
    test.kills[1] = 2;
    test.fastest = 2;
    test.fastest_time = 28;
    for ( int i = 1; i <= 8; ++i )
    {
        score_round( &state, &test );
        if ( !checkpoint( &state, "qa0.tmp", "qa1.tmp" ) )
        {
            return 20;
        }
        struct Cup copy = read_cup( "qa0.tmp", "qa1.tmp" );
        if ( copy.round != i || copy.score[0] != 25*i || copy.score[1] != 20*i ||
             copy.score[2] != 17*i || standing( &copy, 15 ) != 16 )
        {
            return 20;
        }
    }
    if ( !put_record( "qa1.tmp", &state, 4 ) )
    {
        return 20;
    }
    struct Cup previous = read_cup( "qa0.tmp", "qa1.tmp" );
    printf( "round=%u leader=%u fallback=%u\n", state.round, state.score[0], previous.round );
    return previous.round == 7 ? 0 : 20;
}
