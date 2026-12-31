"""Generate small procedural texture assets using the Python standard library."""
from pathlib import Path
import math, struct, zlib
out = Path(__file__).resolve().parents[1] / "assets"
out.mkdir(exist_ok=True)
def png(name, width, height, pixel):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data)&0xffffffff)
    raw = b"".join(b"\0"+bytes(v for x in range(width) for v in pixel(x,y)) for y in range(height))
    data = b"\x89PNG\r\n\x1a\n"
    data += chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,2,0,0,0))
    data += chunk(b"IDAT",zlib.compress(raw)) + chunk(b"IEND",b"")
    (out/name).write_bytes(data)
def tile(x,y):
    if x%16 < 2 or y%16 < 2: return (65,74,79)
    n = int(8*math.sin(x*0.7+y*0.4))
    return (135+n,149+n,153+n)
def normal(x,y):
    dx = math.sin(2*math.pi*x/16)*0.24
    dy = math.sin(2*math.pi*y/16)*0.24
    z = 1/math.sqrt(1+dx*dx+dy*dy)
    return tuple(round((v*0.5+0.5)*255) for v in (-dx*z,-dy*z,z))
png("tile.png",256,256,tile)
png("tile_normal.png",256,256,normal)
