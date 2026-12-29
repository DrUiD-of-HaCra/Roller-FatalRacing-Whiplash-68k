// Lookup the contributions of one source pixel to four consecutive bitplanes.
static ULONG spread[2][4][256];
static ULONG solid[256][8];
static ULONG previous_scene[100][40];
static int valid_scene;
static struct Window *scan_window;
static unsigned long blocks, equal_blocks, flat_blocks, fast_frames, rejected_frames;

// Fold the sprite palette permutation and horizontal doubling into the same table.
static void init_double( const Uint8 *pens )
{
    valid_scene = 0;
    for ( int i = 0; i < 256; ++i )
    {
        int pen = pens ? pens[i] : i;
        for ( int p = 0; p < 8; ++p )
        {
            solid[i][p] = (pen & (1<<p)) ? ~0UL : 0;
        }
        for ( int half = 0; half < 2; ++half )
        {
            ULONG n = (pen>>(4*half)) & 15;
            ULONG mask = ((n&1)<<24) | ((n&2)<<15) | ((n&4)<<6) | (n>>3);
            for ( int j = 0; j < 4; ++j )
            {
                spread[half][j][i] = (mask*3) << (6-2*j);
            }
        }
    }
}

// Convert 16 samples into eight 32-bit plane words, four planes per pass.
static __attribute__((noinline)) void write_pairs( const Uint8 *src, PLANEPTR *planes, int offset )
{
    const ULONG *table = &spread[0][0][0];
    __asm__ volatile(
        "moveq #0,%%d4\n\t"
        "moveq #1,%%d6\n\t"
        "1:\n\t"
        "lea 1024(%[table]),%%a2\n\t"
        "lea 2048(%[table]),%%a3\n\t"
        "lea 3072(%[table]),%%a4\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "move.l (%[table],%%d4.l*4),%%d0\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a2,%%d4.l*4),%%d0\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a3,%%d4.l*4),%%d0\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a4,%%d4.l*4),%%d0\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "move.l (%[table],%%d4.l*4),%%d1\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a2,%%d4.l*4),%%d1\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a3,%%d4.l*4),%%d1\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a4,%%d4.l*4),%%d1\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "move.l (%[table],%%d4.l*4),%%d2\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a2,%%d4.l*4),%%d2\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a3,%%d4.l*4),%%d2\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a4,%%d4.l*4),%%d2\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "move.l (%[table],%%d4.l*4),%%d3\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a2,%%d4.l*4),%%d3\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a3,%%d4.l*4),%%d3\n\t"
        "move.b (%[src])+,%%d4\n\t"
        "or.l (%%a4,%%d4.l*4),%%d3\n\t"
        "swap %%d2\n\t"
        "move.w %%d0,%%d5\n\t"
        "move.w %%d2,%%d0\n\t"
        "move.w %%d5,%%d2\n\t"
        "swap %%d2\n\t"
        "swap %%d3\n\t"
        "move.w %%d1,%%d5\n\t"
        "move.w %%d3,%%d1\n\t"
        "move.w %%d5,%%d3\n\t"
        "swap %%d3\n\t"
        "move.l %%d1,%%d5\n\t"
        "lsr.l #8,%%d5\n\t"
        "eor.l %%d0,%%d5\n\t"
        "and.l #0x00ff00ff,%%d5\n\t"
        "eor.l %%d5,%%d0\n\t"
        "lsl.l #8,%%d5\n\t"
        "eor.l %%d5,%%d1\n\t"
        "move.l (%[planes])+,%%a2\n\t"
        "move.l %%d0,(%%a2,%[offset].l)\n\t"
        "move.l (%[planes])+,%%a3\n\t"
        "move.l %%d1,(%%a3,%[offset].l)\n\t"
        "move.l %%d3,%%d5\n\t"
        "lsr.l #8,%%d5\n\t"
        "eor.l %%d2,%%d5\n\t"
        "and.l #0x00ff00ff,%%d5\n\t"
        "eor.l %%d5,%%d2\n\t"
        "lsl.l #8,%%d5\n\t"
        "eor.l %%d5,%%d3\n\t"
        "move.l (%[planes])+,%%a2\n\t"
        "move.l %%d2,(%%a2,%[offset].l)\n\t"
        "move.l (%[planes])+,%%a3\n\t"
        "move.l %%d3,(%%a3,%[offset].l)\n\t"
        "lea 4096(%[table]),%[table]\n\t"
        "lea -16(%[src]),%[src]\n\t"
        "dbra %%d6,1b\n\t"
        : [src] "+&a"(src), [table] "+&a"(table), [planes] "+&a"(planes)
        : [offset] "d"(offset)
        : "a2", "a3", "a4", "d0", "d1", "d2", "d3", "d4", "d5", "d6", "cc", "memory"
    );
}

