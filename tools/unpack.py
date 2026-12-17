from pathlib import Path
import struct

# Decode the length-prefixed ROLLER stream used by the demo.
def decode( data ):
    stream = iter( data[4:] )
    out = bytearray( )
    for tag in stream:
        if tag == 0:
            break
        if tag >= 128:
            if tag >= 224:
                offset = ((tag & 31) << 8) + next( stream ) + 3
                count = next( stream ) + 5
            elif tag >= 192:
                offset = ((tag & 3) << 8) + next( stream ) + 3
                count = ((tag >> 2) & 7) + 4
            else:
                offset = (tag & 63) + 3
                count = 3
            for _ in range( count ):
                out.append( out[-offset] )
        elif tag < 64:
            out.extend( next( stream ) for _ in range( tag ) )
        else:
            width = 2 if tag & 16 else 1
            count = (tag & 15) + 4 - width
            value = int.from_bytes( out[-width:], "little" )
            delta = 0 if tag & 32 else value - int.from_bytes( out[-2*width:-width], "little" )
            for _ in range( count ):
                value = (value+delta) % (256**width)
                out.extend( value.to_bytes( width, "little" ) )
    if len( out ) != int.from_bytes( data[:4], "little" ):
        raise ValueError( "Invalid decompressed length" )
    return out
