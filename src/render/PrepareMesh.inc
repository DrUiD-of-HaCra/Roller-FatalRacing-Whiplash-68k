#include "Mesh.h"

struct LocalMesh meshes[32];
struct CarBatch batches[16];
int batch_count;
float lens, camera[16];
unsigned char *body_tiles[8][54];
static int in_batch[16];
static float shadow_points[16][4][3];

// Compute the oriented plane of each triangle, including warped quads.
static void face_plane( float *plane, const float *a, const float *b, const float *c )
{
    plane[3] = 0;
    for ( int i = 0; i < 3; ++i )
    {
        int j = (i+1)%3;
        int k = (i+2)%3;
        plane[i] = (b[j]-a[j]) * (c[k]-a[k]) - (b[k]-a[k]) * (c[j]-a[j]);
        plane[3] += plane[i] * a[i];
    }
}

// Evaluate signed projected area up to a common positive scale.
static float facing( const float *plane, const float *offset )
{
    return plane[3] + plane[0] * offset[0] + plane[1] * offset[1] + plane[2] * offset[2];
}

// Cache model vertices in their original local coordinates.
static int cache_mesh( struct LocalMesh *mesh, const tCarDesign *model )
{
    if ( model->byNumPols > 50 )
    {
        return 0;
    }
    for ( int i = 0; i < model->byNumPols; ++i )
    {
        const tPolygon *polygon = &model->pPols[i];
        if ( polygon->uiTex & SURFACE_FLAG_SKIP_RENDER )
        {
            continue;
        }
        struct LocalFace *face = &mesh->face[mesh->count++];
        face->surface = polygon->uiTex;
        for ( int k = 0; k < 4; ++k )
        {
            tVec3 v = model->pCoords[polygon->verts[k]];
            face->xyz[k][0] = v.fX;
            face->xyz[k][1] = v.fY;
            face->xyz[k][2] = v.fZ;
        }
        for ( int k = 0; k < 2; ++k )
        {
            face_plane( face->plane[k], face->xyz[0], face->xyz[k+1], face->xyz[k+2] );
        }
    }
    return mesh->count;
}

// Factor camera and model orientation once per car, keeping coordinates local.
static int queue_body( int driver, const struct IntroCar *pose, const float *center, int id, const tCarDesign *model )
{
    if ( (unsigned)id >= 8 || batch_count >= 16 )
    {
        return 0;
    }
    static const tCarDesign *source[32];
    int slot = id;
    while ( slot < 32 && source[slot] && source[slot] != model )
    {
        slot += 8;
    }
    if ( slot >= 32 )
    {
        return 0;
    }
    source[slot] = model;
    struct LocalMesh *mesh = &meshes[slot];
    if ( !mesh->count && !cache_mesh( mesh, model ) )
    {
        return 0;
    }
    struct CarBatch *batch = &batches[batch_count++];
    batch->model = id;
    for ( int tile = 0; tile < 54; ++tile )
    {
        body_tiles[id][tile] = mapsel[257*(1+id)+tile];
    }
    for ( int r = 0; r < 3; ++r )
    {
        for ( int c = 0; c < 4; ++c )
        {
            float value = 0;
            for ( int k = 0; k < 3; ++k )
            {
                value += axes[r][k] * (c == 3 ? center[k]-eye[k] : pose->basis[c][k]);
            }
            batch->view[4*c+r] = value;
        }
    }
    batch->view[15] = 1;
    batch->slot = slot;
    batch->count = 0;
    const float *m = batch->view;
    float offset[3];
    for ( int i = 0; i < 3; ++i )
    {
        offset[i] = m[4*i] * m[12] + m[4*i+1] * m[13] + m[4*i+2] * m[14];
    }
    float sign = m[0] * (m[5]*m[10]-m[6]*m[9]) + m[1] * (m[6]*m[8]-m[4]*m[10]) + m[2] * (m[4]*m[9]-m[5]*m[8]);

    for ( int j = 0; j < mesh->count; ++j )
    {
        unsigned surface = car_surface( model, driver, mesh->face[j].surface );
        const struct LocalFace *face = &mesh->face[j];
        if ( !(surface & (SURFACE_FLAG_FLIP_BACKFACE|SURFACE_FLAG_BACK)) &&
             sign * facing( face->plane[0], offset ) < 0 &&
             sign * facing( face->plane[1], offset ) <= 0 )
        {
            continue;
        }
        batch->index[batch->count++] = j;
        int tile = surface & 255;
        batch->material[j] = -1 - tile;
        batch->flip[j] = !!(surface&SURFACE_FLAG_FLIP_HORIZ) + 2 * !!(surface&SURFACE_FLAG_FLIP_VERT);
        if ( (detail&2) && (surface&256) && tile < 54 )
        {
            batch->material[j] = tile;
        }
    }
    in_batch[driver] = 1;
    return mesh->count;
}

// Share the camera transform across the track, walls and scenery.
static void prepare_camera( void )
{
    lens = zoom;
    for ( int r = 0; r < 3; ++r )
    {
        camera[12+r] = 0;
        for ( int c = 0; c < 3; ++c )
        {
            camera[4*c+r] = axes[r][c];
            camera[12+r] -= axes[r][c] * eye[c];
        }
    }
    camera[15] = 1;
}
