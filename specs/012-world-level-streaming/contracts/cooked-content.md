# Contract: Cooked World/Level Content and Catalogs

- Status: implemented under accepted ADR-0025; actual acceptance/limits in ../evidence/traceability.md
- Owner: Asset envelope/catalog; SceneFramework semantic body; Framework WorldLevelTool
- Related: [authoring](authoring-format.md), [resource contract](resource-lifetime.md)

## C1 - Compatibility

Keep JETCOOK1/schema 1/kinds 1..3 and existing mesh/texture/material bytes unchanged.
New World/Level payloads use JETCOOK2/schema 2/kinds WorldDocument=4 and
LevelDocument=5. Reject unsupported magic/schema/kind combinations explicitly;
schema 1 kind 4/5 is invalid. A new runtime supports old content through a narrow
three-file compatibility bridge; an old runtime need not read new packages.

The new domain body schema is version 1 independent of envelope 2. Source/cooker,
semantic schema and codec-data versions are explicit. Changing a wire/semantic
contract requires versioning and recook; no native ABI or raw memory compatibility.

## C2 - Envelope schema 2

All integers are unsigned little endian unless stated. All reserved fields are
zero. Offsets/lengths refer to the complete file. Header size is exactly 96 bytes.

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 8 | ASCII JETCOOK2 |
| 8 | 4 | envelopeVersion=2 |
| 12 | 4 | headerBytes=96 |
| 16 | 16 | AssetId raw canonical UUID bytes |
| 32 | 32 | ContentKey |
| 64 | 8 | totalBytes, exact file length |
| 72 | 8 | chunkTableOffset=96 |
| 80 | 4 | chunkCount=2 |
| 84 | 4 | kind=4 or 5 |
| 88 | 8 | reserved=0 |

Each 32-byte chunk record has tag:u32, count:u32, offset:u64, length:u64,
stride:u32, auxiliary:u32. Its tag bytes spell ASCII DVAL or DEPS. Table order is
DVAL then DEPS. Data follows in that order with no padding/trailing data.

- DVAL: count=1, stride=0, auxiliary=1 (value encoding version), nonzero length.
- DEPS: count<=64, stride=48, auxiliary=0; length=count*48. An empty DEPS is
  explicitly allowed with zero length at end-of-file; no other empty chunk is.
- A DEPS entry is AssetId[16] + dependency ContentKey[32], sorted by AssetId bytes,
  unique and nonzero. Dependencies must exist in the selected catalog and match
  their declared keys. World DEPS contains exactly the unique direct persistent/
  streamed Level IDs (kind 5). Level DEPS contains exactly declared custom IDs plus
  inferred mesh/material IDs (kinds 1..3). Do not flatten inherited material textures
  or a Level's technical dependencies into its parent; package traversal handles
  those edges. SceneFramework recomputes exact World/Level sets/kinds from the
  decoded body; tooling checks complete package cycles and closure.

Asset verifies expected ID/key/kind/size/digest, multiplication/offset overflow,
table/data bounds, non-overlap, reserved bits and maximum payload length before
publishing an envelope view. It does not interpret object/type/viewpoint fields.
The SHA-256 digest of the entire file is in the manifest, not a self-hashing header.
Asset's envelope validator checks structural DEPS ordering/bounds; its session
service validates declared ID/key pairs against immutable catalog metadata (copied
into captured work when necessary). Neither parses gameplay body semantics.

## C3 - Canonical value body version 1

DVAL is one value and consumes its entire byte range. Every value starts with one
tag byte; lengths/counts below are u32 little endian. There is no alignment padding.

| Tag | Payload |
|---:|---|
| 1 | Boolean u8, exactly 0 or 1 |
| 2 | Signed two's-complement int64, little endian |
| 3 | IEEE-754 binary64 little endian, finite only |
| 4 | UTF-8 string byteLength + bytes, no terminator |
| 5 | Array elementCount + that many encoded values, in semantic order |
| 6 | Table pairCount + ordered pairs of keyByteLength/key UTF-8 bytes/value |

