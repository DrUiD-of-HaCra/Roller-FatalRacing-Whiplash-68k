#include <adlmidi.h>
#include <cstdio>

// Render the supplied HMP score with the same OPL bank as rollersound.c.
int main( int argc, char **argv )
{
    if ( argc != 3 )
    {
        return 2;
    }
    auto synth = adl_init( 22050 );
    if ( !synth || adl_setBank( synth, 0 ) < 0 || adl_openFile( synth, argv[1] ) < 0 )
    {
        return 3;
    }
    adl_setLoopEnabled( synth, 0 );
    FILE *out = fopen( argv[2], "wb" );
    if ( !out )
    {
        return 4;
    }
    short buffer[8192];
    int total = 0;
    for ( ; ; )
    {
        int n = adl_play( synth, 8192, buffer );
        if ( n <= 0 )
        {
            break;
        }
        total += n;
        if ( total > 44100 * 600 || fwrite( buffer, sizeof( short ), n, out ) != n )
        {
            return 5;
        }
    }
    adl_close( synth );
    return fclose( out ) || total < 44100;
}
