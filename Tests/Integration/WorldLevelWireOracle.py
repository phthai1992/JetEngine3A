"""Independent scalar/header/key/direct-edge oracle; no production encoder imports."""
import hashlib
import json
import math
import pathlib
import struct
import sys
import uuid


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def value(data, offset=0, depth=0, nodes=None):
    nodes = [0] if nodes is None else nodes
    nodes[0] += 1
    check(nodes[0] <= 131072, "value node cap")
    check(depth <= 16 and offset < len(data), "value bounds/depth")
    tag = data[offset]
    offset += 1
    if tag == 1:
        check(offset < len(data) and data[offset] in (0, 1), "boolean")
        return bool(data[offset]), offset + 1
    if tag in (2, 3):
        check(offset + 8 <= len(data), "scalar bounds")
        number = struct.unpack_from("<q" if tag == 2 else "<d", data, offset)[0]
        check(tag == 2 or math.isfinite(number), "finite number")
        return number, offset + 8
    check(offset + 4 <= len(data), "count bounds")
    count = struct.unpack_from("<I", data, offset)[0]
    offset += 4
    if tag == 4:
        check(count <= 4096 and offset + count <= len(data), "string bounds")
        return data[offset:offset + count].decode("utf-8", "strict"), offset + count
    check(count <= 131072 and count <= len(data) - offset, "container bounds")
    if tag == 5:
        result = []
        for _ in range(count):
            item, offset = value(data, offset, depth + 1, nodes)
            result.append(item)
        return result, offset
    check(tag == 6, "known value tag")
    result, previous = {}, None
    for _ in range(count):
        check(offset + 4 <= len(data), "key length bounds")
        size = struct.unpack_from("<I", data, offset)[0]
        offset += 4
        check(size <= 64 and offset + size <= len(data), "key bounds")
        key = data[offset:offset + size]
        offset += size
        check(previous is None or previous < key, "strict UTF-8 key order")
        previous = key
        item, offset = value(data, offset, depth + 1, nodes)
        result[key.decode("utf-8", "strict")] = item
    return result, offset


def component(raw):
    return struct.pack("<Q", len(raw)) + raw


def inspect(root):
    root = pathlib.Path(root)
    manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8-sig"))
    entries = {entry["Id"]: entry for entry in manifest["Assets"]}
    check(len(entries) == len(manifest["Assets"]) <= 64, "unique bounded catalog")
    shaders = {shader["Key"]: shader for shader in manifest["Shaders"]}
    check(len(shaders) == len(manifest["Shaders"]) <= 2, "unique bounded shader recipes")
    documents = 0
    for identity, entry in entries.items():
        raw = (root / entry["Path"]).read_bytes()
        check(len(raw) == entry["ByteSize"], "byte length")
        check(hashlib.sha256(raw).hexdigest() == entry["Digest"], "whole-file digest")
        check(raw[16:32] == uuid.UUID(identity).bytes, "header AssetId")
        check(raw[32:64].hex() == entry["Key"], "header ContentKey")
        check(struct.unpack_from("<Q", raw, 64)[0] == len(raw), "header length")
        kind = entry["Kind"]
        check(struct.unpack_from("<I", raw, 84)[0] == kind, "header kind")
        if kind <= 3:
            check(raw[:8] == b"JETCOOK1", "unchanged technical envelope")
            if kind == 3:
                at = struct.unpack_from("<Q", raw, 104)[0]
                layout, variant, textures = struct.unpack_from("<QII", raw, at)
                key = raw[at + 16:at + 48].hex()
                shader = shaders[key]
                check(shader["Variant"] == variant and shader["LayoutKey"] == layout, "all selected shader recipes")
                direct = [str(uuid.UUID(bytes=raw[at + 48 + i * 16:at + 64 + i * 16])) for i in range(textures)]
                check(sorted(direct) == sorted(entry["Dependencies"]), "material direct edges")
            continue
        documents += 1
        check(raw[:8] == b"JETCOOK2", "definition envelope")
        check(struct.unpack_from("<II", raw, 8) == (2, 96), "v2 header constants")
        check(struct.unpack_from("<QIIQ", raw, 72) == (96, 2, kind, 0), "v2 reserved/table")
        dval = struct.unpack_from("<IIQQII", raw, 96)
        deps = struct.unpack_from("<IIQQII", raw, 128)
        check(dval[0:3] == (0x4c415644, 1, 160) and dval[4:] == (0, 1), "DVAL chunk")
        check(deps[0] == 0x53504544 and deps[2] == 160 + dval[3] and deps[3] == deps[1] * 48 and deps[4:] == (48, 0), "DEPS chunk")
        body = raw[160:160 + dval[3]]
        parsed, end = value(body)
        check(end == len(body), "complete canonical body")
        edges = raw[deps[2]:]
        check(len(edges) == deps[3], "no trailing bytes")
        check(parsed["version"] in ((1,) if kind == 4 else (1, 2, 3)), "semantic version")
        prefix = component(b"JetWorldLevelCook/1") + struct.pack("<II", kind, parsed["version"])
        canonical = prefix + component(manifest["Profile"].encode("utf-8")) + component(body)
        canonical += struct.pack("<I", deps[1]) + component(edges)
        check(hashlib.sha256(canonical).hexdigest() == entry["Key"], "independent C4 key recipe")
        if kind == 4:
            direct = {parsed["persistentLevel"]} | {level["asset"] for level in parsed.get("levels", [])}
            check(all(entries[identity]["Kind"] == 5 for identity in direct), "World Level kinds")
        else:
            direct = set(parsed["dependencies"])
            initial = parsed.get("initialStreamingLevels", [])
            check(len(initial) <= 3 and len(set(initial)) == len(initial) and identity not in initial, "bounded distinct initial references")
            check(parsed["version"] in (2, 3) or not initial, "v1 has no opening references")
            check(all(entries[item]["Kind"] == 5 for item in initial), "initial Level kind")
            direct |= set(initial)
            for obj in parsed["objects"]:
                for values in obj["transform"].values():
                    check(all(isinstance(v, float) and struct.unpack("<f", struct.pack("<f", v))[0] == v for v in values), "normalized common float32 values")
                for member in obj.get("components", []):
                    local = member.get("scene", {}).get("transform", {})
                    numbers = [v for values in local.values() for v in values]
                    if member["type"] == "jet.camera":
                        numbers += [member["data"][k] for k in ("verticalFovRadians", "nearPlane", "farPlane")]
                    check(all(isinstance(v, float) and struct.unpack("<f", struct.pack("<f", v))[0] == v for v in numbers), "nested normalized float32 fields")
                    if member["type"] == "jet.mesh" and "mesh" in member["data"]:
                        ids = [member["data"]["mesh"], member["data"]["material"]]
                        check(set(ids) <= set(parsed["dependencies"]), "component assets explicitly declared")
                        check(entries[ids[0]]["Kind"] == 1 and entries[ids[1]]["Kind"] == 3, "component mesh/material kinds")
                if "visual" in obj:
                    direct |= set(obj["visual"].values())
                    check(entries[obj["visual"]["mesh"]]["Kind"] == 1 and entries[obj["visual"]["material"]]["Kind"] == 3, "visual kinds")
        check(direct == set(entry["Dependencies"]), "manifest exact direct dependencies")
        decoded, previous = [], None
        for i in range(deps[1]):
            identity_bytes, key = edges[i * 48:i * 48 + 16], edges[i * 48 + 16:i * 48 + 48]
            check(previous is None or previous < identity_bytes, "sorted unique DEPS")
            previous = identity_bytes
            identity = str(uuid.UUID(bytes=identity_bytes))
            check(entries[identity]["Key"] == key.hex(), "direct dependency key")
            decoded.append(identity)
        check(set(decoded) == direct, "body exact DEPS without transitive flattening")
    selected = set()
    def visit(identity, active):
        check(identity not in active, "package cycle")
        if identity in selected:
            return
        for dependency in entries[identity]["Dependencies"]:
            visit(dependency, active | {identity})
        selected.add(identity)
    schema = manifest["SchemaVersion"]
    check(schema in (1, 2), "manifest schema")
    root_key, startup_key = ("WorldRoots", "StartupWorld") if schema == 1 else ("LevelRoots", "StartupLevel")
    for identity in manifest[root_key]:
        check(entries[identity]["Kind"] == (4 if schema == 1 else 5), "root kind")
        visit(identity, set())
    check(selected == set(entries), "complete, exact root closure")
    check(manifest[startup_key] in manifest[root_key], "configured default is packaged")
    print("wire oracle passed: {} definitions, {} catalog entries, {} shaders".format(documents, len(entries), len(shaders)))


