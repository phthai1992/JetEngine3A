# Cooked content contract

Scope: persistent technical/semantic bytes and package selection. Owner: Asset/AssetCooker/SceneFramework/WorldLevelTool.
Reviewed: 2026-11-18. Authority: ADR-0016, 0025, 0026, 0027 and 0028 in the [index](../Decisions/README.md).
Existing wire sections describe the baseline; the ADR-0028 extension section below
documents the implemented `JETMESH2`/`JETCOOK3`, `ModelDocument` (`kind = 6`), and opt-in Level semantic `v4` formats.

Source assets and sidecar AssetIds are authored input. Host tools alone parse
TOML/INI and cook deterministic platform bytes. Runtime reads cooked content,
never source files. AssetCooker owns technical mesh/texture/material cooking;
Framework tools own Level/World schemas, registered codecs and constructor settings.

JETCOOK1 technical readers remain compatible. JETCOOK2 envelope version 2 and DVAL
encoding version 1 are independent of Level semantic version 1/2/3. Kind 4 is
WorldDocument; kind 5 is LevelDocument. Validate bounds, endian/scalar encodings,
digest, ID/key/kind and exact direct DEPS before publishing output. Unsupported
semantics require recook, never reinterpretation of native memory.

The byte layouts below, the current [semantic decoder](../../../Framework/Source/SceneFramework/Private/CookedLevelDocument.cpp)
and executable Asset/SceneFramework tests define the wire contract.
Keys change with semantic/dependency inputs; unchanged v1 and technical
inputs retain their bytes/keys.

Level schema 2 adds optional local viewpoint and 0..3 initial Level references.
Direct DEPS is the sorted union of technical population dependencies and direct
initial references. Do not flatten transitive edges. Asset validates generic
kind-5 -> kinds 1..3/5 edges; SceneFramework validates semantic restrictions and
codecs. Reject cycles, duplicates, wrong kinds and missing/mismatched records.
Streaming/preload validates opening metadata but does not recursively activate it.

Schema-3 project selection uses GameDefaultLevel/AdditionalLevelRoots. Level-root
manifests use schema 2 with StartupLevel/LevelRoots; old schema-2 World-root projects
and schema-1 manifests keep World field meanings. Mixed modes reject. Package
membership includes startup and manual roots plus closure; zero kind-4 records is
valid. Residency holds only requested population/technical demands.

Per-project counted catalogs cap at 64 files and two deduplicated shader recipes.
Cooking is transactional under ignored roots; validate closure before replacing a
successful package. Equal inputs retain bytes, membership and unchanged timestamps.
Source identities and explicit migration are described in the
[authoring guide](../../Guides/level-authoring-and-migration.md).

## JETCOOK1 technical encoding

The 96-byte header is: magic `JETCOOK1` (8 bytes); schema u32=1; header bytes
u32=96; AssetId (16 UUID bytes in canonical string order); ContentKey (32 bytes);
total file length u64; table offset u64=96; chunk count u32; kind u32 (1 mesh,
2 texture, 3 material); reserved u64=0. IDs are nonzero. Unsupported schema/kind,
nonzero reserved bytes, mismatched ID/key/kind/length or integrity digest reject.

Each 32-byte chunk record is tag u32, count u32, absolute offset u64, length u64,
stride u32, auxiliary u32. Ranges follow the complete header/table, fit the file,
and never overlap. At most 64 chunks are accepted, additionally bounded by input
length and the caller's payload/count/dimension limits before any allocation.

- Mesh: exactly two chunks, tags1/2. Tag1 is count vertices, stride32, auxiliary0:
  eight float32 values position.xyz, normal.xyz, uv.xy. Tag2 is triangle indices,
  stride2 or4, auxiliary0. Length is count*stride; indices are in range and index
  count is a positive multiple of3. Every vertex scalar is finite.
- Texture: metadata chunk tag4/count1/stride32/auxiliary0 contains eight u32:
  width, height, mip count, format1 (RGBA8), colour space0 linear/1 sRGB, then
  three zero reserved values. Subsequent tag3 records are ordered mip0..N-1 in
  auxiliary; count is mip height and stride is explicit row bytes, at least
  mipWidth*4. Length equals rowBytes*height. Dimensions/counts are checked before
  multiplication. Partial mip chains from level0 are allowed; holes are not.