Table keys are strictly increasing by UTF-8 byte order and unique. No null,
date/time, native pointer, opaque object or extension tag exists. Unknown tag,
invalid UTF-8, non-finite number, extra bytes, count overflow or excess depth fails.
Total value nodes <=131072 and strings obey the source/domain byte limits; native
decoded allocations must also fit the 4 MiB aggregate plan reservation before
allocation. Encoded byte limits are not permission for larger native storage.

World/Level tables have the fields from authoring schema 1. The cooked world uses
AssetId strings instead of source paths for persistentLevel and levels[].asset;
other values retain their domain meaning. Common transforms/projection normalize
to finite float32 semantics then encode as binary64 values; custom data preserves
its TOML integer/float distinction. Source-only path/debug metadata is omitted.
SceneFramework checks exact root format/version, all fields/types/IDs/limits,
dependencies and codec data before producing a PreparedLevel. Runtime does not
parse a JSON/TOML string embedded inside the binary envelope.

Minimal scalar golden vectors for encoder/decoder tests:

| Value | Hex |
|---|---|
| false | 0100 |
| true | 0101 |
| int64 1 | 020100000000000000 |
| string A | 040100000041 |
| empty array | 0500000000 |
| empty table | 0600000000 |
| table version=1 | 06010000000700000076657273696f6e020100000000000000 |

These are normative wire examples. Registered WorldLevelEnvelope/DocumentCodec
tests and independent source/cook fixtures cover the actual golden bytes,
header/chunk/dependency hashing and corrupt vectors; see Phase 8 evidence.

## C4 - Keys, closure and publication

Compute ContentKey as SHA-256 of length-prefixed components in this order:
ASCII JetWorldLevelCook/1, domain-kind u32, semantic-schema u32=1, target profile
UTF-8 string, canonical DVAL bytes, dependencyCount u32 and ordered DEPS bytes.
Each variable byte component is preceded by u64 byte length. Binary scalar fields
are little endian. In particular, dependencyCount is followed by u64 DEPS byte
length and then the DEPS bytes (including an explicit zero length for no edges).
Codec dataVersion is part of DVAL; changing codec semantics
requires an explicit version/migration rather than relying on runtime code hashes.

Canonical table formatting/order/comments do not affect keys. Object/declaration
array order does. Dependency key changes invalidate consumers recursively through
their keys. World DEPS is the exact direct set of declared Levels, including
initially unloaded. Level DEPS is the exact direct union of explicit dependencies
and inferred visual mesh/material IDs. Material-to-texture edges remain in the
technical manifest. The package closure recursively traverses these direct edges;
only a texture explicitly declared by a Level appears in that Level's DEPS. Runtime
can validate the World/Level direct set from its body without waiting for optional
visual material bytes. No implicit transitive flattening or extra DEPS entries.
No successful manifest is published until the complete closure validates.

The Framework tool emits definition payloads/manifests; Engine AssetCooker emits
existing technical payloads. Build tooling merges selected-project entries by
AssetId and checks duplicates, case/path collisions, hashes/kinds/size and closure.
Out-of-root source references are rejected before reading/cooking.
Multiple technical input sets use the optional AssetCooker --asset-set namespace
and LevelStreamingCookSources metadata specified in the authoring contract. They
must not overwrite one another or alter legacy one-source output/key behavior.
Merge/deduplicate both material shader variants before compiling/staging them;
the two-shader limit and 64-file cap apply to the merged selected closure.

## C5 - Immutable catalog and compatibility bridge

Replace fixed three-element assumptions with immutable counted file/shader views,
hard cap 64 file records and two shader records for the selected package. Catalog
storage is owned by the application/composition root and outlives all sessions.
Count/length validation precedes copying into current service hard arrays.
Shader layout/key validation and existing material variants remain unchanged.

Preserve the legacy three-file initializer/loader meaning by translating its
mesh/texture/material entries into the counted catalog. Existing consumers must
not select new content by array index. Update visual admission, shader lookup,
merged manifests, composition generation, Windows staging and APK assets in both
graphs. All new kinds/configs require full same-source native rebuilds; no mixed
old/new public ABI promise. Runtime/Asset never links a cooker or SceneFramework.
