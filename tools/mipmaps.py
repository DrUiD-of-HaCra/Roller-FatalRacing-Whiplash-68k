"""Bake the 3D texture banks of a local ROLLER install for the 256-byte span pitch."""

from functools import lru_cache
from pathlib import Path
import argparse
import struct
from unpack import decode

# Accumulate exact coverage and RGB sums without quantizing intermediate levels.
def combine( a, b ):
    return (a[0]+b[0], a[1]+b[1], a[2]+b[2], a[3]+b[3])

# Choose a visible palette entry only after the entire source footprint is known.
def quantizer( palette ):
    if len( palette ) != 768:
        raise ValueError( "Invalid PALETTE.PAL" )
    colors = [(0, 0, 0, 0)] + [(*palette[i:i+3], 1) for i in range( 3, 768, 3 )]

    # Exclude index zero even when the average is close to black.
    @lru_cache( maxsize = 65536 )
    def nearest( r, g, b ):
        best, index = 1 << 30, 1
        for i in range( 1, 256 ):
            x, y, z, _ = colors[i]
            error = (r-x)**2 + (g-y)**2 + (b-z)**2
            if error < best:
                best, index = error, i
        return index

    # Use a binary alpha test on the original texels at every level.
    def pixel( sums, area ):
        r, g, b, count = sums
        if count * 2 < area:
            return 0
        half = count // 2
        return nearest( (r+half)//count, (g+half)//count, (b+half)//count )

    return colors, pixel

# Keep one extra column of tiles for a 128-wide pair crossing the row boundary.
def bake( tiles, colors, pixel ):
    count = len( tiles )
    if not 1 <= count <= 432 or any( len( tile ) != 4096 for tile in tiles ):
        raise ValueError( "Invalid 64x64 bank" )
    layers = []
    for side in (32, 16, 8, 4, 2, 1):
        slots = 256 // side - 1
        layers.append( bytearray( ((count+slots-1)//slots) * side * 256 ) )
    pairs = bytearray( count )
    previous = None
    for tile, source in enumerate( tiles ):
        values = [colors[index] for index in source]
        for level, output in enumerate( layers, 1 ):
            side = 64 >> level
            slots = 256 // side - 1
            base = tile // slots * 256 * side + tile % slots * side
            area = 1 << (2*level)
            reduced = []
            for y in range( side ):
                row = base + y * 256
                for x in range( side ):
                    a = 4 * y * side + 2 * x
                    b = a + 2 * side
                    sums = combine( combine( values[a], values[a+1] ), combine( values[b], values[b+1] ) )
                    reduced.append( sums )
                    output[row+x] = pixel( sums, area )
                if tile and tile % slots == 0:
                    duplicate = row - 256 * side + slots * side
                    output[duplicate:duplicate+side] = output[row:row+side]
            values = reduced
        if previous is not None:
            pairs[tile-1] = pixel( combine( previous, values[0] ), 8192 )
        previous = values[0]
    return struct.pack( ">4sH", b"MIP1", count ) + b"".join( layers ) + pairs

# Restore the eight 54-tile car models from the locally converted atlas.
def body_tiles( data ):
    if len( data ) != 8 * 14 * 16384:
        raise ValueError( "Invalid grid.atlas" )
    tiles = []
    for model in range( 8 ):
        for tile in range( 54 ):
            base = (model*14+tile//4) * 16384 + tile % 4 * 64
            tiles.append( b"".join( data[i:i+64] for i in range( base, base+16384, 256 ) ) )
    return tiles

# Build separate banks so a track switch needs only its two small files.
def generate( root ):
    colors, pixel = quantizer( (root / "PALETTE.PAL").read_bytes( ) )
    out = root / "Mips"
    out.mkdir( exist_ok = True )
    bodies = body_tiles( (root / "grid.atlas").read_bytes( ) )
    (out / "grid.atlas").write_bytes( bake( bodies, colors, pixel ) )
    for source in sorted( (root / "FATDATA").glob( "*.drh" ) ):
        if source.name.lower( ) == "gentex.drh":
            continue
        data = decode( source.read_bytes( ) )
        tiles = [data[i:i+4096] for i in range( 0, len( data ), 4096 )]
        (out / source.name).write_bytes( bake( tiles, colors, pixel ) )

if __name__ == "__main__":
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( "install", type = Path )
    generate( parser.parse_args( ).install )
