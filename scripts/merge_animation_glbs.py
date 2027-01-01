"""Merge animation-only GLB clips onto the named skeleton in a skinned GLB."""
import argparse
import json
import struct
from pathlib import Path

MAGIC = b"glTF"
JSON_CHUNK = 0x4E4F534A
BIN_CHUNK = 0x004E4942


def read_glb(path):
    data = Path(path).read_bytes()
    if data[:4] != MAGIC or struct.unpack_from("<I", data, 4)[0] != 2:
        raise ValueError(f"{path}: expected a GLB 2.0 file")
    total = struct.unpack_from("<I", data, 8)[0]
    if total != len(data):
        raise ValueError(f"{path}: bad GLB length")
    offset = 12
    doc, binary = None, b""
    while offset < total:
        length, kind = struct.unpack_from("<II", data, offset)
        payload = data[offset + 8:offset + 8 + length]
        if kind == JSON_CHUNK:
            doc = json.loads(payload.rstrip(b" \t\r\n\0"))
        elif kind == BIN_CHUNK:
            binary = payload
        offset += 8 + length
    if doc is None:
        raise ValueError(f"{path}: missing JSON chunk")
    return doc, binary


def write_glb(path, doc, binary):
    doc["buffers"][0]["byteLength"] = len(binary)
    raw_json = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    raw_json += b" " * ((-len(raw_json)) % 4)
    binary += b"\0" * ((-len(binary)) % 4)
    total = 12 + 8 + len(raw_json) + 8 + len(binary)
    Path(path).write_bytes(struct.pack("<4sII", MAGIC, 2, total) +
                           struct.pack("<II", len(raw_json), JSON_CHUNK) + raw_json +
                           struct.pack("<II", len(binary), BIN_CHUNK) + binary)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("target", help="skinned target GLB")
    parser.add_argument("output", help="merged skinned GLB output")
    parser.add_argument("clips", nargs="+", help="animation-only source GLBs")
    args = parser.parse_args()
    target, binary = read_glb(args.target)
    if len(target.get("buffers", [])) != 1 or not target.get("skins"):
        raise ValueError("target must have one embedded buffer and at least one skin")
    target_nodes = {node.get("name"): i for i, node in enumerate(target.get("nodes", [])) if node.get("name")}
    if not target_nodes:
        raise ValueError("target has no named skeleton nodes")
    target.setdefault("bufferViews", [])
    target.setdefault("accessors", [])
    target.setdefault("animations", [])
    loaded = 0
    for filename in args.clips:
        source, source_bin = read_glb(filename)
        if len(source.get("buffers", [])) != 1:
            raise ValueError(f"{filename}: expected one embedded buffer")
        source_nodes = source.get("nodes", [])
        source_views = source.get("bufferViews", [])
        source_accessors = source.get("accessors", [])
        source_animations = source.get("animations", [])
        if not source_animations:
            raise ValueError(f"{filename}: no animation clips")
        view_base, accessor_base = len(target["bufferViews"]), len(target["accessors"])
        bin_base = len(binary)
        binary += b"\0" * ((-bin_base) % 4)
        bin_base = len(binary)
        binary += source_bin
        for view in source_views:
            view = dict(view)
            view["byteOffset"] = view.get("byteOffset", 0) + bin_base
            if "buffer" in view:
                view["buffer"] = 0
            target["bufferViews"].append(view)
        for accessor in source_accessors:
            accessor = dict(accessor)
            if "bufferView" in accessor:
                accessor["bufferView"] += view_base
            target["accessors"].append(accessor)
        for animation in source_animations:
            animation = json.loads(json.dumps(animation))
            animation["name"] = f"{Path(filename).stem}_{animation.get('name', 'clip')}"[:31]
            for sampler in animation.get("samplers", []):
                sampler["input"] += accessor_base
                sampler["output"] += accessor_base
            for channel in animation.get("channels", []):
                src_node = channel.get("target", {}).get("node")
                if src_node is None or src_node >= len(source_nodes):
                    raise ValueError(f"{filename}: invalid animated node index")
                joint_name = source_nodes[src_node].get("name")
                if joint_name not in target_nodes:
                    raise ValueError(f"{filename}: target skeleton is missing joint {joint_name!r}")
                channel["target"]["node"] = target_nodes[joint_name]
            target["animations"].append(animation)
            loaded += 1
    write_glb(args.output, target, binary)
    print(f"Merged {loaded} animation(s) into {args.output} ({len(target_nodes)} named target joints)")


if __name__ == "__main__":
    main()
