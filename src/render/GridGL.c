#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef SDL_RENDERER
#include <SDL/SDL.h>
#include <SDL/SDL_opengl.h>
#else
#include <proto/minigl.h>
#endif

#ifdef SDL_RENDERER
int (*faces)[24];
#else
int faces[8192][24];
#endif
static int widths[1024];
static GLuint textures[1024];
static unsigned char palette[256][3], rgba[8192][4], screen[320 * 200 * 4];

#ifdef FLAT_MESH
#include "Mesh.h"
#include <string.h>
extern int world_key[8192];

// Set the camera projection for the unprojected track.
static void perspective( float bias );

// Restore screen coordinates for overlays.
static void restore_screen( void );
#endif

static unsigned char cutout[1024];
static int order[8192], distance_key[8192];

// Draw masked surfaces from far to near after solid geometry.
static void schedule( int count )
{
    int first = 0;
    for ( int i = 0; i < count; ++i )
    {
        int t = faces[i][1];
        if ( t < 0 ? faces[i][2] >= 0 : !cutout[t] )
        {
            order[first++] = i;
        }
    }
#ifdef FLAT_MESH
    // Reorder only opaque materials, retaining the order inside each bucket.
    static int offsets[1026], sorted[8192];
    memset( offsets, 0, sizeof( offsets ) );
    for ( int i = 0; i < first; ++i )
    {
        ++offsets[faces[order[i]][1]+2];
    }
    for ( int i = 1; i < 1026; ++i )
    {
        offsets[i] += offsets[i-1];
    }
    for ( int i = 0; i < first; ++i )
    {
        int face = order[i];
        sorted[offsets[faces[face][1]+1]++] = face;
    }
    memcpy( order, sorted, first * sizeof( int ) );
#endif
    int end = first;
    for ( int i = 0; i < count; ++i )
    {
        int *f = faces[i];
        if ( f[1] < 0 ? f[2] >= 0 : !cutout[f[1]] )
        {
            continue;
        }
        int key = f[6];
        for ( int j = 1; j < f[0]; ++j )
        {
            if ( key > f[6+j*5] )
            {
                key = f[6+j*5];
            }
        }
#ifdef FLAT_MESH
        if ( f[3] < 0 )
        {
            key = world_key[i];
        }
#endif
        int at = end++;
        while ( at > first && distance_key[at-1] > key )
        {
            distance_key[at] = distance_key[at-1];
            order[at] = order[at-1];
            --at;
        }
        distance_key[at] = key;
        order[at] = i;
    }
}

// Apply the tile using nearest-neighbor sampling.
static void bind_tile( int i )
{
    cutout[i] = 0;
    for ( int j = 0; j < widths[i] * 64; ++j )
    {
        if ( !rgba[j][3] )
        {
            cutout[i] = 1;
            break;
        }
    }
    glBindTexture( GL_TEXTURE_2D, textures[i] );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
    glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, widths[i], 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba );
}

#ifndef GAME
// Upload a tile once with palette index zero as a cutout.
static void upload( FILE *file, int i )
{
    if ( !fread( &widths[i], 4, 1, file ) || (widths[i] != 64 && widths[i] != 128) )
    {
        exit( 20 );
    }
    for ( int j = 0; j < widths[i] * 64; ++j )
    {
        int c = fgetc( file );
        if ( c < 0 )
        {
            exit( 20 );
        }
        for ( int k = 0; k < 3; ++k )
        {
            rgba[j][k] = palette[c][k] * 255 / 63;
        }
        rgba[j][3] = c ? 255 : 0;
    }
    bind_tile( i );
}
#endif

