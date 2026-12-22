#include <SDL/SDL.h>
#include <stdio.h>
#include <string.h>

static const Uint8 *opening_pcm;
static int opening_left;

#include "Music.inc"
#include "ExtraSounds.inc"

static volatile int effects_level = 4, music_level = 4;
static Uint8 engine[2164];
static Uint8 impact[26820];
static Uint8 start_call[START_SAMPLE_BYTES], skid[1474], landing[6732];
static const Uint8 *cue;
static unsigned cue_left, skid_phase;
static int skidding;
static unsigned int phase;
static unsigned int increment = 256;
static unsigned int effect = sizeof( impact );
static volatile unsigned long callbacks;
static Uint32 previous_callback;
static Uint32 longest_gap;

// Load a decoded unsigned 8-bit mono sample.
static int load_sample( const char *path, Uint8 *sample, size_t length )
{
    FILE *file = fopen( path, "rb" );
    if ( !file )
    {
        return 0;
    }
    size_t read = fread( sample, 1, length, file );
    fclose( file );
    return read == length;
}

// Advance the original 11025 Hz effects once for each pair of output frames.
static int impact_pan;
static int second_frame;
static int last_left, last_right;

// Mix one effects frame with the contact sound on the side of the impact.
static void effects_frame( void )
{
    int left = ((int)engine[phase>>8]-128) / 2;
    int right = left;
    phase += increment;
    if ( phase >= sizeof( engine ) * 256 )
    {
        phase -= sizeof( engine ) * 256;
    }
    if ( effect < sizeof( impact ) )
    {
        int hit = ((int)impact[effect++]-128) / 2;
        left += impact_pan > 0 ? hit / 4 : hit;
        right += impact_pan < 0 ? hit / 4 : hit;
    }
    if ( cue_left )
    {
        int voice = ((int)( *cue++ )-128) / 2;
        left = left / 2 + voice;
        right = right / 2 + voice;
        --cue_left;
    }
    else if ( skidding )
    {
        int noise = ((int)skid[skid_phase++]-128) / 4;
        left = left * 3 / 4 + noise;
        right = right * 3 / 4 + noise;
        if ( skid_phase >= sizeof( skid ) )
        {
            skid_phase = 0;
        }
    }
    rival_frame( &left, &right );
    last_left = left > 127 ? 127 : left < -128 ? -128 : left;
    last_right = right > 127 ? 127 : right < -128 ? -128 : right;
}

// Fill an AHI signed stereo buffer, interpolating the original mono effects.
static void mix( void *unused, Uint8 *buffer, int length )
{
    if ( opening_pcm )
    {
        int n = opening_left < length ? opening_left : length;
        memcpy( buffer, opening_pcm, n );
        memset( buffer + n, 0, length - n );
        opening_pcm += n;
        opening_left -= n;
        return;
    }
    unsigned long mix_begin = profile_time( );
    Uint32 now = SDL_GetTicks( );
    if ( callbacks && now - previous_callback > longest_gap )
    {
        longest_gap = now - previous_callback;
    }
    previous_callback = now;
    ++callbacks;
    music_buffers += song_size != 0;
    Sint8 *out = (Sint8 *)buffer;
    for ( int i = 0; i + 1 < length; i += 2 )
    {
        int left = last_left;
        int right = last_right;
        if ( !second_frame )
        {
            effects_frame( );
            left = (left+last_left) / 2;
            right = (right+last_right) / 2;
        }
        second_frame ^= 1;
        left = left * effects_level / 4;
        right = right * effects_level / 4;
        if ( menu_audio )
        {
            left = 0;
            right = 0;
        }
        if ( song_size )
        {
            int l, r;
            if ( mono_song )
            {
                l = (int)song_data[song_pos>>2] - 128;
                r = l;
            }
            else
            {
                l = (Sint8)song_data[song_pos];
                r = (Sint8)song_data[song_pos+1];
            }
            song_pos += 2;
            if ( song_pos == song_size )
            {
                song_pos = 0;
            }
            if ( music_level )
            {
                l = l * music_level / 4;
                r = r * music_level / 4;
                left = menu_audio || !effects_level ? l : (left+l) / 2;
                right = menu_audio || !effects_level ? r : (right+r) / 2;
            }
        }
        out[i] = left;
        out[i+1] = right;
    }
    mix_total += profile_time( ) - mix_begin;
}

// Open the audio device with signed 8-bit stereo and start the engine.
static int start_engine( void )
{
    load_extra_sounds( );
    SDL_AudioSpec spec = { 0 };
    spec.freq = 22050;
    spec.format = AUDIO_S8;
    spec.channels = 2;
    spec.samples = 512;
    spec.callback = mix;
    if ( !load_sample( "engine.pcm", engine, sizeof( engine ) ) ||
         !load_sample( "impact.pcm", impact, sizeof( impact ) ) ||
         !load_sample( "go.pcm", start_call, sizeof( start_call ) ) ||
         !load_sample( "skid1.pcm", skid, sizeof( skid ) ) ||
         !load_sample( "landskid.pcm", landing, sizeof( landing ) ) ||
         SDL_InitSubSystem( SDL_INIT_AUDIO ) < 0 || SDL_OpenAudio( &spec, NULL ) < 0 )
    {
        return 0;
    }
    SDL_PauseAudio( 0 );
    return 1;
}

// Publish engine pitch and contact events to the audio callback.
static void engine_state( float rpm, int throttle, int contact, int slide, int landed, int go, int impact_side )
{
    SDL_LockAudio( );
    increment = 140 + (unsigned int)( rpm * 324.0f ) + 36 * throttle;
    skidding = slide;
    if ( go || landed )
    {
        cue = go ? start_call : landing;
        cue_left = go ? sizeof( start_call ) : sizeof( landing );
    }
    if ( contact && !landed )
    {
        impact_pan = impact_side;
        effect = 0;
    }
    SDL_UnlockAudio( );
}
