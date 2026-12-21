from pathlib import Path
from tempfile import TemporaryDirectory
from hashlib import sha256
from io import BytesIO
from urllib.request import urlopen
from zipfile import ZipFile, BadZipFile
import argparse
import uuid
import os
import sys
import json
import shutil
import struct
import subprocess
from unpack import decode

base = Path( __file__ ).resolve( ).parent
manifest = json.loads( (base / "files.json").read_text( ) )
demo = manifest["edition"] == "Demo"
archive_hash = "eca6da4f64b97a400016ec8bd43fba713dcd237274d58f167d93e4149528414c"
url = "https://archive.org/download/WhiplashDemo/whipdemo.zip"
cars = "XAUTO XDESILVA XPULSE XGLOBAL XMILLION XMISSION XZIZIN XREISE".split( )
banks = {"PANEL2.BM": 34, "FONT3.BM": 26, "FONT6.BM": 36, "PANCAR1.BM": 8}
samples = {"ENGINE": "engine", "BASH": "impact", "GO": "go", "SKID1": "skid1", "LANDSKID": "landskid",
           "ENGINE2": "engine2", "GRSHIFT": "grshift", "NEWLAP": "newlap", "PITIN": "pitin",
           "EXPLO": "explo", "FIXED": "fixed", "FINAL1": "final1"}

# Validate input before decoding any game file.
def read_files( args ):
    names = [name for name in manifest["files"] if args.music or not name.endswith( ".HMP" )]
    if demo:
        if args.download:
            if sys.platform == "win32":
                shell = Path( os.environ["SystemRoot"] ) / "System32/WindowsPowerShell/v1.0/powershell.exe"
                with TemporaryDirectory( ) as tmp:
                    command = "Invoke-WebRequest -UseBasicParsing -Uri " + url + " -OutFile demo.zip -TimeoutSec 60 -ErrorAction Stop"
                    subprocess.run( [str( shell ), "-NoProfile", "-NonInteractive", "-Command", command], cwd = tmp, check = True )
                    with (Path( tmp ) / "demo.zip").open( "rb" ) as stream:
                        raw = stream.read( 5398263 )
            else:
                with urlopen( url, timeout = 45 ) as stream:
                    raw = stream.read( 5398263 )
        else:
            if args.source.stat( ).st_size != 5398262:
                raise ValueError( "Invalid whipdemo.zip size" )
            raw = args.source.read_bytes( )
        if sha256( raw ).hexdigest( ) != archive_hash:
            raise ValueError( "Invalid whipdemo.zip SHA-256" )
        with ZipFile( BytesIO( raw ) ) as archive:
            files = {name: archive.read( "FATDATA/" + name ) for name in names}
            files["READ.ME"] = archive.read( "READ.ME" )
    else:
        folder = args.source
        folder = next( (p for p in folder.iterdir( ) if p.name.upper( ) == "FATDATA" and p.is_dir( )), folder )
        paths = {p.name.upper( ): p for p in folder.iterdir( ) if p.is_file( )}
        files = {}
        for name in names:
            if name not in paths or paths[name].stat( ).st_size != manifest["files"][name][0]:
                raise ValueError( "Missing or incompatible FATDATA/" + name )
            files[name] = paths[name].read_bytes( )
    for name in names:
        if sha256( files[name] ).hexdigest( ) != manifest["files"][name][1]:
            raise ValueError( "Unsupported SHA-256 for " + name )
    return files

