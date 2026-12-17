#include "polytex.h"
#include "graphics.h"
#include "3d.h"
#include "drawtrk3.h"
#include "roller.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>

typedef uint32 _DWORD;

fixed16_16 startsx[4] = { 0x3FF000, 0x0, 0x0, 0x3FF000 }; //000A7474 0x3FF000 = 64.0 in 16.16 fixed point
fixed16_16 startsy[4] = { 0x0, 0x0, 0x3FF000, 0x3FF000 }; //000A7484 0x3FF000 = 64.0 in 16.16 fixed point
//fixed16_16 nTexU = 0;     //000A7498
//fixed16_16 nTexV = 0;     //000A749C
//fixed16_16 nTexDuDx = 0;  //000A74A0
//fixed16_16 nTexDvDx = 0;  //000A74A4
int texture_back[4608]; //0019A420
uint8 *scrptr;          //0019EC20
uint8 *scrptr1;         //0019EC24
uint8 *mapsel[4884];    //0019EC28 changed to uint8* by ROLLER, original code these are 16-bit DOS selectors, [19][257]

// Clear texture selectors and per-bank tile counts.
void remove_mapsels( )
{
    // Clear all mapsel arrays
    memset( mapsel, 0, sizeof( mapsel ) );
    // Clear texture counts
    memset( num_textures, 0, sizeof( num_textures ) );
}

static const uint8_t *solid_tiles[1024];

// Record entirely opaque tiles for the branch-free texture loop.
void setmapsel( uint8_t *pBase, int iIndex, int iMode, int iCount )
{
    // Calculate base offset in mapsel array for this texture index
    // Original used 257 * iIndex, but since we changed from int16 to uint8*,
    // and POLYTEX uses 514 * iTexIdx, we need to adjust
    int iBaseMapselIndex = 257 * iIndex;

    // Set up pointers for each texture
    for ( int i = 0; i < iCount; i++ )
    {
        uint8_t *pTexturePointer;

        if ( iMode == 1 )
        {
            // Mode 1: 8-segment grouping (32x32 textures)
            // Original: iCoarseOffset = (i >> 3 << 13) + iBaseAdjusted;
            //          iFineOffset = 32 * (i & 7);
            int iCoarseOffset = ( i >> 3 ) << 13; // (i / 8) * 8192
            int iFineOffset = 32 * ( i & 7 );     // 32 * (i % 8)
            pTexturePointer = pBase + iCoarseOffset + iFineOffset;
        }
        else
        {
            // Mode 0: 4-segment grouping (64x64 textures) - interleaved layout
            // Original: iCoarseOffset = (i & 3) << 6;
            //          iFineOffset = iBaseAdjusted + (i >> 2 << 14);
            int iCoarseOffset = ( i & 3 ) << 6; // (i % 4) * 64
            int iFineOffset = ( i >> 2 ) << 14; // (i / 4) * 16384
            pTexturePointer = pBase + iFineOffset + iCoarseOffset;
        }

        // Store pointer in mapsel array
        mapsel[iBaseMapselIndex + i] = pTexturePointer;
        if ( !iMode )
        {
            unsigned key = ( ( ( uintptr_t )pTexturePointer >> 6 ) ^ ( ( uintptr_t )pTexturePointer >> 14 ) ) & 1023;
            int y = 0;
            while ( y < 64 && !memchr( pTexturePointer + y * 256, 0, 64 ) )
            {
                ++y;
            }
            if ( y == 64 )
            {
                solid_tiles[key] = pTexturePointer;
            }
            else if ( solid_tiles[key] == pTexturePointer )
            {
                solid_tiles[key] = NULL;
            }
        }
    }
}

