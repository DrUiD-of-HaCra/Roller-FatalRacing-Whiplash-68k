#include <graphics/sprite.h>
#include <graphics/videocontrol.h>
#include <graphics/gfxbase.h>

static struct ExtSprite *units[6];
static int owned, changed_res;
static ULONG previous_res;
static const SDL_Rect groups[] = {
    { 4, 134, 64, 60 }, { 256, 167, 64, 30 }, { 256, 12, 64, 21 }
};
static Uint8 previous_ink[111][64];
static ULONG ink[256];

// Change just the sprite resolution of the private AGA viewport.
static int sprite_resolution( struct ViewPort *vp, ULONG value )
{
    struct TagItem settings[] = { { VTAG_SPRITERESN_SET, value }, { TAG_DONE, 0 } };
    return VideoControl( vp->ColorMap, settings ) == 0;
}

// Relinquish acquired channels before freeing any associated Chip memory.
static void release_panel( struct ViewPort *vp )
{
    int wait = owned;
    while ( owned )
    {
        --owned;
        FreeSprite( units[owned]->es_SimpleSprite.num );
    }
    if ( wait )
    {
        WaitTOF( );
    }
    for ( int i = 0; i < 6; ++i )
    {
        if ( units[i] )
        {
            FreeSpriteData( units[i] );
            units[i] = NULL;
        }
    }
    if ( changed_res )
    {
        sprite_resolution( vp, previous_res );
        changed_res = 0;
    }
}

// Ask graphics.library for each half of a 64-pixel, four-plane sprite.
static int allocate_panel( struct ViewPort *vp, const Uint8 *pens )
{
    struct ColorMap *cm = vp->ColorMap;
    if ( GfxBase->LibNode.lib_Version < 40 || !cm )
    {
        return 0;
    }
    printf( "HUD gfx=%d res=%d base=%d/%d reserved=%x width=%d pri=%d\n",
            GfxBase->LibNode.lib_Version, cm->SpriteResolution, cm->SpriteBase_Even,
            cm->SpriteBase_Odd, GfxBase->SpriteReserved, GfxBase->SpriteWidth, vp->SpritePriorities );
    fflush( stdout );
    if ( cm->SpriteBase_Even != 16 || cm->SpriteBase_Odd != 16 )
    {
        return 0;
    }
    previous_res = (ULONG)(LONG)(BYTE)cm->SpriteResolution;
    if ( !sprite_resolution( vp, SPRITERESN_140NS ) )
    {
        return 0;
    }
    changed_res = 1;
    struct BitMap *empty = AllocBitMap( 64, 60, 4, BMF_CLEAR, NULL );
    if ( !empty )
    {
        release_panel( vp );
        return 0;
    }
    for ( int i = 0; i < 6; ++i )
    {
        struct TagItem config[] = {
            { SPRITEA_Width, 64 }, { SPRITEA_OutputHeight, groups[i/2].h },
            { SPRITEA_Attached, i & 1 }, { TAG_DONE, 0 }
        };
        struct TagItem number[] = { { GSTAG_SPRITE_NUM, i + 2 }, { TAG_DONE, 0 } };
        units[i] = AllocSpriteDataA( empty, config );
        if ( !units[i] || GetExtSpriteA( units[i], number ) < 0 )
        {
            break;
        }
        ++owned;
        if ( units[i]->es_wordwidth != 4 || units[i]->es_SimpleSprite.num != i + 2 )
        {
            FreeBitMap( empty );
            release_panel( vp );
            return 0;
        }
    }
    FreeBitMap( empty );
    if ( owned != 6 || GfxBase->SpriteWidth != 4 )
    {
        printf( "HUD allocated=%d width=%d\n", owned, GfxBase->SpriteWidth );
        release_panel( vp );
        return 0;
    }
    memset( previous_ink, 1, sizeof( previous_ink ) );
    memset( ink, 0, sizeof( ink ) );
    for ( int i = 1; i < 16; ++i )
    {
        ink[pens[16+i]] = ((i&1)<<24) | ((i&2)<<15) | ((i&4)<<6) | (i>>3);
    }
    return 1;
}

// Set the positions in low resolution screen coordinates after rebuilding the display.
static void position_panel( struct ViewPort *vp )
{
    for ( int i = 0; i < owned; ++i )
    {
        MoveSprite( vp, &units[i]->es_SimpleSprite, groups[i/2].x, groups[i/2].y );
    }
}

// Convert only changed rows into the two DMA streams of each attached pair.
void upload_panel( const Uint8 *pixels, int changed )
{
    int row = 0;
    for ( int i = 0; i < 3; ++i )
    {
        const SDL_Rect *area = groups + i;
        if ( !(changed & (1<<i)) )
        {
            row += area->h;
            continue;
        }
        Uint8 *even = (Uint8 *)units[2*i]->es_SimpleSprite.posctldata + 16;
        Uint8 *odd = (Uint8 *)units[2*i+1]->es_SimpleSprite.posctldata + 16;
        const Uint8 *line = pixels + area->y * 320 + area->x;
        for ( int y = 0; y < area->h; ++y, ++row, line += 320, even += 16, odd += 16 )
        {
            if ( !memcmp( line, previous_ink[row], 64 ) )
            {
                continue;
            }
            memcpy( previous_ink[row], line, 64 );
            for ( int j = i ? 3 : 0; j < 8; ++j )
            {
                const Uint8 *src = line + 8 * j;
                ULONG value = ink[src[0]];
                for ( int k = 1; k < 8; ++k )
                {
                    value = value * 2 + ink[src[k]];
                }
                even[j] = value >> 24;
                even[j+8] = value >> 16;
                odd[j] = value >> 8;
                odd[j+8] = value;
            }
        }
    }
}
