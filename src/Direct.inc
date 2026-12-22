#include <string.h>

enum { PLANE_COUNT = 90 };
static int active;
static int bounds[PLANE_COUNT][4], background = -1;

static GLuint planes[PLANE_COUNT];
static unsigned int lut[256], block[4096];
static unsigned char saved[PLANE_COUNT][4096], valid[PLANE_COUNT];

// Clear the race background once and omit matching margins from the sky tiles.
static void sky_color( int index )
{
    if ( index != background )
    {
        memset( valid, 0, 20 );
        background = index;
    }
    glClearColor( palette[index][0] / 63.f, palette[index][1] / 63.f, palette[index][2] / 63.f, 1 );
}

#ifdef SDL_RENDERER

// Return the two large staging buffers on mode changes and failed setup.
static void free_staging( void )
{
    free( faces );
    free( atlas );
    faces = NULL;
    atlas = NULL;
}
#endif

// Release renderer resources while SDL still owns a live window.
void end_direct( void )
{
    if ( active )
    {
        glDeleteTextures( PLANE_COUNT, planes );
        finish_gl( );
#ifdef SDL_RENDERER
        free_staging( );
#endif
        allocated = 0;
        active = 0;
    }
}

// Use the SDL window for both rendering and keyboard focus.
#ifdef SDL_RENDERER
int open_direct( void )
#else
int open_direct( struct Window *window )
#endif
{
    FILE *p = fopen( "PALETTE.PAL", "rb" );
    if ( !p )
    {
        return 0;
    }
    int ok = fread( palette, sizeof( palette ), 1, p );
    fclose( p );
#ifdef SDL_RENDERER
    if ( !ok )
    {
        SDL_SetError( "Incomplete PALETTE.PAL" );
        return 0;
    }
    if ( SDL_MiniGL_Bind( ) != 0 )
    {
        return 0;
    }
    faces = malloc( 8192 * sizeof( *faces ) );
    atlas = calloc( 512, sizeof( *atlas ) );
    if ( !faces || !atlas )
    {
        free_staging( );
        SDL_SetError( "Insufficient memory for GL buffers" );
        return 0;
    }
#else
    if ( !ok || !MiniGLOpen( ) )
    {
        puts( "MiniGL 29.1 or palette unavailable" );
        return 0;
    }
    mglChoosePixelDepth( 16 );
    mglChooseZBufferDepth( 16 );
    if ( !mglCreateContextFromWindow( window ) )
    {
        puts( "MiniGL window context failed" );
        MiniGLClose( );
        return 0;
    }
#endif
    active = 1;
    for ( int i = 0; i < 256; ++i )
    {
        unsigned int color = 0;
        for ( int k = 0; k < 3; ++k )
        {
            color = (color<<8) | (palette[i][k]*255/63);
        }
        lut[i] = (color<<8) | 255;
    }
    memset( valid, 0, sizeof( valid ) );
    glGenTextures( PLANE_COUNT, planes );
#ifdef SDL_RENDERER
    extern int video_width, video_height;
    glViewport( 0, 0, video_width, video_height );
#else
    glViewport( 0, 0, 320, 200 );
#endif
    glDepthFunc( GL_LEQUAL );
    glEnable( GL_ALPHA_TEST );
    glAlphaFunc( GL_GREATER, 0.5f );
    glClearColor( 0, 0, 0, 1 );
    return 1;
}

