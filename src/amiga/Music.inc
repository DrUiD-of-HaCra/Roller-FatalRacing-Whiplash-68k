#include <stdlib.h>

static int music_enabled, song_id, menu_audio;
static Uint8 *song_data;
static unsigned song_pos, song_size;
static int mono_song;
static volatile unsigned music_buffers;

// Swap the complete song under the audio lock. Never read a file in the callback.
static int select_song( int id )
{
    static const char *names[] = { NULL, "INGAME1", "INGAME2", "INGAME3", "INGAME4",
                                    "TITLE", "OPTIONS", "LEADBORD", "WINONE", "WINTWO" };
    if ( id == song_id )
    {
        return 1;
    }
    Uint8 *data = NULL;
    unsigned size = 0;
    int mono = 0;
    if ( id )
    {
        char path[20];
        snprintf( path, sizeof( path ), "%s.s8s", names[id] );
        FILE *file = fopen( path, "rb" );
        if ( !file )
        {
            mono = 1;
            snprintf( path, sizeof( path ), "%s.pcm", names[id] );
            file = fopen( path, "rb" );
        }
        if ( file )
        {
            fseek( file, 0, SEEK_END );
            long bytes = ftell( file );
            rewind( file );
            if ( bytes > 0 && (mono ? bytes <= 4000000 : bytes <= 26460000 && !(bytes&1)) )
            {
                data = malloc( bytes );
                if ( data && fread( data, 1, bytes, file ) == bytes )
                {
                    // Track the output byte position even for legacy mono songs.
                    size = mono ? bytes * 4 : bytes;
                }
            }
            fclose( file );
        }
        if ( !size )
        {
            free( data );
            return 0;
        }
    }
    SDL_LockAudio( );
    Uint8 *old = song_data;
    song_data = data;
    mono_song = mono;
    song_pos = 0;
    song_size = size;
    song_id = id;
    SDL_UnlockAudio( );
    free( old );
    return 1;
}
