"""Repack the downloaded Khronos GLB with smaller embedded PNGs.

Requires Pillow. Run from any directory. The original file is left unchanged.
"""
from pathlib import Path
import io
import json
import struct
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "assets/source/WaterBottle.glb"
OUTPUT = ROOT / "assets/water_bottle.glb"


def main():
    raw = SOURCE.read_bytes()
    magic, version, length = struct.unpack_from("<4sII", raw)
    if magic != b"glTF" or version != 2 or length != len(raw):
        raise ValueError("Expected a GLB 2.0 file")
    json_size, json_kind = struct.unpack_from("<I4s", raw, 12)
    if json_kind != b"JSON":
        raise ValueError("Expected JSON chunk")
    doc = json.loads(raw[20:20 + json_size])
    offset = 20 + json_size
    bin_size, bin_kind = struct.unpack_from("<I4s", raw, offset)
    if bin_kind != b"BIN\0" or len(doc["buffers"]) != 1:
        raise ValueError("Expected one embedded buffer")
    binary = raw[offset + 8:offset + 8 + bin_size]
    image_views = {}
    for image in doc["images"]:
        if image.get("mimeType") != "image/png" or "bufferView" not in image:
            raise ValueError("Expected embedded PNG images")
        image_views[image["bufferView"]] = True
    packed = bytearray()
    for index, view in enumerate(doc["bufferViews"]):
        if view["buffer"] != 0:
            raise ValueError("Unexpected buffer")
        start = view.get("byteOffset", 0)
        data = binary[start:start + view["byteLength"]]
        if index in image_views:
            with Image.open(io.BytesIO(data)) as image:
                image.thumbnail((1024, 1024), Image.Resampling.LANCZOS)
                target = io.BytesIO()
                image.save(target, format="PNG", optimize=True)
                data = target.getvalue()
        packed.extend(b"\0" * (-len(packed) % 4))
        view["byteOffset"] = len(packed)
        view["byteLength"] = len(data)
        packed.extend(data)
    doc["buffers"][0]["byteLength"] = len(packed)
    encoded = json.dumps(doc, separators=(",", ":")).encode()
    encoded += b" " * (-len(encoded) % 4)
    packed.extend(b"\0" * (-len(packed) % 4))
    total = 12 + 8 + len(encoded) + 8 + len(packed)
    out = struct.pack("<4sII", b"glTF", 2, total)
    out += struct.pack("<I4s", len(encoded), b"JSON") + encoded
    out += struct.pack("<I4s", len(packed), b"BIN\0") + packed
    OUTPUT.write_bytes(out)
    print(f"{OUTPUT} ({len(out):,} bytes)")


if __name__ == "__main__":
    main()
