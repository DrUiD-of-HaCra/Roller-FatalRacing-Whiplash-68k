"""Create four classic two-plane Workbench project icons for IconX."""

from pathlib import Path
import struct

target = Path( __file__ ).resolve( ).parents[1] / "launch"

# Draw a racing stripe, chequered flag and the renderer initials in the default pens.
def draw( label ):
    width, height = 48, 23
    pixels = [[0] * width for y in range( height )]
    for y in range( 2, 21 ):
        for x in range( 4, 45 ):
            dx = x - (20-y) // 5
            if 4 <= dx <= 40:
                pen = 1
                if dx == 4 or y == 2:
                    pen = 2
                elif dx == 40 or y == 20:
                    pen = 3
                elif 7 <= dx < 19 and 5 <= y < 17:
                    pen = 2 if ((dx-7)//3+(y-5)//3) % 2 == 0 else 1
                elif dx == 20 or y == 18:
                    pen = 3
                pixels[y][x] = pen
    fonts = {"A": [2,5,7,5,5], "U": [5,5,5,5,7], "S": [7,4,7,1,7],
             "W": [5,5,5,7,5], "G": [7,4,5,5,7], "L": [4,4,4,4,7]}
    for i, char in enumerate( label ):
        for y, row in enumerate( fonts[char] ):
            for x in range( 3 ):
                if row & (4>>x):
                    for dy in range( 2 ):
                        for dx in range( 2 ):
                            pixels[6+2*y+dy][27+i*8+2*x+dx] = 2
    data = bytearray( 78 )
    struct.pack_into( ">HH", data, 0, 0xe310, 1 )
    struct.pack_into( ">HHHHHI", data, 12, width, height, 4, 1, 1, 1 )
    struct.pack_into( ">I", data, 44, 1 )
    data[48] = 4
    struct.pack_into( ">I", data, 50, 1 )
    struct.pack_into( ">ii", data, 58, -2147483648, -2147483648 )
    struct.pack_into( ">I", data, 74, 16384 )
    data.extend( struct.pack( ">5HIBBI", 0, 0, width, height, 2, 1, 3, 0, 0 ) )
    for plane in range( 2 ):
        for row in pixels:
            bits = 0
            for pen in row:
                bits = (bits<<1) | ((pen>>plane)&1)
            data.extend( bits.to_bytes( 6, "big" ) )
    tool = b"C:IconX\0"
    data.extend( struct.pack( ">I", len( tool ) ) + tool )
    return data

if __name__ == "__main__":
    for name, label in (("Auto", "AU"), ("AGA", "AG"), ("Software", "SW"), ("OpenGL", "GL")):
        (target / ("ROLLER " + name + ".info")).write_bytes( draw( label ) )