// Convert only pure scene rows. Native overlays still go through the SDL converter.
static void convert_scene( struct BitMap *bm, const Uint8 *frame, const Uint8 *rows, int stride, int delta )
{
    int same = 0;
    int flat = 0;
    int total = 0;
    for ( int y = 0; y < 200; y += stride )
    {
        if ( rows[y+stride] != rows[y] + 1 )
        {
            continue;
        }
        total += 10;
        int offset = rows[y] * 40;
        const Uint8 *src = frame + (50+y/2) * 320 + 80;
        ULONG *old = previous_scene[y/stride];
        for ( int x = 0; x < 160; x += 16, offset += 4, old += 4, src += 16 )
        {
            const ULONG *pixels = (const ULONG *)src;
            if ( delta )
            {
                if ( valid_scene && old[0] == pixels[0] && old[1] == pixels[1] &&
                     old[2] == pixels[2] && old[3] == pixels[3] )
                {
                    ++same;
                    continue;
                }
                memcpy( old, pixels, 16 );
            }
            if ( pixels[0] == pixels[1] && pixels[0] == pixels[2] && pixels[0] == pixels[3] &&
                 pixels[0] == src[0] * 0x01010101UL )
            {
                ++flat;
                const ULONG *fill = solid[src[0]];
                for ( int p = 0; p < 8; ++p )
                {
                    *(ULONG *)( bm->Planes[p] + offset ) = fill[p];
                }
            }
            else
            {
                write_pairs( src, bm->Planes, offset );
            }
        }
    }
    valid_scene = delta;
    ++fast_frames;
    blocks += total;
    equal_blocks += same;
    flat_blocks += flat;
}

// Hold the same layer lock and require the same unobscured bitmap as SDL's AGA path.
int present_double( const Uint8 *frame, const Uint8 *rows, int stride, int delta )
{
    struct RastPort *rp = scan_window->RPort;
    struct Layer *layer = rp->Layer;
    if ( !layer )
    {
        valid_scene = 0;
        ++rejected_frames;
        return 0;
    }
    LockLayerRom( layer );
    struct ClipRect *clip = layer->ClipRect;
    struct BitMap *bm = rp->BitMap;
    int visible = bm && bm == scan_window->WScreen->RastPort.BitMap && bm->Rows >= 200 &&
                  bm->Depth == 8 && bm->BytesPerRow == 40 && clip && !clip->Next &&
                  !clip->obscured && !clip->bounds.MinX && !clip->bounds.MinY &&
                  clip->bounds.MaxX == 319 && clip->bounds.MaxY == 199;
    for ( int p = 0; visible && p < 8; ++p )
    {
        visible = bm->Planes[p] && bm->Planes[p] != (PLANEPTR)-1;
    }
    if ( visible )
    {
        WaitBlit( );
        convert_scene( bm, frame, rows, stride, delta );
    }
    else
    {
        valid_scene = 0;
        ++rejected_frames;
    }
    UnlockLayerRom( layer );
    return visible;
}

// Forget stale scene blocks when the SDL path owns a complete frame.
void invalidate_double( void )
{
    valid_scene = 0;
}

// Start block counters after warmup without invalidating the displayed bitmap.
void reset_double_stats( void )
{
    blocks = equal_blocks = flat_blocks = fast_frames = rejected_frames = 0;
}

// Report the exact coverage of the direct conversion path.
void print_double_stats( void )
{
    printf( "Double frames=%lu blocks=%lu equal=%lu flat=%lu fallback=%lu\n",
            fast_frames, blocks, equal_blocks, flat_blocks, rejected_frames );
}
