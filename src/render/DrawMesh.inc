#include "Mesh.h"
#include <string.h>

static GLuint skins[8];
#ifdef SDL_RENDERER
static unsigned char (*atlas)[512][4];
#else
static unsigned char atlas[512][512][4];
#endif
static GLfloat positions[16][300][3], coords[16][300][2];
static int uv_ready[16];
static struct CarBatch cached[16];

// Discard the model atlases before destroying their owning context.
static void release_skins( void )
{
    glDeleteTextures( 8, skins );
    memset( skins, 0, sizeof( skins ) );
}

// Convert an original six-bit palette entry without applying lighting.
static void put_color( unsigned char *dst, int index, int opaque )
{
    for ( int k = 0; k < 3; ++k )
    {
        dst[k] = palette[index][k] * 255 / 63;
    }
    dst[3] = opaque ? 255 : 0;
}

// Pack 54 animated tiles and an opaque palette strip into one model texture.
static void bind_skin( int id )
{
    if ( skins[id] )
    {
        glBindTexture( GL_TEXTURE_2D, skins[id] );
        return;
    }
    for ( int t = 0; t < 54; ++t )
    {
        const unsigned char *src = body_tiles[id][t];
        for ( int y = 0; y < 64; ++y )
        {
            for ( int x = 0; x < 64; ++x )
            {
                int c = src[y*256+x];
                put_color( atlas[(t/8)*64+y][(t%8)*64+x], c, c != 0 );
            }
        }
    }
    for ( int c = 0; c < 256; ++c )
    {
        put_color( atlas[480][c], c, 1 );
    }
    glGenTextures( 1, &skins[id] );
    glBindTexture( GL_TEXTURE_2D, skins[id] );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
    glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA, 512, 512, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas );
}

// Use the original camera center and reciprocal depth convention.
static void perspective( float bias )
{
    GLfloat projection[16] = { 0 };
    projection[0] = lens / 160.f;
    projection[5] = lens / 100.f;
    projection[8] = -1.5f / 160.f;
    projection[9] = 0.155f;
    projection[10] = 1;
    projection[11] = 1;
    projection[14] = -160.f / bias;
    glMatrixMode( GL_PROJECTION );
    glLoadMatrixf( projection );
    glMatrixMode( GL_MODELVIEW );
}

// Return to projected coordinates for the UI and screen-space effects.
static void restore_screen( void )
{
    glLoadIdentity( );
    glMatrixMode( GL_PROJECTION );
    glLoadIdentity( );
    glMatrixMode( GL_MODELVIEW );
}

// Submit all triangles of an animated model with one draw call.
static void draw_bodies( void )
{
    if ( !batch_count )
    {
        return;
    }
    static const int corners[] = { 0, 1, 2, 0, 2, 3 };
    perspective( 0.97f );
    glColor4f( 1, 1, 1, 1 );
    glEnable( GL_TEXTURE_2D );
    glEnableClientState( GL_VERTEX_ARRAY );
    glEnableClientState( GL_TEXTURE_COORD_ARRAY );
    int panels = 0;
    for ( int i = 0; i < batch_count; ++i )
    {
        const struct CarBatch *batch = &batches[i];
        const struct LocalMesh *mesh = &meshes[batch->slot];
        bind_skin( batch->model );
        glLoadMatrixf( batch->view );
        int id = batch->slot;
        int rebuild = !uv_ready[i] || cached[i].model != id;
        glVertexPointer( 3, GL_FLOAT, 0, positions[i] );
        glTexCoordPointer( 2, GL_FLOAT, 0, coords[i] );
        int n = 0;
        for ( int panel = 0; panel < batch->count; ++panel )
        {
            int j = batch->index[panel];
            int moved = rebuild || panel >= cached[i].count || cached[i].index[panel] != j;
            cached[i].index[panel] = j;
            int t = batch->material[j];
            int flip = batch->flip[j];
            if ( !moved && cached[i].material[j] == t && cached[i].flip[j] == flip )
            {
                n += 6;
                continue;
            }
            cached[i].material[j] = t;
            cached[i].flip[j] = flip;
            for ( int k = 0; k < 6; ++k )
            {
                int v = corners[k];
                if ( moved )
                {
                    memcpy( positions[i][n], mesh->face[j].xyz[v], sizeof( positions[i][n] ) );
                }
                if ( t < 0 )
                {
                    coords[i][n][0] = (-1-t+0.5f) / 512.f;
                    coords[i][n][1] = 480.5f / 512.f;
                }
                else
                {
                    int u = (v == 0 || v == 3) ^ (flip&1);
                    int w = (v >= 2) ^ ((flip>>1)&1);
                    coords[i][n][0] = ((t%8)*64+0.5f+63*u) / 512.f;
                    coords[i][n][1] = ((t/8)*64+0.5f+63*w) / 512.f;
                }
                ++n;
            }
        }
        cached[i].count = batch->count;
        uv_ready[i] = 1;
        cached[i].model = id;
        panels += batch->count;
        glDrawArrays( GL_TRIANGLES, 0, n );
    }
    glDisableClientState( GL_TEXTURE_COORD_ARRAY );
    glDisableClientState( GL_VERTEX_ARRAY );
    restore_screen( );
#ifdef DIRECT_QA
    static int printed;
    if ( !printed )
    {
        printf( "Flat panels=%d car_draws=%d\n", panels, batch_count );
        fflush( stdout );
        printed = 1;
    }
#endif
}