# Convert DOS sprites and generate the two indexed shading tables.
def interface( files ):
    palette = files["PALETTE.PAL"]
    result = bytearray( )
    for level in (2, 3):
        result.append( 0 )
        for i in range( 1, 256 ):
            rgb = [v - level * (v//5) for v in palette[i*3:i*3+3]]
            errors = [sum( abs( palette[k*3+j] - rgb[j] ) for j in range( 3 ) ) for k in range( 1, 256 )]
            result.append( errors.index( min( errors ) ) + 1 )
    for name, count in banks.items( ):
        raw = decode( files[name] )
        for i in range( count ):
            w, h, start = struct.unpack_from( "<III", raw, i * 12 )
            if w > 96 or h > 96 or start + w * h > len( raw ):
                raise ValueError( "Invalid sprite in " + name + str( (w, h) ) )
            result.extend( (w, h) )
            result.extend( raw[start:start+w*h] )
    return result

# Build compact, indexed menu banks from the local DOS resources.
def frontend( files ):
    result = bytearray( b"PC12" )
    for scene in ( "FRONTEND", "RESULT", "WINNER" ):
        pal = files[scene + ".PAL"]
        image = decode( files[scene + ".BM"] )
        if len( pal ) != 768 or len( image ) != 640 * 400:
            raise ValueError( scene )
        result.extend( pal )
        for y in range( 0, 400, 2 ):
            result.extend( image[y*640:(y+1)*640:2] )
    palette = files["FRONTEND.PAL"]
    race = files["PALETTE.PAL"]
    for i in range( 256 ):
        rgb = race[i*3:i*3+3]
        result.append( min( range( 1, 256 ), key = lambda j: sum( (rgb[k]-palette[j*3+k])**2 for k in range( 3 ) ) ) )
    for name, count in ( ("SELEXIT",5), ("SELHEAD",9), ("OPTICON2",10), ("SELICONS",8),
                         ("CUPICONS",3), ("TRKNAME",16), ("BONUSTRK",8), ("CARNAMES",8),
                         ("SELCAR2",9), ("FONT2",36), ("TABTEXT",5) ):
        raw = decode( files[name + ".BM"] )
        for i in range( count ):
            w, h, start = struct.unpack_from( "<III", raw, i * 12 )
            if not (0 < w <= 510 and 0 < h <= 510 and start + w*h <= len( raw )):
                raise ValueError( name + str( (i,w,h) ) )
            result.extend( ((w+1)//2, (h+1)//2) )
            for y in range( 0, h, 2 ):
                for x in range( 0, w, 2 ):
                    offset = start + y*w + x
                    value = raw[offset]
                    if not value and x+1 < w:
                        value = raw[offset+1]
                    if not value and y+1 < h:
                        value = raw[offset+w]
                    result.append( value )
    return result


# Rearrange 64-pixel tiles into the renderer's 256-pixel rows.
def atlas( files ):
    result = bytearray( )
    for car in cars:
        tiles = decode( files[car + ".BM"] )
        if len( tiles ) != 54 * 4096:
            raise ValueError( "Invalid tile count for " + car )
        image = bytearray( 14 * 16384 )
        for tile in range( 54 ):
            for y in range( 64 ):
                src = tile * 4096 + y * 64
                dst = (tile//4) * 16384 + (tile%4) * 64 + y * 256
                image[dst:dst+64] = tiles[src:src+64]
        result.extend( image )
    return result

# Render optional music with a locally supplied libADLMIDI helper.
def music( files, out, helper ):
    import numpy as np
    with TemporaryDirectory( ) as tmp:
        song = Path( tmp ) / "score.hmp"
        raw = Path( tmp ) / "stereo.raw"
        for name in files:
            if name.endswith( ".HMP" ):
                song.write_bytes( decode( files[name] ) )
                subprocess.run( [str( helper.resolve( ) ), str( song ), str( raw )], check = True )
                data = np.fromfile( raw, dtype = "<i2" )
                if data.size == 0 or data.size % 2:
                    raise ValueError( "Incomplete stereo data for " + name )
                stereo = data.reshape( -1, 2 ).astype( "float32" )
                # Apply one gain to both channels to preserve the OPL pan positions.
                peak = np.percentile( np.abs( stereo ), 99.95 )
                if peak <= 100:
                    raise ValueError( "Silent track " + name )
                pcm = np.clip( np.rint( stereo * (112 / peak) ), -128, 127 ).astype( "int8" )
                pcm.tofile( out / (name[:-4] + ".s8s") )

# Write a complete local installation into a fresh staging directory.
def convert( files, out, helper ):
    data = out / "FATDATA"
    data.mkdir( )
    for name, raw in files.items( ):
        if name.endswith( (".DRH", ".TRK") ):
            (data / name.lower( )).write_bytes( raw )
    for name in samples:
        (out / (samples[name] + ".pcm")).write_bytes( decode( files[name + ".RAW"] ) )
    tiles = decode( files["GENTEX.DRH"] )
    (out / "clouds.tiles").write_bytes( tiles[8*4096:13*4096] )
    (out / "effects.tiles").write_bytes( tiles[13*4096:24*4096] )
    (out / "grid.atlas").write_bytes( atlas( files ) )
    (out / "frontend.bin").write_bytes( frontend( files ) )
    (out / "interface.bin").write_bytes( interface( files ) )
    (out / "PALETTE.PAL").write_bytes( files["PALETTE.PAL"] )
    (out / "intro6.gss").write_bytes( files["INTRO1.GSS" if demo else "INTRO6.GSS"] )
    if demo:
        (out / "READ.ME").write_bytes( files["READ.ME"] )
    from mipmaps import generate
    generate( out )
    if helper:
        music( files, out, helper )
    shutil.copyfile( base / "Track5Cars", out / "Track5Cars" )
    for name in ("Start", "ROLLER Auto", "ROLLER Software", "ROLLER OpenGL"):
        shutil.copyfile( base / name, out / name )
        if name != "Start":
            shutil.copyfile( base / (name + ".info"), out / (name + ".info") )
    (out / "SDL-README.txt").write_text(
        "Use the SDL12RTG.library from the RC12 Libs drawer in LIBS:.\n"
        "RC12 uses SDL 1.2.15-RTG r11, SDL12RTG.library 1.12 with MiniGL support.\n"
        "Quit SDL clients first. Reboot if an older library stays resident.\n"
        "Run Execute Start or double-click a ROLLER icon. MiniGL is optional.\n",
        encoding = "ascii" )

# Refuse to merge with old installations or redistribute converted content.
def main( ):
    parser = argparse.ArgumentParser( description = "Private local import for " + manifest["edition"] )
    inputs = parser.add_mutually_exclusive_group( required = True )
    inputs.add_argument( "--source", type = Path, help = "whipdemo.zip" if demo else "DOS FATDATA directory" )
    if demo:
        inputs.add_argument( "--download", action = "store_true", help = "Fetch the pinned preview from archive.org" )
    parser.add_argument( "--out", required = True, type = Path )
    parser.add_argument( "--music", type = Path, help = "Optional trusted Music executable, requires numpy" )
    args = parser.parse_args( )
    target = args.out.resolve( )
    if target.exists( ):
        raise ValueError( "Output already exists. Choose a new directory." )
    files = read_files( args )
    target.parent.mkdir( parents = True, exist_ok = True )
    stage = target.parent / (".fatal-import-" + uuid.uuid4( ).hex)
    stage.mkdir( )
    try:
        convert( files, stage, args.music )
        if target.exists( ):
            raise ValueError( "Output already exists" )
        stage.rename( target )
    except BaseException:
        shutil.rmtree( stage, ignore_errors = True )
        raise
    print( "Local installation ready. Do not redistribute:", target )
    print( "Tested runtime: LIBS:SDL12RTG.library 1.12 (see SDL-README.txt)" )

if __name__ == "__main__":
    try:
        main( )
    except (OSError, ValueError, BadZipFile, KeyError, ImportError, subprocess.CalledProcessError) as error:
        raise SystemExit( str( error ) )