// Replay the same projected mesh on each backend.
static void draw_grid( int count )
{
#ifndef DIRECT
    glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
#endif
    schedule( count );
#ifdef FLAT_MESH
    int world = 0;
    int world_faces = 0;
    int world_draws = 0;
#endif
    int previous = -2;
    for ( int i = 0; i < count; ++i )
    {
        int *f = faces[order[i]];
#ifdef FLAT_MESH
        int space = f[3] < 0 ? -f[3] : 0;
        if ( world != space )
        {
            world = space;
            if ( world )
            {
                perspective( world == 2 ? 0.975f : 1.f );
                glLoadMatrixf( camera );
            }
            else
            {
                restore_screen( );
            }
        }

#endif
        int t = f[1];
        if ( t >= 0 )
        {
            if ( previous < 0 )
            {
                glEnable( GL_TEXTURE_2D );
                glColor4f( 1, 1, 1, 1 );
            }
            if ( previous != t )
            {
                glBindTexture( GL_TEXTURE_2D, textures[t] );
            }
        }
        else
        {
            int c = f[2];
            if ( previous != -1 )
            {
                glDisable( GL_TEXTURE_2D );
            }
            if ( c < 0 )
            {
                glDisable( GL_ALPHA_TEST );
                glEnable( GL_BLEND );
                glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
                glDepthMask( GL_FALSE );
                glColor4f( 0, 0, 0, c == -2 ? 0.57f : 0.38f );
            }
            else
            {
                glColor4f( palette[c][0] / 63.f, palette[c][1] / 63.f, palette[c][2] / 63.f, 1 );
            }
        }
        previous = t;
#ifdef FLAT_MESH
        if ( world && t >= 0 )
        {
            static const int corners[] = { 0, 1, 2, 0, 2, 3 };
            static float xyz[192][3], uv[192][2];
            int n = 0;
            float scale = 1.f / (65536.f*widths[t]);
            do
            {
                for ( int j = 0; j < 6; ++j )
                {
                    int *v = f + 4 + corners[j] * 5;
                    memcpy( xyz[n], v, sizeof( xyz[n] ) );
                    uv[n][0] = v[3] * scale;
                    uv[n][1] = v[4] / 4194304.f;
                    ++n;
                }
                ++world_faces;
                if ( i + 1 == count || n == 192 )
                {
                    break;
                }
                f = faces[order[i+1]];
                if ( f[1] != t || f[3] >= 0 )
                {
                    break;
                }
                ++i;
            }
            while ( 1 );
            glEnableClientState( GL_VERTEX_ARRAY );
            glEnableClientState( GL_TEXTURE_COORD_ARRAY );
            glVertexPointer( 3, GL_FLOAT, 0, xyz );
            glTexCoordPointer( 2, GL_FLOAT, 0, uv );
            glDrawArrays( GL_TRIANGLES, 0, n );
            glDisableClientState( GL_TEXTURE_COORD_ARRAY );
            glDisableClientState( GL_VERTEX_ARRAY );
            ++world_draws;
            continue;
        }
        world_faces += !!world;
        world_draws += !!world;
#endif
        glBegin( GL_TRIANGLE_FAN );
        for ( int j = 0; j < f[0]; ++j )
        {
            int *v = f + 4 + j * 5;
            if ( t >= 0 )
            {
                glTexCoord2f( v[3] / (65536.f*widths[t]), v[4] / 4194304.f );
            }
#ifdef FLAT_MESH
            if ( world )
            {
                float xyz[3];
                memcpy( xyz, v, sizeof( xyz ) );
                glVertex3f( xyz[0], xyz[1], xyz[2] );
                continue;
            }
#endif
            float w = t >= 0 && f[3] && v[2] > 0 ? 10000000.f / v[2] : 1;
            glVertex4f( (v[0]/160.f-1) * w, (1-v[1]/100.f) * w, (1-v[2]/500000000.f) * w, w );
        }
        glEnd( );
        if ( t < 0 && f[2] < 0 )
        {
            glDepthMask( GL_TRUE );
            glDisable( GL_BLEND );
            glEnable( GL_ALPHA_TEST );
        }
    }
#ifdef FLAT_MESH
    if ( world )
    {
        restore_screen( );
    }
#ifdef DIRECT_QA
    static int printed;
    if ( !printed )
    {
        printf( "world_quads=%d world_draws=%d other_faces=%d\n", world_faces, world_draws, count - world_faces );
        printed = 1;
    }
#endif
#endif
#ifndef GAME
    mglSwitchDisplay( );
#endif
}

#ifndef GAME
// Check context creation and time repeated draws without file transfers.
int main( void )
{
    int h[4];
    FILE *p = fopen( "PALETTE.PAL", "rb" );
    FILE *f = fopen( "frame1.bin", "rb" );
    if ( !p || !f || !fread( palette, sizeof( palette ), 1, p ) || !fread( h, sizeof( h ), 1, f ) ||
         h[1] < 1 || h[1] > 8192 || h[2] < 1 || h[2] > 1024 || h[3] || fseek( f, 64000, SEEK_CUR ) ||
         !fread( faces, h[1] * sizeof( faces[0] ), 1, f ) )
    {
        return 20;
    }
    fclose( p );
    for ( int i = 0; i < h[1]; ++i )
    {
        int *row = faces[i];
        if ( row[0] < 3 || row[0] > 4 || row[1] >= h[2] || (row[1]<0 && row[2]>255) )
        {
            return 20;
        }
    }
    puts( "opening MiniGL" );
    fflush( stdout );
    if ( !MiniGLOpen( ) )
    {
        puts( "open failed" );
        return 20;
    }
    mglChooseWindowMode( GL_TRUE );
    mglChoosePixelDepth( 16 );
    mglChooseZBufferDepth( 16 );
    if ( !mglCreateContext( 0, 0, 320, 200 ) )
    {
        puts( "context failed" );
        MiniGLClose( );
        return 20;
    }
    puts( "context ok" );
    fflush( stdout );
    glViewport( 0, 0, 320, 200 );
    glEnable( GL_DEPTH_TEST );
    glDepthFunc( GL_LEQUAL );
    glEnable( GL_ALPHA_TEST );
    glAlphaFunc( GL_GREATER, 0.5f );
    glGenTextures( h[2], textures );
    for ( int i = 0; i < h[2]; ++i )
    {
        upload( f, i );
    }
    fclose( f );
    draw_grid( h[1] );
    clock_t start = clock( );
    for ( int i = 0; i < 10; ++i )
    {
        draw_grid( h[1] );
    }
    printf( "10 frames ticks=%ld hz=%ld error=%lu\n", (long)(clock( )-start), (long)CLOCKS_PER_SEC, (unsigned long)glGetError( ) );
    glReadPixels( 0, 0, 320, 200, GL_RGBA, GL_UNSIGNED_BYTE, screen );
    FILE *out = fopen( "mini.rgba", "wb" );
    if ( out )
    {
        fwrite( screen, sizeof( screen ), 1, out );
        fclose( out );
    }
    glDeleteTextures( h[2], textures );
    mglDeleteContext( );
    MiniGLClose( );
    return 0;
}

#endif
