#define GAME
#include "GridGL.c"
#ifdef FLAT_MESH
#include "DrawMesh.inc"
#endif

static unsigned char nearest[32768];
static int allocated;

// Free the GL resources before closing the shared library.
static void finish_gl( void )
{
#ifdef FLAT_MESH
    release_skins( );
#endif
    glDeleteTextures( allocated, textures );
#ifndef SDL_RENDERER
    mglDeleteContext( );
    MiniGLClose( );
#endif
}

#ifdef DIRECT
#include "Direct.inc"
#else

// Convert the true-color readback to the nearest SDL palette index.
static void start_gl( void )
{
    FILE *p = fopen( "PALETTE.PAL", "rb" );
    if ( !p || !fread( palette, sizeof( palette ), 1, p ) )
    {
        exit( 20 );
    }
    fclose( p );
    for ( int i = 0; i < 32768; ++i )
    {
        int best = 65536;
        for ( int j = 0; j < 256; ++j )
        {
            int r = (i>>10) * 2 - palette[j][0];
            int g = ((i>>5)&31) * 2 - palette[j][1];
            int b = (i&31) * 2 - palette[j][2];
            int error = r * r + g * g + b * b;
            if ( error < best )
            {
                best = error;
                nearest[i] = j;
            }
        }
    }
    if ( !MiniGLOpen( ) )
    {
        puts( "MiniGL 29.1 required" );
        exit( 20 );
    }
    mglChooseWindowMode( GL_TRUE );
    mglChoosePixelDepth( 16 );
    mglChooseZBufferDepth( 16 );
    if ( !mglCreateContext( 0, 0, 320, 200 ) )
    {
        MiniGLClose( );
        puts( "MiniGL context failed" );
        exit( 20 );
    }
    atexit( finish_gl );
    glViewport( 0, 0, 320, 200 );
    glEnable( GL_DEPTH_TEST );
    glDepthFunc( GL_LEQUAL );
    glEnable( GL_ALPHA_TEST );
    glAlphaFunc( GL_GREATER, 0.5f );
    glClearColor( 1, 0, 1, 1 );
}

#endif

// Rasterize in MiniGL and preserve the original sky wherever no surface was drawn.
void render_native( int count, int layers, int first, unsigned char **tiles, unsigned *masks, unsigned char *image )
{
#ifdef DIRECT
    if ( !active )
    {
        puts( "Direct rendering requires a video mode" );
        exit( 20 );
    }
#else
    static int started;
    if ( !started )
    {
        start_gl( );
        started = 1;
    }
#endif
    if ( layers > allocated )
    {
        glGenTextures( layers - allocated, textures + allocated );
        allocated = layers;
    }
    for ( int i = first; i < layers; ++i )
    {
        widths[i] = (masks[i]&255) + 1;
        for ( int j = 0; j < widths[i] * 64; ++j )
        {
            int c = tiles[i][j / widths[i] * 256 + j % widths[i]];
            for ( int k = 0; k < 3; ++k )
            {
                rgba[j][k] = palette[c][k] * 255 / 63;
            }
            rgba[j][3] = c ? 255 : 0;
        }
        bind_tile( i );
    }
#ifdef DIRECT
#ifdef SDL_RENDERER
    extern int race_scale, video_width, video_height;
    if ( race_scale < 8 )
    {
        int width = video_width * race_scale / 8;
        int height = video_height * race_scale / 8;
        glViewport( (video_width-width) / 2, (video_height-height) / 2, width, height );
    }
#endif
    sky_color( image[199*320+160] );
    glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
    plane( image, 320, 0, 1 );
    draw_grid( count );
#ifdef FLAT_MESH
    draw_bodies( );
#endif
#ifdef SDL_RENDERER
    if ( race_scale < 8 )
    {
        glViewport( 0, 0, video_width, video_height );
    }
#endif
#else
    draw_grid( count );
    glReadPixels( 0, 0, 320, 200, GL_RGBA, GL_UNSIGNED_BYTE, screen );
    mglSwitchDisplay( );
    if ( glGetError( ) != GL_NO_ERROR )
    {
        puts( "MiniGL draw error" );
        exit( 20 );
    }
    for ( int y = 0; y < 200; ++y )
    {
        for ( int x = 0; x < 320; ++x )
        {
            unsigned char *p = screen + ((199-y)*320+x) * 4;
            int key = ((p[0]>>3)<<10) | ((p[1]>>3)<<5) | (p[2]>>3);
            if ( key != 31775 )
            {
                image[y*320+x] = nearest[key];
            }
        }
    }
#endif
}
