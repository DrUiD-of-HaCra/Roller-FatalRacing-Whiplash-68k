"""Build a local ROLLER edition with software and optional OpenGL."""

from pathlib import Path
import argparse
import shutil
import subprocess

root = Path( __file__ ).resolve( ).parent
src = root / "src"
folders = ("amiga", "game", "ui", "track", "physics", "render", "checks", "roller-adapted", "roller")
units = (
    "Native", "amiga/Display", "amiga/Scan", "physics/motor", "roller/engines",
    "render/Cars", "roller/carplans", "roller/polyf", "render/PolyFixed"
)

# Keep the renderer and ROLLER model tables on the same aligned ABI.
def build( edition, cc, sdk, renderer ):
    if not (root / "data" / (edition + ".json")).is_file( ):
        raise SystemExit( f"Missing data/{edition}.json. The full edition requires a local retail manifest." )
    out = root / "build" / edition
    if renderer != "normal":
        out = out / renderer
    objects = out / "obj"
    objects.mkdir( parents = True, exist_ok = True )
    flags = [cc, "-DDIRECT", "-DSDL_RENDERER", "-DFLAT_MESH",  "-O2", "-fsigned-char", "-mcrt=nix20", "-mcpu=68060", "-mhard-float", "-D_HAVE_STDINT_H"]
    flags.extend( "-I" + folder for folder in folders )
    flags.append( "-I" + str( sdk / "include" ) )
    if renderer == "stats":
        flags.append( "-DSPAN_STATS" )
    if renderer == "noz":
        flags.append( "-DNO_ZBUFFER" )
    if renderer == "hybrid":
        flags.append( "-DHYBRID_Z" )
    if renderer == "z16":
        flags.append( "-DDEPTH16" )
    if edition == "demo":
        flags.append( "-DWHIPLASH_DEMO" )
    linked = []
    for unit in units:
        extra = []
        if unit.startswith( "render/" ) or unit in ("roller/carplans", "roller/polyf"):
            extra = ["-O3", "-malign-int"]
        obj = objects / (Path( unit ).name + ".o")
        subprocess.run( flags + extra + ["-c", unit + ".c", "-o", obj], cwd = src, check = True )
        linked.append( obj )
    library = sdk / "lib/libSDL12RTG.a"
    subprocess.run( flags + linked + [sdk / "lib/libGL.a", library, "-lm", "-o", out / "Track5Cars"], cwd = src, check = True )
    for name in ("install.py", "unpack.py", "mipmaps.py", "Music.cpp"):
        shutil.copyfile( root / "tools" / name, out / name )
    shutil.copyfile( root / "data" / (edition + ".json"), out / "files.json" )
    shutil.copytree( root / "launch", out, dirs_exist_ok = True )
    print( "Built", out )

# Accept the unpacked release drawer or its SDK subdirectory.
def main( ):
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( "--sdk", type = Path, default = root / "SDK", help = "SDL12-RTG SDK with MiniGL support" )
    parser.add_argument( "--cc", default = "m68k-amigaos-gcc" )
    parser.add_argument( "--edition", choices = ("demo", "full"), default = "demo" )
    parser.add_argument( "--renderer", choices = ("normal", "stats", "noz", "hybrid", "z16"), default = "normal" )
    args = parser.parse_args( )
    sdk = args.sdk.resolve( )
    if (sdk / "SDK").is_dir( ):
        sdk = sdk / "SDK"
    for name in ("include/SDL/SDL.h", "lib/libSDL12RTG.a", "lib/libGL.a"):
        if not (sdk / name).is_file( ):
            parser.error( f"Missing {sdk / name}. Pass --sdk with the SDL12-RTG SDK from the RC14 release" )
    build( args.edition, args.cc, sdk, args.renderer )

if __name__ == "__main__":
    main( )
