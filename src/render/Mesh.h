#ifndef RACE_MESH_H
#define RACE_MESH_H

struct LocalFace
{
    float xyz[4][3];
    float plane[2][4];
    unsigned surface;
};

struct LocalMesh
{
    int count;
    struct LocalFace face[50];
};

struct CarBatch
{
    float view[16];
    int model;
    int slot;
    int index[50];
    int count;
    int material[50];
    int flip[50];
};

extern struct LocalMesh meshes[32];
extern struct CarBatch batches[16];
extern int batch_count;
extern float lens;

extern unsigned char *body_tiles[8][54];
extern float camera[16];
#endif
