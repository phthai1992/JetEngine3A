# Accepted target contract: sectioned mesh content

Status: Accepted target, 2026-11-12; governed by [ADR-0028](../../../Docs/Architecture/Decisions/0028-mesh-sections-and-model-composition.md).
Owners: Asset, AssetCooker, RenderCore and host/package integration.
Old [cooked contract](../../../Docs/Architecture/Contracts/cooked-content.md)
retains implemented predecessor behavior; its separate ADR-0028 target section
identifies the accepted successor, whose implementation is pending.

## Version dispatch and compatibility

| Input | Output / reader |
| --- | --- |
| Existing JETSCENE1 .jetsrc | Existing JETCOOK1/schema1 mesh/texture/material and original keys/paths |
| New JETMESH2 .jetsrc | New JETCOOK3/envelope3 Mesh(kind1) only |
| Existing documents | Existing JETCOOK2/envelope2, DVAL1, kind4/5 semantics1..3 |
| New model/Level | JETCOOK2/envelope2, DVAL1, kind6/semantic1 and kind5/semantic4 |

Never add optional chunks to an old mesh or route old source through the new key
recipe. Unknown magic/version/kind combinations reject. Texture/material/shader
encodings and the two existing unlit variants remain unchanged.

## JETMESH2 source grammar

Host-only whitespace-delimited classic-locale text, no trailing fields.
Newlines are whitespace; the sequence below is grammar notation, not a complete
runnable geometry file. The .jetsrc contains the authored mesh UUID, as existing
technical sources do; model identities use separate sidecars.

```text
JETMESH2
mesh <canonical nonzero UUID>
vertices <positive vertexCount>
<vertexCount rows: position.xyz normal.xyz uv.xy as finite float32>
indices <positive indexCount divisible by 3>
<indexCount unsigned vertex indices>
slots <slotCount 1..32>
<slotCount rows: slotKey defaultMaterialUUID-or-none>
sections <sectionCount 1..32>
<sectionCount rows: firstIndex indexCount slotKey>
```

Keys match [a-z][a-z0-9_]{0,63}. Duplicate keys and unknown section keys reject.
Every used slot has a nonzero material default of kind Material in the supplied
catalog. An unused slot may use none; every other nonzero default is validated.
No image/material body is embedded in JETMESH2.

Counts remain bounded by current source/payload/profile limits before reserve/
allocation. Index encoding is uint16 if all indices fit, otherwise uint32.
Slots canonicalize by key; section slot keys become indices in that sorted table.
Sections canonicalize by firstIndex; each first/count is divisible by three and
rows exactly partition [0,indexCount), with checked sums.

## JETCOOK3 binary layout

Little endian, no native struct dumps/pointers. Header size 96, table offset96,
five 32-byte chunk rows, body starts at256. Reserved fields zero. Total length,
expected ID/key/kind/digest and all ranges validate before exposing a borrowed view.

Header field layout is the existing 96-byte envelope shape, except magic is
ASCII JETCOOK3 (8 bytes), envelopeVersion is3, kind is1 and chunkCount is5.
Chunk row is tag:u32,count:u32,offset:u64,length:u64,stride:u32,auxiliary:u32.
Chunk/data order is exactly the following, with no padding/trailing bytes:

| Tag | Count / stride / auxiliary | Encoding |
| --- | --- | --- |
| 1 | vertexCount / 32 / 0 | Existing eight finite float32 values per vertex |
| 2 | indexCount / 2 or4 / 0 | In-range triangle indices |
| 6 | slotCount / 80 / 0 | key[64] then default material UUID[16] |
| 7 | sectionCount / 16 / 0 | firstIndex:u32,indexCount:u32,slotIndex:u32,reserved:u32=0 |
| 0x53504544 (DEPS bytes) | dependencyCount / 48 / 0 | UUID[16]+ContentKey[32], sorted, unique |

