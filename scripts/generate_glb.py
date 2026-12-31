"""Generate the bundled, self-contained static GLB using only Python's standard library."""
import json
import math
import struct
import zlib
from pathlib import Path


def png_chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def checker():
    size = 64
    rows = bytearray()
    for y in range(size):
        rows.append(0)
        for x in range(size):
            rows.extend((235, 193, 105, 255) if (x // 8 + y // 8) % 2 else (48, 105, 150, 255))
    return (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + png_chunk(b"IDAT", zlib.compress(rows)) + png_chunk(b"IEND", b""))


def main():
    blob = bytearray()
    views, accessors = [], []

    def view(data):
        blob.extend(b"\0" * (-len(blob) % 4))
        offset = len(blob)
        blob.extend(data)
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data)})
        return len(views) - 1

    def accessor(values, fmt, component, shape, count, **extra):
        packed = struct.pack("<" + fmt * len(values), *values)
        accessors.append(dict(bufferView=view(packed), componentType=component, type=shape, count=count, **extra))
        return len(accessors) - 1

    # Counterclockwise faces, each with independent normals and UV coordinates.
    faces = [
        ((0, 0, 1), [(-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)]),
        ((0, 0,-1), [(1,-1,-1),(-1,-1,-1),(-1,1,-1),(1,1,-1)]),
        ((1, 0, 0), [(1,-1,1),(1,-1,-1),(1,1,-1),(1,1,1)]),
        ((-1,0, 0), [(-1,-1,-1),(-1,-1,1),(-1,1,1),(-1,1,-1)]),
        ((0, 1, 0), [(-1,1,1),(1,1,1),(1,1,-1),(-1,1,-1)]),
        ((0,-1, 0), [(-1,-1,-1),(1,-1,-1),(1,-1,1),(-1,-1,1)]),
    ]
    pos, normal, uv = [], [], []
    for n, vertices in faces:
        for v, t in zip(vertices, [(0,1),(1,1),(1,0),(0,0)]):
            pos.extend(v); normal.extend(n); uv.extend(t)
    p = accessor(pos, "f", 5126, "VEC3", 24, min=[-1,-1,-1], max=[1,1,1])
    n = accessor(normal, "f", 5126, "VEC3", 24)
    t = accessor(uv, "f", 5126, "VEC2", 24)
    indices = [j for i in range(6) for j in (4*i,4*i+1,4*i+2,4*i,4*i+2,4*i+3)]
    ia = accessor(indices[:18], "H", 5123, "SCALAR", 18)
    ib = accessor(indices[18:], "H", 5123, "SCALAR", 18)
    image = view(checker())
    attrs = {"POSITION": p, "NORMAL": n, "TEXCOORD_0": t}
    doc = {"asset": {"version": "2.0", "generator": "SE 3.5 sample"}, "scene": 0,
           "scenes": [{"nodes": [0]}],
           "nodes": [{"mesh": 0, "children": [1]}, {"mesh": 0, "translation": [0, 2.1, 0], "scale": [0.45]*3}],
           "meshes": [{"primitives": [{"attributes": attrs, "indices": ia, "material": 0},
                                      {"attributes": attrs, "indices": ib, "material": 1}]}],
           "materials": [{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0.15, "roughnessFactor": 0.7}},
                         {"pbrMetallicRoughness": {"baseColorFactor": [0.12,0.55,0.3,1], "metallicFactor": 0.6, "roughnessFactor": 0.3}}],
           "textures": [{"source": 0}], "images": [{"bufferView": image, "mimeType": "image/png"}],
           "buffers": [{"byteLength": len(blob)}], "bufferViews": views, "accessors": accessors}
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    blob.extend(b"\0" * (-len(blob) % 4))
    total = 12 + 8 + len(js) + 8 + len(blob)
    out = struct.pack("<4sII", b"glTF", 2, total) + struct.pack("<I4s", len(js), b"JSON") + js
    out += struct.pack("<I4s", len(blob), b"BIN\0") + blob
    path = Path(__file__).resolve().parent.parent / "assets" / "sample.glb"
    path.write_bytes(out)
    print(path)


if __name__ == "__main__":
    main()