// Split a twisted textured quad into drawable triangles.
void twpolym( tPoint *vertices, uint8 *pTex )
{
    int16 nEdge01X; // bx
    int16 nEdge01Y; // si
    int16 nEdge02Y; // di
    int iOgStartsY2_1;
    double dIntersectionX1_1;
    double dIntersectionY1_1;
    tPoint *pCurrVert;
    double dIntersectionX1;
    double dIntersectionY1;
    int iCrossProduct2_1; // ebp
    double dIntersectionY1_3;
    tPoint *pNextVert;
    double dIntersectionY1_2;
    int iSwappedStartsX;
    int iSwappedStartsY; // ebp
    int iSwappedStartsX_1;
    tPoint pSavedVert;
    tPoint pVert1Copy;
    tPoint pIntersectionVert_1;
    tPoint pIntersectionVert;
    int iDeltaTexY23;
    int iDeltaTexX23;
    float fCrossProduct2;
    float fCrossProduct1;
    int iOgStartsX1_1;
    int iOgStartsY1_1;
    int iOgStartsX0_1;
    int iOgStartsX1;
    int iOgStartsY0_1;
    int iOgStartsY1;
    int iOgStartsY0;
    int iOgStartsX0;
    int iCrossProduct2;
    int iCrossProduct1;
    int iOgStartsY2;
    int iOgStartsX2;
    int iOgStartsY2_2;
    int iOgStartsX2_1;
    float fIntersection;
    float fIntersection_1;
    int16 nEdge23X;
    int16 nEdge23Y;
    int16 nEdge02X;
    int16 nDiagonal13X;
    int16 nDiagonal03Y;
    int16 nDiagonal13Y;
    int16 nDiagonal03X;

    // Calcualte edge vectors for intersection testing
    nEdge01X = GET_LOWORD( vertices[1].x ) - GET_LOWORD( vertices->x );
    nEdge02X = GET_LOWORD( vertices[2].x ) - GET_LOWORD( vertices->x );
    nEdge23X = GET_LOWORD( vertices[3].x ) - GET_LOWORD( vertices[2].x );
    nDiagonal03X = nEdge02X + nEdge23X;
    nDiagonal13X = nEdge01X - nEdge02X;

    nEdge01Y = GET_LOWORD( vertices[1].y ) - GET_LOWORD( vertices->y );
    nEdge02Y = GET_LOWORD( vertices[2].y ) - GET_LOWORD( vertices->y );
    iCrossProduct1 = 0;
    nEdge23Y = GET_LOWORD( vertices[3].y ) - GET_LOWORD( vertices[2].y );
    iCrossProduct2 = 0;
    nDiagonal03Y = nEdge02Y + nEdge23Y;
    nDiagonal13Y = nEdge01Y - nEdge02Y;

    // Test for intersection between edgse 0-1 and 2-3
    fCrossProduct1 = ( float )( nEdge23Y * nEdge01X - nEdge01Y * nEdge23X );

    if ( fabs( fCrossProduct1 ) != 0.0 // non-parallel edges
         && ( iCrossProduct1 = nEdge02X * nEdge01Y - nEdge02Y * nEdge01X,
              fIntersection = ( float )( ( double )iCrossProduct1 / ( double )fCrossProduct1 ),
              fIntersection > 0.0 ) &&
         fIntersection < 1.0 ) // valid intersection exists
    {
        // Save original texcoords
        iOgStartsX0 = startsx[0];
        iOgStartsY0 = startsy[0];
        iOgStartsX1 = startsx[1];
        iOgStartsY1 = startsy[1];
        iOgStartsX2 = startsx[2];
        iOgStartsY2 = startsy[2];
        iOgStartsY2_1 = startsy[2];

        pVert1Copy = *vertices;
        iDeltaTexY23 = startsy[3] - startsy[2];
        iDeltaTexX23 = startsx[3] - startsx[2];

        // Intersection from one side
        if ( iCrossProduct1 <= 0 )
        {
            // Reorder verts: start from vert 2
            *vertices = vertices[2];

            // Calcualte intersection point on edge 2-3
            dIntersectionX1 = ( double )nEdge23X * fIntersection + ( double )vertices[2].x;
            //_CHP();
            vertices[2].x = ( int )dIntersectionX1;
            dIntersectionY1 = ( double )nEdge23Y * fIntersection + ( double )vertices[2].y;
            //_CHP();
            vertices[2].y = ( int )dIntersectionY1;

            // Interpolate tex coords at intersection
            //_CHP();
            startsx[2] = ( int )( ( double )iDeltaTexX23 * fIntersection + ( double )iOgStartsX2 );
            startsy[0] = iOgStartsY2_1;
            startsx[1] = iOgStartsX1;
            //_CHP();
            startsx[0] = iOgStartsX2;
            startsy[1] = iOgStartsY1;
            startsy[2] = ( int )( fIntersection * ( double )iDeltaTexY23 + ( double )iOgStartsY2 );

            // Render first tri
            polym( vertices, 3, pTex );

            startsx[1] = startsx[3];
            *vertices = vertices[3];
            startsx[0] = iOgStartsX0;
            startsy[1] = startsy[3];
            pCurrVert = vertices + 1;
            startsy[0] = iOgStartsY0;
        }
        else // intersection from other side
        {
            // Reorder verts: start from vert 1
            *vertices = vertices[1];
            vertices[1] = vertices[2];

            // Calculate intersection point
            dIntersectionX1_1 = ( double )nEdge23X * fIntersection + ( double )vertices[2].x;
            //_CHP();
            vertices[2].x = ( int )dIntersectionX1_1;
            dIntersectionY1_1 = ( double )nEdge23Y * fIntersection + ( double )vertices[2].y;

            // Interpolate tex coords
            //_CHP();
            vertices[2].y = ( int )dIntersectionY1_1;
            //_CHP();
            startsx[2] = ( int )( ( double )iDeltaTexX23 * fIntersection + ( double )iOgStartsX2 );
            startsy[1] = iOgStartsY2_1;
            startsx[0] = iOgStartsX1;
            //_CHP();
            startsx[1] = iOgStartsX2;
            startsy[0] = iOgStartsY1;
            startsy[2] = ( int )( fIntersection * ( double )iDeltaTexY23 + ( double )iOgStartsY2 );

            // Render first tri
            polym( vertices, 3, pTex );

            startsx[0] = startsx[3];
            *vertices = vertices[3];
            startsx[1] = iOgStartsX0;
            startsy[0] = startsy[3];
            pCurrVert = vertices + 1;
            startsy[1] = iOgStartsY0;
        }

        // Render second tri
        *pCurrVert = pVert1Copy;
        polym( vertices, 3, pTex );

        // Restore texcoords
        startsx[0] = iOgStartsX0;
        startsy[0] = iOgStartsY0;
        startsx[1] = iOgStartsX1;
        startsy[1] = iOgStartsY1;
        startsx[2] = iOgStartsX2;
        startsy[2] = iOgStartsY2;
    }
    else
    {
        // Test for intersection between edges 1-3 and 0-2
        fCrossProduct2 = ( float )( nDiagonal13Y * nDiagonal03X - nDiagonal03Y * nDiagonal13X );
        if ( fabs( fCrossProduct2 ) != 0.0 // non-parallel
             &&
             ( iCrossProduct2_1 = nEdge02X * nDiagonal03Y - nDiagonal03X * nEdge02Y, iCrossProduct2 = iCrossProduct2_1,
               fIntersection_1 = ( float )( ( double )iCrossProduct2_1 / ( double )fCrossProduct2 ),
               fIntersection_1 > 0.0 ) &&
             fIntersection_1 < 1.0 ) // valid intersection
        {
            // Save original tex coords
            iOgStartsX0_1 = startsx[0];
            iOgStartsY0_1 = startsy[0];
            iOgStartsX1_1 = startsx[1];
            iOgStartsY1_1 = startsy[1];
            iOgStartsX2_1 = startsx[2];
            iOgStartsY2_2 = startsy[2];

            // Intersection from one side
            if ( iCrossProduct2_1 <= 0 )
            {
                // Swap verts 0 and 1
                pIntersectionVert = *vertices;
                *vertices = vertices[1];
                vertices[1] = pIntersectionVert;

                // Calculate intersection point
                pIntersectionVert_1 = vertices[2];
                //_CHP();
                vertices[2].x = ( int )( ( double )nDiagonal13X * fIntersection_1 + ( double )pIntersectionVert_1.x );
                dIntersectionY1_2 = ( double )nDiagonal13Y * fIntersection_1 + ( double )vertices[2].y;
                //_CHP();

                // Setup tex coords
                startsx[1] = iOgStartsX0_1;
                startsx[0] = iOgStartsX1_1;
                vertices[2].y = ( int )dIntersectionY1_2;
                startsy[1] = iOgStartsY0_1;
                startsy[0] = iOgStartsY1_1;

                // Interpolate tex coords at intersection
                //_CHP();
                startsx[2] =
                    ( int )( ( double )( iOgStartsX0_1 - iOgStartsX2_1 ) * fIntersection_1 + ( double )iOgStartsX2_1 );
                //_CHP();
                startsy[2] =
                    ( int )( fIntersection_1 * ( double )( iOgStartsY0_1 - iOgStartsY2_2 ) + ( double )iOgStartsY2_2 );

                // Render first tri
                polym( vertices, 3, pTex );

                startsx[1] = startsx[3];
                vertices[1] = vertices[3];
                startsx[0] = iOgStartsX2_1;
                startsy[1] = startsy[3];
                pNextVert = vertices;
                startsy[0] = iOgStartsY2_2;
            }
            else // intersection from other side
            {
                pIntersectionVert_1 = vertices[2];
                //_CHP();
                vertices[2].x = ( int )( ( double )nDiagonal13X * fIntersection_1 + ( double )pIntersectionVert_1.x );
                dIntersectionY1_3 = ( double )nDiagonal13Y * fIntersection_1 + ( double )vertices[2].y;
                //_CHP();
                vertices[2].y = ( int )dIntersectionY1_3;

                // Interpolate tex coords
                //_CHP();
                startsx[2] =
                    ( int )( ( double )( iOgStartsX1_1 - iOgStartsX2_1 ) * fIntersection_1 + ( double )iOgStartsX2_1 );
                //_CHP();
                startsy[2] =
                    ( int )( fIntersection_1 * ( double )( iOgStartsY1_1 - iOgStartsY2_2 ) + ( double )iOgStartsY2_2 );

                // Render first tri
                polym( vertices, 3, pTex );

                startsx[0] = startsx[3];
                *vertices = vertices[3];
                startsx[1] = iOgStartsX2_1;
                startsy[0] = startsy[3];
                pNextVert = vertices + 1;
                startsy[1] = iOgStartsY2_2;
            }
            *pNextVert = pIntersectionVert_1;
            polym( vertices, 3, pTex );
            startsx[0] = iOgStartsX0_1;
            startsy[0] = iOgStartsY0_1;
            startsx[1] = iOgStartsX1_1;
            startsy[1] = iOgStartsY1_1;
            startsx[2] = iOgStartsX2_1;
            startsy[2] = iOgStartsY2_2;
        }
        else if ( iCrossProduct1 >= 0 && iCrossProduct2 <= 0 ) // convex quad
        {
            // Render as single quad
            polym( vertices, 4, pTex );
        }
        else // concave - need to swap diagonal
        {
            // Sawp verts 1 and 3 to change triangulation
            pSavedVert = vertices[1];
            iSwappedStartsX = startsx[3];
            vertices[1] = vertices[3];
            iSwappedStartsY = startsy[1];
            vertices[3] = pSavedVert;
            iSwappedStartsX_1 = startsx[1];
            startsx[1] = iSwappedStartsX;
            startsx[3] = iSwappedStartsX_1;
            startsy[1] = startsy[3];
            startsy[3] = iSwappedStartsY;

            // Render swapped quad
            polym( vertices, 4, pTex );

            // Restore og vert order
            startsx[3] = startsx[1];
            startsx[1] = iSwappedStartsX_1;
            startsy[3] = startsy[1];
            startsy[1] = iSwappedStartsY;
        }
    }
}