A key shorter than64 bytes is zero-padded; after its first zero all remaining key
bytes must be zero. A 64-byte key has no terminator and is read with an explicit
bound. Slots are strictly sorted by decoded key. Sections are sorted by firstIndex
and cover all indices once; slotIndex<slotCount. The section table describes index
ranges, not distinct vertex arrays or gameplay nodes.

Direct DEPS is exactly the sorted union of nonzero slot default material IDs with
their catalog keys, including unused defaults. Repeated material IDs appear once.
A zero-length DEPS is structurally allowed by the envelope rules, but a valid
nonempty sectioned mesh with required defaults necessarily has at least one row.
Only this trailing DEPS chunk may be empty. Generic and typed validation apply in
both sequential and captured-worker Asset paths.

Mesh-slot/section metadata is immutable and borrowed with the payload view.
A provider or GPU store retaining metadata copies it into its charged storage
before releasing the payload; components/packets retain no borrowed CPU pointer.

## New mesh ContentKey

SHA-256 of concatenated length-prefixed fields, in order:

1. Bytes domain ASCII JetMeshSectionsCook/1.
2. Authored mesh UUID[16].
3. Kind:u32=1 and envelopeVersion:u32=3.
4. Target platform UTF-8 bytes.
5. Canonical vertex bytes, canonical encoded index bytes and index stride:u32.
6. Canonical slot bytes and canonical section bytes.
7. dependencyCount:u32 and canonical DEPS bytes.

Each byte field (including fixed UUID and domain) uses u64 byteLength then bytes;
u32 scalars are little endian without a length prefix. Empty byte fields carry
explicit zero length. Geometry floats use the same finite binary32 encoding as
the old cooker. Digest is SHA-256 of final payload and is stored in the manifest.
No self-hash, upstream SIMD layout or runtime/device ID participates.

Changing slot source order without changing keys/mapping preserves canonical
bytes/key. Editing geometry, a default material/key, section mapping or a dependency
key changes this recipe and dependent keys. Default-material changes can produce
a new qualified mesh version; no cross-version geometry dedup guarantee is made.

## Cooker/publication contract

AssetCooker gains JETMESH2 dispatch and a new --asset-manifest input for referenced
technical material metadata/keys. Existing --source/--project/--platform/--out/
--asset-set/--shader-root invocation stays valid for JETSCENE1.

For JETMESH2 the dependency catalog must match target/profile, contain every
referenced material and its closed texture/shader dependencies, and pass ID/key/
kind/digest/path checks. Output is a closed technical manifest containing the new
mesh and selected dependency closure, with the existing schema1 entry shape.
Preserve dependency descriptors and bytes. If input/output roots differ, stage
the needed dependency payloads by their validated relative paths; never rewrite
input source. Conflicting IDs/paths/keys reject before replacing successful output.

Build cooking becomes two-pass: cook old independent material/texture sets first,
merge their immutable technical catalog, then cook sectioned mesh sets against
that catalog. Existing JETSCENE1 sets still require exactly three authored outputs;
remove that assumption only for the explicitly new source kind. Merge shared
dependency descriptors only when ID/key/digest/kind/path/size agree exactly;
duplicate authored mesh definitions or conflicting descriptors remain errors.
Resolve the final closed package before transactional publication.

Material defaults are package/key dependencies. GPU/Level residency uses only
resolved materials for used slots, never an unconditional traversal of all mesh
DEPS. Refer to [model projection](model-authoring.md).

## Rejection oracles

Corrupt magic/schema/kind, extra/missing chunks, invalid length/offset/stride,
nonzero reserved values, malformed/sorted/duplicate keys, 33rd slot/section,
bad triangle partition, vertex out-of-bounds, nonfinite scalar, overflow,
wrong default kind, or mismatched exact DEPS all produce DataInvalid/Unsupported
as appropriate. Exceeding configured byte/count capacity produces CapacityExceeded.
Tests preserve old golden bytes/keys and compare source and runtime corrupt inputs.