if __name__ == "__main__":
    # Same body/profile/edges: the semantic component alone distinguishes keys.
    for semantic, expected in ((1, "becc0afddd60e1a57b4d03a3c9fc8af065ca1b21e699594c75a1afdc65c1f225"),
                               (2, "c931dfa3a3d7f3ef4a0c0d63ae53779c8edec309f86c6f3c2fd5a6311dc2bfe0"),
                               (3, "217c7c19c7410cb354082fa700eb79f1d3866d52d24a2c0bb68a8b6cbcfca6a7")):
        canonical = component(b"JetWorldLevelCook/1") + struct.pack("<II", 5, semantic)
        canonical += component(b"LevelStreaming-Windows") + component(bytes.fromhex("0600000000"))
        canonical += struct.pack("<I", 0) + component(b"")
        check(hashlib.sha256(canonical).hexdigest() == expected, "semantic-schema key golden vector")
    vectors = [("0100", False), ("0101", True), ("020100000000000000", 1),
               ("040100000041", "A"), ("0500000000", []), ("0600000000", {}),
               ("06010000000700000076657273696f6e020100000000000000", {"version": 1})]
    for wire, expected in vectors:
        actual, offset = value(bytes.fromhex(wire))
        check(actual == expected and offset == len(bytes.fromhex(wire)), "scalar golden vector")
    nested = bytes.fromhex("06020000000a000000636f6d706f6e656e747305010000000602000000030000006b6579040600000063616d657261050000007363656e650601000000090000007472616e73666f726d06010000000b0000007472616e736c6174696f6e050300000003000000a09999b93f0300000000000000000300000000000000000700000076657273696f6e020300000000000000")
    check(hashlib.sha256(nested).hexdigest() == "8140e694eb6919e933334e842e293770decb99304163a121dbe087be861c19c1", "v3 nested golden digest")
    parsed, end = value(nested)
    check(end == len(nested) and parsed["version"] == 3 and parsed["components"][0]["scene"]["transform"]["translation"] == [struct.unpack("<f", struct.pack("<f", .1))[0], 0., 0.], "v3 nested golden values")
    for corrupt in (nested[:-1], nested[:23] + bytes([99]) + nested[24:], bytes.fromhex("06020000000100000061010001000000610100")):
        try:
            value(corrupt)
        except (AssertionError, ValueError, struct.error):
            continue
        raise AssertionError("corrupt nested DVAL accepted")
    if len(sys.argv) > 1:
        inspect(sys.argv[1])
    else:
        print("wire golden/corruption controls passed")