- Material: one tag5/count1/stride0/auxiliary0 chunk. It contains layout key u64,
  variant u32, texture count u32, shader-variant key (32 bytes), then texture UUIDs.
  Variant/layout1 is unlit vertex colour with zero textures. Variant/layout2 is
  unlit textured with exactly one nonzero texture ID. Unknown layouts reject.

`CookedPayloadView` borrows immutable input storage and remains valid only while
that storage is retained. Validation uses a bounded stack chunk table, not
untrusted-sized allocations. Byte-source requests likewise retain a bounded
source-owned chunk until explicit terminal acknowledgement/release; Poll does
not transfer allocation ownership or expose native stream/mount values.
## JETCOOK2 envelope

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
  streamed Level IDs (kind 5). Level-v1 DEPS contains declared technical IDs plus inferred mesh/material IDs
  (kinds 1..3). Level-v2 adds its direct initial Level references (kind 5). Do not flatten inherited material textures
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

## DVAL encoding version 1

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

World tables and Level-v1 tables use semantic schema 1; Level-v2 adds the
main-only opening metadata described above. The cooked world uses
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
header/chunk/dependency hashing and corrupt vectors in the registered native suites.


## ContentKey recipe

Hash length-prefixed components in order: ASCII JetWorldLevelCook/1, domain-kind
u32, actual semantic-schema u32 (1, 2 or 3), target UTF-8, canonical DVAL bytes,
dependencyCount u32 and ordered DEPS bytes. Variable byte fields use u64 lengths;
scalars are little endian. Include explicit zero DEPS length. Codec dataVersion
is in DVAL. Formatting/comments/table source order do not change canonical keys;
object/declaration array order and dependency keys do.

## Level-v3 composition and pending migration

ADR-0027 adds Level semantic version 3 through SceneFramework codecs and
WorldLevelTool source/cook support and a later explicit migration. Ordered component declarations,
same-owner scene graphs and an explicit owner-UUID/camera-key viewpoint are
semantic data, never Asset/ObjectRuntime reflection. V3 rejects legacy object
visual fields; component mesh/custom direct dependencies must be explicitly
declared. Built-in scene/lens fields normalize to binary32-as-binary64, without
rounding arbitrary custom values.

JETCOOK2 envelope 2, DVAL 1, JETCOOK1 technical payloads, AssetKind, project schema 3
and manifest formats stay unchanged. The existing ContentKey recipe receives
actual semantic-schema 3; v1/v2 golden bytes/hashes remain unchanged. T070–T079
implement the decoder, codec/Host composition bridge and cooker foundation; see
[scoped checkpoint](../../../specs/014-playobject-components/evidence/authored-components-foundation.md).
Explicit LevelUpgradeV3 remains pending and uses distinct schema-2 migration plans/receipts/journals;
schema-1 World migration stays intact. Exact grammar/guards are in the
[Level-v3 design](../../../specs/014-playobject-components/contracts/level-format.md),
with lifetime/accounting in [Level management](level-management.md).

## Mesh sections and model composition (ADR-0028, Feature 015)

**Implemented in [CookedPayload](../../../Engine/Source/Runtime/Asset/Public/CookedPayload.h), [ModelDocument](../../../Framework/Source/SceneFramework/Public/ModelDocument.h), AssetCooker, and WorldLevelTool.**

`AssetCooker` and `Asset` add `JETMESH2` -> `JETCOOK3` sectioned meshes; `SceneFramework` and `WorldLevelTool` add `ModelDocument` (`kind = 6`, `JETCOOK2`/`DVAL` version `1`, semantic `1`) and opt-in Level semantic schema `4`. Model source pairs use `.jetmodel` and `.jetmodel.meta` (`jetasset/1`, `kind = 'model'`). `JETSCENE1`, `JETCOOK1`, `Level-v1..v3`, and default CLI/manifest modes preserve their exact bytes and `ContentKey` recipes; package closure (`packageDeps`) remains separate from `effectivePopulationDemands`.

Authority: [ADR-0028](../Decisions/0028-mesh-sections-and-model-composition.md). Guides and evidence: [mesh and model authoring](../../Guides/mesh-and-model-authoring.md), [traceability](../../../specs/015-mesh-model-composition/evidence/traceability.md), and [us5](../../../specs/015-mesh-model-composition/evidence/us5.md).