// Draw only nonempty blocks and retain unchanged textures between frames.
static void plane( const unsigned char *pixels, int pitch, int overlay, int scale )
{
    glDisable( GL_DEPTH_TEST );
    glEnable( GL_TEXTURE_2D );
    glColor4f( 1, 1, 1, 1 );
    // Opaque 640 screens share texture slots with the keyed race overlay.
    static int previous_opaque;
    int opaque = scale == 2 && !overlay;
    if ( opaque != previous_opaque )
    {
        memset( valid, 0, sizeof( valid ) );
        previous_opaque = opaque;
    }
    int columns = 5 * scale;
    int count = scale == 2 ? 70 : 20;
    for ( int i = 0; i < count; ++i )
    {
        int id = i + overlay * 20;
        int x = i % columns * 64;
        int y = i / columns * 64;
        int rows = 200 * scale - y < 64 ? 200 * scale - y : 64;
        int *box = bounds[id];
        int changed = !valid[id];
        for ( int j = 0; j < rows; ++j )
        {
            const unsigned char *src = pixels + (y+j) * pitch + x;
            unsigned char *dst = saved[id] + j * 64;
            if ( changed || memcmp( dst, src, 64 ) )
            {
                changed = 1;
                memcpy( dst, src, 64 );
            }
        }
        if ( changed )
        {
            valid[id] = 1;
            int skip = overlay ? 253 : background;
            box[0] = 64;
            box[1] = rows;
            box[2] = 0;
            box[3] = 0;
            for ( int j = 0; j < rows * 64; ++j )
            {
                int c = saved[id][j];
                block[j] = overlay && c == 253 ? 0 : lut[c];
            }
            for ( int row = 0; row < rows; ++row )
            {
                const unsigned char *line = saved[id] + 64 * row;
                int left = 0;
                while ( left < 64 && line[left] == skip )
                {
                    ++left;
                }
                if ( left == 64 )
                {
                    continue;
                }
                int right = 64;
                while ( line[right-1] == skip )
                {
                    --right;
                }
                box[0] = left < box[0] ? left : box[0];
                box[1] = row < box[1] ? row : box[1];
                box[2] = right > box[2] ? right : box[2];
                box[3] = row + 1;
            }
        }
        if ( !box[3] )
        {
            continue;
        }
        glBindTexture( GL_TEXTURE_2D, planes[id] );
        if ( changed )
        {
            glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
            glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
            glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, 64, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, block );
        }
        glBegin( GL_TRIANGLE_FAN );
        for ( int j = 0; j < 4; ++j )
        {
            int u = box[j == 1 || j == 2 ? 2 : 0];
            int v = box[j >= 2 ? 3 : 1];
            glTexCoord2f( u / 64.f, (float)( v ) / rows );
            glVertex3f( (x+u) / (160.f*scale) - 1, 1 - (y+v) / (100.f*scale), 0 );
        }
        glEnd( );
    }
    glEnable( GL_DEPTH_TEST );
}

// Use the original menu and results palettes for opaque indexed frames.
void front_palette( const SDL_Color *colors )
{
    for ( int i = 0; i < 256; ++i )
    {
        lut[i] = ((unsigned)colors[i].r<<24) | ((unsigned)colors[i].g<<16) | ((unsigned)colors[i].b<<8) | 255;
    }
    memset( valid, 0, sizeof( valid ) );
}

// Present exactly once per frame, with optional readback in the QA build only.
void present_direct( const unsigned char *pixels, int pitch, int intro, int sample )
{
    // Modes 2 and 3 use the 640-pixel surface, opaque and keyed respectively.
    int overlay = intro == 0 || intro == 3;
    if ( !overlay )
    {
        if ( background != -1 )
        {
            memset( valid, 0, 20 );
            background = -1;
        }
        glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
    }
    plane( pixels, pitch, overlay, intro >= 2 ? 2 : 1 );
#ifdef DIRECT_QA
    if ( sample == 0 || sample == 25 || sample == 49 )
    {
        char name[32];
#ifdef FLAT_MESH
        sprintf( name, "flat%d.rgba", sample );
#else
        sprintf( name, "direct%d.rgba", sample );
#endif
#ifdef SDL_RENDERER
        extern int video_width, video_height;
        size_t bytes = video_width * video_height * 4;
        unsigned char *readback = malloc( bytes );
        if ( !readback )
        {
            exit( 20 );
        }
        glReadPixels( 0, 0, video_width, video_height, GL_RGBA, GL_UNSIGNED_BYTE, readback );
#else
        size_t bytes = sizeof( screen );
        unsigned char *readback = screen;
        glReadPixels( 0, 0, 320, 200, GL_RGBA, GL_UNSIGNED_BYTE, screen );
#endif
        FILE *file = fopen( name, "wb" );
        if ( !file || !fwrite( readback, bytes, 1, file ) || fclose( file ) )
        {
            exit( 20 );
        }
#ifdef SDL_RENDERER
        free( readback );
#endif
    }
#endif
#ifdef SDL_RENDERER
    SDL_GL_SwapBuffers( );
#else
    mglSwitchDisplay( );
#endif
    int error = glGetError( );
    if ( error )
    {
        printf( "MiniGL error %d\n", error );
        exit( 20 );
    }
}