// Select the texture bank, orientation and polygon path.
void POLYTEX( uint8 *pTexture, uint8 *pScrBuf, tPolyParams *pPolyParams, int iTexIdx, int iGfxSize )
{
    uint32 uiSurfaceType;
    int iVert0X;
    int iVert0Y;
    int iDeltaX02;
    int iDeltaY02;
    int iTempX;
    int iTempY;
    int iTempX_1;
    int iTempY_1;
    int iTempStartsX0;
    int iTempStartsX1;
    int iTempStartsY0;
    int iTempStartsY1;
    int iTexRowOffset;
    int iTexColOffset;
    tPoint *vertices;
    //int iMapselOffset;
    int iTempStartsX2;
    int iTempStartsX3;
    int iTempStartsY2;
    int iTempStartsY3;
    int iDeltaY01;
    char iShouldFlipVert;
    char iShouldFlipHoriz;

    if ( !pTexture )
        return; //added by ROLLER

    // Check if tex idx is valid for given tex type
    uiSurfaceType = pPolyParams->iSurfaceType;
    if ( ( uint8 )pPolyParams->iSurfaceType >= NoOfTextures && ( uiSurfaceType & SURFACE_FLAG_SKIP_RENDER ) == 0 &&
             !iTexIdx ||
         ( uint8 )uiSurfaceType >= BldTextures && ( uiSurfaceType & SURFACE_FLAG_SKIP_RENDER ) == 0 && iTexIdx == 17 )
    {
        // Invalid texture, render as flat colored pol instead
        pPolyParams->iSurfaceType = ( uint8 )pPolyParams->iSurfaceType;
        POLYFLAT( pScrBuf, pPolyParams );
        uiSurfaceType = SURFACE_FLAG_SKIP_RENDER;
    }

    // Textured rendering
    if ( ( uiSurfaceType & SURFACE_FLAG_SKIP_RENDER ) == 0 )
    {
        scrptr = pScrBuf;
        scrptr1 = &pScrBuf[winw];
        if ( ( uiSurfaceType & SURFACE_FLAG_FLIP_HORIZ ) != 0 )
            iShouldFlipHoriz = -1;
        else
            iShouldFlipHoriz = 0;
        if ( ( uiSurfaceType & SURFACE_FLAG_FLIP_VERT ) != 0 )
            iShouldFlipVert = -1;
        else
            iShouldFlipVert = 0;

        // Handle backface culling and vertex reordering
        //SURFACE_FLAG_BACK added by ROLLER, TODO: why didn't the IDA decomp check for this
        //and how does it work?
        if ( ( uiSurfaceType & ( SURFACE_FLAG_FLIP_BACKFACE | SURFACE_FLAG_BACK ) ) != 0 )
        {
            // Get first vertex coords for cross product calculation
            iVert0X = pPolyParams->vertices[0].x;
            iVert0Y = pPolyParams->vertices[0].y;
            iDeltaY01 = iVert0Y - pPolyParams->vertices[1].y;

            // Find a non-degenerate edge for cross product
            if ( pPolyParams->vertices[1].x == pPolyParams->vertices[2].x &&
                 pPolyParams->vertices[1].y == pPolyParams->vertices[2].y )
            {
                // Vertex 1 and 2 are the same, use vertex 3
                iDeltaX02 = iVert0X - pPolyParams->vertices[3].x;
                iDeltaY02 = iVert0Y - pPolyParams->vertices[3].y;
            }
            else
            {
                // Use vertex 2
                iDeltaX02 = iVert0X - pPolyParams->vertices[2].x;
                iDeltaY02 = iVert0Y - pPolyParams->vertices[2].y;
            }

            // Cross product test for backface detection
            if ( ( pPolyParams->vertices[0].x - pPolyParams->vertices[1].x ) * iDeltaY02 > iDeltaY01 * iDeltaX02 )
            {
                // Backface detected, swap vertex pairs to flip winding order
                // Swap verts 0 and 1
                iTempX = pPolyParams->vertices[0].x;
                pPolyParams->vertices[0].x = pPolyParams->vertices[1].x;
                pPolyParams->vertices[1].x = iTempX;
                iTempY = pPolyParams->vertices[0].y;
                pPolyParams->vertices[0].y = pPolyParams->vertices[1].y;
                pPolyParams->vertices[1].y = iTempY;

                // Swap verts 2 and 3
                iTempX_1 = pPolyParams->vertices[2].x;
                pPolyParams->vertices[2].x = pPolyParams->vertices[3].x;
                pPolyParams->vertices[3].x = iTempX_1;
                iTempY_1 = pPolyParams->vertices[2].y;
                pPolyParams->vertices[2].y = pPolyParams->vertices[3].y;
                pPolyParams->vertices[3].y = iTempY_1;

                // Flip horiz tex coord flag
                iShouldFlipHoriz = iShouldFlipHoriz == 0;

                // Handle back texture substitution
                if ( ( uiSurfaceType & SURFACE_FLAG_BACK ) != 0 )
                {
                    uiSurfaceType = texture_back[256 * iTexIdx + ( uint8 )uiSurfaceType];
                    uiSurfaceType |= SURFACE_FLAG_FLIP_BACKFACE;
                }
            }
        }

        // Apply horiz tex coord flipping
        if ( iShouldFlipHoriz )
        {
            iTempStartsX0 = startsx[1];
            startsx[1] = startsx[0];
            startsx[0] = iTempStartsX0;
            iTempStartsX1 = startsx[3];
            startsx[3] = startsx[2];
            startsx[2] = iTempStartsX1;
        }

        // Apply vertical tex coord flipping
        if ( iShouldFlipVert )
        {
            iTempStartsY0 = startsy[2];
            startsy[2] = startsy[0];
            startsy[0] = iTempStartsY0;
            iTempStartsY1 = startsy[3];
            startsy[3] = startsy[1];
            startsy[1] = iTempStartsY1;
        }

        // increase pol count sta
        ++num_pols;

        // Choose rendering method
        if ( ( uiSurfaceType & SURFACE_FLAG_PARTIAL_TRANS ) != 0 )
        {
            if ( iGfxSize )
            {
                // 32x32 textures, 8 per row
                iTexRowOffset = ( int )( int8 )uiSurfaceType >> 3 << 13; // row * 8192
                iTexColOffset = 32 * ( uiSurfaceType & 7 );              // col * 32
            }
            else
            {
                // 64x64 textures, 4 per row
                iTexRowOffset = ( int )( uint8 )uiSurfaceType >> 2 << 14; // row * 16384
                iTexColOffset = ( uiSurfaceType & 3 ) << 6;               // col * 64
            }
            // Render transparent textured polygon
            polyt( pPolyParams->vertices, 4, &pTexture[iTexRowOffset + iTexColOffset] );
        }
        else
        {
            // Opaque rendering
            vertices = pPolyParams->vertices;
            // iMapselOffset = 514 * iTexIdx + 2 * (uint8)uiSurfaceType; //offset assumes array of int16s
            if ( ( uiSurfaceType & SURFACE_FLAG_CONCAVE ) != 0 )
                // Render concave pol (tri)
                twpolym( vertices, mapsel[257 * iTexIdx + ( uint8 )uiSurfaceType] );
            else
                // Render convex pol (quad)
                polym( vertices, 4, mapsel[257 * iTexIdx + ( uint8 )uiSurfaceType] );
        }

        // Restore original tex coords after rendering
        if ( iShouldFlipHoriz )
        {
            iTempStartsX2 = startsx[1];
            startsx[1] = startsx[0];
            startsx[0] = iTempStartsX2;
            iTempStartsX3 = startsx[3];
            startsx[3] = startsx[2];
            startsx[2] = iTempStartsX3;
        }
        if ( iShouldFlipVert )
        {
            iTempStartsY2 = startsy[2];
            startsy[2] = startsy[0];
            startsy[0] = iTempStartsY2;
            iTempStartsY3 = startsy[3];
            startsy[3] = startsy[1];
            startsy[1] = iTempStartsY3;
        }
    }
}

// Pass a textured polygon to the 68k span renderer.
void polym( tPoint *vertices, int iNumVerts, uint8 *pTex )
{
    polyt( vertices, iNumVerts, pTex );
}

#include "Span.inc"
