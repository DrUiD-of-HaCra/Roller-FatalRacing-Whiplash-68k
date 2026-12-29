#include <SDL/SDL.h>
#include <SDL/SDL_syswm.h>
#include <stdio.h>
#include <string.h>
#include <exec/memory.h>
#include <graphics/copper.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>

#include "SpriteHUD.inc"
#include "Double.inc"

static struct ViewPort *active;
static struct UCopList *lines;

// Release only the detached user instructions, leaving Intuition's lists intact.
static void free_lines( void )
{
    struct ViewPort owner = { 0 };
    owner.UCopIns = lines;
    FreeVPortCopLists( &owner );
    lines = NULL;
}

// Restore the ordinary screen before changing modes, opening a menu or exiting.
void stop_scan( void )
{
    if ( active )
    {
        release_panel( active );
        Forbid( );
        if ( active->UCopIns == lines )
        {
            active->UCopIns = NULL;
        }
        Permit( );
        RethinkDisplay( );
        WaitTOF( );
        free_lines( );
        active = NULL;
    }
}

// Read the actual stride correction used by graphics.library for AGA fetch alignment.
static int read_modulo( struct ViewPort *vp, int *modulo )
{
    int odd = 1, even = 1;
    for ( struct CopList *list = vp->DspIns; list; list = list->Next )
    {
        for ( int i = 0; i < list->Count; ++i )
        {
            struct CopIns *ins = list->CopIns + i;
            if ( ins->OpCode == COPPER_MOVE )
            {
                if ( ins->DESTADDR == 0x108 )
                {
                    odd = ins->DESTDATA;
                }
                if ( ins->DESTADDR == 0x10a )
                {
                    even = ins->DESTDATA;
                }
            }
        }
    }
    printf( "AGA modulo=%d,%d\n", odd, even );
    *modulo = odd;
    return odd == even && odd <= 0 && odd >= -16 && !(odd & 1);
}

// Repeat scene lines while advancing normally over native HUD rows.
int start_scan( SDL_Surface *s, int repeat, const unsigned char *rows, const Uint8 *pens )
{
    if ( active )
    {
        return 1;
    }
    SDL_SysWMinfo info = { 0 };
    SDL_VERSION( &info.version );
    char driver[32];
    if ( !SDL_VideoDriverName( driver, sizeof( driver ) ) || strcmp( driver, "AGA" ) ||
         !(s->flags & SDL_FULLSCREEN) || (s->flags & SDL_DOUBLEBUF) ||
         s->w != 320 || s->h != 200 || s->format->BitsPerPixel != 8 ||
         SDL_GetWMInfo( &info ) != 1 || !info.data )
    {
        return 0;
    }
    struct Window *window = (struct Window *)info.data;
    struct Screen *display = window->WScreen;
    struct ViewPort *vp = &display->ViewPort;
    struct BitMap *bm = display->RastPort.BitMap;
    if ( window->LeftEdge || window->TopEdge || display->Width != 320 ||
         display->Height != 200 || bm->Depth != 8 || bm->BytesPerRow != 40 ||
         (vp->Modes & LACE) || vp->UCopIns )
    {
        return 0;
    }
    int modulo;
    if ( !read_modulo( vp, &modulo ) )
    {
        return 0;
    }
    lines = AllocMem( sizeof( *lines ), MEMF_PUBLIC | MEMF_CLEAR );
    if ( !lines )
    {
        return 0;
    }
    if ( !CINIT( lines, 604 ) )
    {
        FreeMem( lines, sizeof( *lines ) );
        lines = NULL;
        return 0;
    }
    struct Custom *chip = (struct Custom *)0xdff000;
    for ( int y = 0; y < 200; ++y )
    {
        int step = rows[y] == rows[y+1] ? modulo - bm->BytesPerRow : modulo;
        CWAIT( lines, y, 0 );
        CMOVE( lines, chip->bpl1mod, step );
        CMOVE( lines, chip->bpl2mod, step );
    }
    CEND( lines );
    Forbid( );
    if ( !vp->UCopIns )
    {
        vp->UCopIns = lines;
        active = vp;
    }
    Permit( );
    if ( !active )
    {
        free_lines( );
        return 0;
    }
    if ( pens && !allocate_panel( vp, pens ) )
    {
        stop_scan( );
        return 0;
    }
    if ( RethinkDisplay( ) )
    {
        stop_scan( );
        return 0;
    }
    WaitTOF( );
    scan_window = window;
    init_double( pens );
    position_panel( vp );
    printf( "Copper=on input=320x%d display=320x200 packed=%d\n", 200 / repeat, rows[200] );
    fflush( stdout );
    return 1;
}
