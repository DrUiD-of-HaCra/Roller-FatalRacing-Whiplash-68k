// An extra tile per row keeps even wrapped 128x64 pairs contiguous.
struct MipChain
{
    uint8 *level[7];
};

static struct MipChain mip_tiles[4884];
static uint8 *mip_data[3];
static int active_map = -1;
static int active_group;
int mip_limit;
int mip_width[MIP_GROUPS] = { 128, 128, 128, 64 };

// Report missing banks once at the control surface instead of during sampling.
int mips_ready( void )
{
    return mip_data[0] && mip_data[1] && mip_data[2];
}

// Validate the entire packed bank before handing its pointers to the rasterizer.
void load_mips( int bank, const char *name, int count )
{
    int slot = bank == 17 ? 2 : bank;
    int capacity = bank == 1 ? 8 * 257 : 257;
    memset( mip_tiles + bank * 257, 0, capacity * sizeof( struct MipChain ) );
    free( mip_data[slot] );
    mip_data[slot] = NULL;
    if ( count < 1 || count > (bank == 1 ? 432 : 256) )
    {
        return;
    }
    char path[48];
    snprintf( path, sizeof( path ), "Mips/%s", name );
    FILE *input = fopen( path, "rb" );
    if ( !input )
    {
        return;
    }
    unsigned char header[6];
    if ( fread( header, 1, 6, input ) != 6 || memcmp( header, "MIP1", 4 ) ||
         header[4] * 256 + header[5] != count )
    {
        fclose( input );
        return;
    }
    int length = 0;
    int offsets[6];
    for ( int level = 0; level < 6; ++level )
    {
        int side = 32 >> level;
        int slots = 256 / side - 1;
        offsets[level] = length;
        length += ((count+slots-1)/slots) * side * 256;
    }
    size_t bytes = length + count;
    uint8 *data = malloc( bytes );
    if ( !data || fread( data, 1, bytes, input ) != bytes || fgetc( input ) != EOF )
    {
        free( data );
        fclose( input );
        return;
    }
    fclose( input );
    mip_data[slot] = data;
    for ( int i = 0; i < count; ++i )
    {
        int map = bank == 1 ? (1+i/54)*257 + i%54 : bank * 257 + i;
        struct MipChain *chain = &mip_tiles[map];
        unsigned coverage = solid_levels[map] & 1;
        for ( int level = 0; level < 6; ++level )
        {
            int side = 32 >> level;
            int slots = 256 / side - 1;
            chain->level[level] = data + offsets[level] + (i/slots)*256*side + (i%slots)*side;
            if ( opaque_tile( chain->level[level], side ) )
            {
                coverage |= 2u << level;
            }
        }
        if ( !bank && i + 1 < count )
        {
            chain->level[6] = data + length + i;
            if ( *chain->level[6] )
            {
                coverage |= 128;
            }
        }
        solid_levels[map] = coverage;
    }
}

// Choose the nearest level from texels per screen pixel, including clipped UVs.
static inline int mip_level( unsigned winding, int count, int wide )
{
    unsigned area = (int)( winding ) < 0 ? 0u - winding : winding;
    unsigned uv = wide ? 16384 : 8192;
    if ( count == 3 )
    {
        int u1 = (startsx[1]-startsx[0]) >> 8;
        int v1 = (startsy[1]-startsy[0]) >> 8;
        int u2 = (startsx[2]-startsx[0]) >> 8;
        int v2 = (startsy[2]-startsy[0]) >> 8;
        uv = (unsigned)( abs( u1*v2-u2*v1 ) ) >> 16;
    }
    int last = (wide || mip_limit < 7) ? mip_limit : 6;
    int width = mip_width[active_group];
    int level = 0;
    while ( level < last && (area <= (uv>>1) || ((wide ? 128 : 64)>>level) > width) )
    {
        ++level;
        uv >>= 2;
    }
    return level;
}

// Tag only world and model textures. Generated sprites retain their own UVs.
void mapped_face( tPolyParams *face, const float *z, uint8 *tile, int map, int group )
{
    active_group = group;
    active_map = map;
    depth_face( face, z, tile, 0 );
    active_map = -1;
}
