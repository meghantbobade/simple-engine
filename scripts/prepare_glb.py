"""Prepare embedded PNG/JPEG textures for the SE 3.7 static GLB profile.

Requires Pillow. The source is never modified. Other import restrictions still
apply and can be checked with the engine's GLB validator.
"""
import argparse
import io
import json
from pathlib import Path
import struct

from PIL import Image


def prepare(source: Path, output: Path, limit: int) -> None:
    if source.resolve() == output.resolve():
        raise ValueError("Choose an output path different from the source")
    if output.exists():
        raise ValueError("Output already exists; choose a new path")
    raw = source.read_bytes()
    if len(raw) < 28:
        raise ValueError("Invalid GLB header")
    magic, version, total = struct.unpack_from("<4sII", raw)
    if magic != b"glTF" or version != 2 or total != len(raw):
        raise ValueError("Expected a GLB 2.0 file")
    json_size, json_kind = struct.unpack_from("<I4s", raw, 12)
    offset = 20 + json_size
    if json_kind != b"JSON" or offset + 8 > len(raw):
        raise ValueError("Invalid JSON chunk")
    doc = json.loads(raw[20:offset])
    bin_size, bin_kind = struct.unpack_from("<I4s", raw, offset)
    if bin_kind != b"BIN\0" or offset + 8 + bin_size != len(raw):
        raise ValueError("Expected one embedded BIN chunk")
    if len(doc.get("buffers", [])) != 1 or doc["buffers"][0].get("uri"):
        raise ValueError("Expected one embedded buffer")
    binary = raw[offset + 8:]
    images = {}
    for image in doc.get("images", []):
        if "bufferView" not in image or image.get("mimeType") not in ("image/png", "image/jpeg"):
            raise ValueError("Only embedded PNG and JPEG images can be prepared")
        images[image["bufferView"]] = True
    packed = bytearray()
    for i, view in enumerate(doc.get("bufferViews", [])):
        if view["buffer"] != 0:
            raise ValueError("Unexpected buffer index")
        start = view.get("byteOffset", 0)
        end = start + view["byteLength"]
        if start < 0 or end > len(binary):
            raise ValueError("Buffer view exceeds the embedded buffer")
        data = binary[start:end]
        if i in images:
            with Image.open(io.BytesIO(data)) as image:
                image.load()
                if image.width > limit or image.height > limit:
                    image.thumbnail((limit, limit), Image.Resampling.LANCZOS)
                if image.mode not in ("RGB", "RGBA", "L", "LA"):
                    image = image.convert("RGBA")
                while True:
                    target = io.BytesIO()
                    image.save(target, format="PNG", compress_level=6)
                    data = target.getvalue()
                    if len(data) <= 8 * 1024 * 1024:
                        break
                    if min(image.size) <= 1:
                        raise ValueError("Cannot fit texture within the 8 MiB limit")
                    image.thumbnail((max(1, image.width * 3 // 4), max(1, image.height * 3 // 4)),
                                    Image.Resampling.LANCZOS)
            for entry in doc["images"]:
                if entry["bufferView"] == i:
                    entry["mimeType"] = "image/png"
        packed.extend(b"\0" * (-len(packed) % 4))
        view["byteOffset"] = len(packed)
        view["byteLength"] = len(data)
        packed.extend(data)
    doc["buffers"][0]["byteLength"] = len(packed)
    encoded = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    encoded += b" " * (-len(encoded) % 4)
    packed.extend(b"\0" * (-len(packed) % 4))
    size = 12 + 8 + len(encoded) + 8 + len(packed)
    if size > 64 * 1024 * 1024:
        raise ValueError("Prepared GLB exceeds the 64 MiB engine limit")
    with output.open("xb") as file:
        file.write(struct.pack("<4sII", b"glTF", 2, size))
        file.write(struct.pack("<I4s", len(encoded), b"JSON") + encoded)
        file.write(struct.pack("<I4s", len(packed), b"BIN\0") + packed)
    print(f"Created {output} ({size:,} bytes)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--max-size", type=int, default=2048, choices=range(1, 2049), metavar="1-2048")
    args = parser.parse_args()
    try:
        prepare(args.source, args.output, args.max_size)
    except (OSError, ValueError, KeyError, struct.error) as exc:
        parser.exit(1, f"Preparation failed: {exc}\n")
