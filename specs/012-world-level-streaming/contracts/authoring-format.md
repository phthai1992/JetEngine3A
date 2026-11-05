# Contract: World/Level Source, Startup and Authoring Tools

- Status: implemented under accepted ADR-0025; actual acceptance/limits in ../evidence/traceability.md
- Owner: SceneFramework/Framework WorldLevelTool and project/build owners
- Related: [spec](../spec.md), [data model](../data-model.md), [cooked content](cooked-content.md)

## A1 - Common source rules

.jetworld, .jetlevel and .meta files are TOML 1.0.0, UTF-8; optional UTF-8 BOM is
stripped once. Use toml++ v3.4.0 privately in the host tool, with
TOML_ENABLE_UNRELEASED_FEATURES=0 and upstream MIT notices retained. No TOML parser
or library types enter Runtime, Core or ordinary gameplay headers.

Reject unknown domain fields, duplicate keys/tables, unsupported versions, wrong
value types, invalid UTF-8, dates/times, infinities/NaNs and values outside the
document/plan limits. Custom data accepts booleans, signed 64-bit integers, finite
binary64 numbers, strings, arrays and tables; TOML has no null source value.
Common transform/projection numbers accept integer/float input but normalize to
finite float32 values and existing math validation. Quaternions are XYZW and
must pass the existing unit tolerance; derived matrices must remain finite.

Limits: each source/cooked World or Level <=1 MiB, display names <=128 UTF-8 bytes,
type keys <=96 ASCII bytes, local property keys <=64 UTF-8 bytes, any value string
<=4096 UTF-8 bytes, per-object custom data <=16 KiB canonical encoded bytes,
aggregate data per Level <=512 KiB, custom nesting <=8 and total value nesting <=16.
UUIDs are lowercase canonical nonzero 128-bit values; array order is meaningful.

## A2 - Sidecar identity

Each document has a sibling <filename>.meta with exactly these fields:

```toml
format = "jetasset"
version = 1
assetId = "79c77b44-ef79-4b40-a42a-5c1d29b90001"
kind = "world"
```

kind is world or level and must match the source. AssetId is unique in the merged
package; each Level's local object UUID is unique inside that document. Whole-Level
duplication issues a new AssetId and may retain local UUIDs; duplicating an object
inside one Level issues a new local UUID. No runtime identity is serialized.

Source paths below are project-relative, forward-slash Content paths, <=240 UTF-8
bytes. Reject absolute/drive/UNC paths, dot traversal, project-root escape, invalid
portable paths and case-folding collisions. Tooling resolves them through sidecars
to AssetIds. A supported move updates the source/sidecar and referring source
paths/configuration before reporting success; preserving a sidecar alone does
not magically repair path literals. External manual moves may require repair.

## A3 - World schema 1

Required: format=jetworld, version=1, nonempty name, persistentLevel path.
Optional: levels array (default empty), viewpoint table (default absent).

Each levels entry has exactly key, asset and startup. Keys match
[a-z][a-z0-9_]{0,63}; persistent is reserved. startup is active or unloaded.
Max 16 total slots including persistent. Keys and referenced Level AssetIds are
unique within the World in v1. Nested World/Level references are forbidden.

```toml
format = "jetworld"
version = 1
name = "Default"
persistentLevel = "Content/Levels/Common.jetlevel"

[[levels]]
key = "room_a"
asset = "Content/Levels/RoomA.jetlevel"
startup = "active"

[[levels]]
key = "room_b"
asset = "Content/Levels/RoomB.jetlevel"
startup = "unloaded"

[viewpoint]
level = "persistent"
object = "44f8e731-36b0-4307-a60b-9ff452640001"
verticalFovRadians = 1.0
nearPlane = 0.1
farPlane = 1000.0
```

Persistent is implicitly required/active. Every active initial slot is required.
At most four slots including persistent may be initially active, matching the
four retained-plan limit; additional declared levels can activate later.
The optional viewpoint must reference an object in a required initial level and
pass existing inverse-view/projection checks. Absent viewpoint means no World
draw until explicitly selected; no implicit last-loaded camera fallback.

## A4 - Level schema 1

Required root fields: format=jetlevel, version=1, nonempty name, dependencies
array and objects array. For an empty population, write objects=[]; for a populated
array, use [[objects]] rather than also declaring objects=[]. dependencies is a
unique array of AssetIds for custom data; visual dependencies are inferred too.
V1 dependencies may refer to existing mesh/texture/material content, not nested
World/Level content or runtime object identities.

```toml
format = "jetlevel"
version = 1
name = "Common"
dependencies = []

[[objects]]
id = "44f8e731-36b0-4307-a60b-9ff452640001"
type = "jet.scene.object"
dataVersion = 1
name = "MainCamera"
updateEnabled = false
visible = true

[objects.transform]
translation = [0, 0, 0]
rotation = [0, 0, 0, 1]
scale = [1, 1, 1]

[objects.data]
```

Every object requires id/type/dataVersion/name/transform/updateEnabled/visible/data.
Type key matches [a-z][a-z0-9_.-]{0,95}; dataVersion is a positive uint32.
transform requires exactly translation[3], rotation[4], scale[3]. Optional visual
requires both mesh and material AssetIds; absence means no visual. Camera objects
need no special component/base class: the proposed jet.scene.object is a simple
registered PlayObject with empty version-1 data. Concrete project types use their
own keys/codecs. All object names are labels and need not be unique.

The starter RoomA contains a visible object with translation [0,0,3] and project-
owned mesh/material IDs. Common supplies the selected viewpoint. ContentValidation
uses its own independently authored assets/types; no engine-owned game content is
created merely to share a template.

## A5 - Configuration, roots and source/runtime separation

Config/DefaultEngine.ini is a narrow schema, not a complete Unreal config port:

```ini
[Worlds]
GameDefaultWorld=Content/Worlds/Default.jetworld
EditorStartupWorld=Content/Worlds/Default.jetworld
```

UTF-8, LF/CRLF; trim spaces around section/key/value. Blank lines and full-line
comments starting # or ; are accepted. No inline comments, interpolation, includes,
environment expansion, executable values or array syntax. [Worlds] appears once;
GameDefaultWorld appears exactly once and is nonempty; EditorStartupWorld appears
at most once. Unknown sections/keys and duplicate keys fail. Values are unquoted
project-relative portable paths. Only project defaults are supported in v1; no
user/platform override hierarchy is implied.

The selected new composition uses Project.psd1 schema 2 with existing build/factory
fields, separate LevelStreamingApplicationHeader/LevelStreamingApplicationFactory
selection, and optional AdditionalWorldRoots string array. Preserve the existing
ApplicationHeader/ApplicationFactory selections for PlayObjects; the new profile
must not repoint them. Those roots are packaging
metadata only, not another startup setting. Each selected factory header is a
thin declaration using only
graphics-free Engine-owned boot/source/result types, like the existing checked
application entry; Framework/game authoring includes stay in the project's .cpp.
This preserves the existing composition-root boundary rather than leaking
SceneFramework types into Launcher. Schema 1 remains supported for
Legacy/PlayObjects. Effective roots are GameDefaultWorld plus AdditionalWorldRoots,
deduplicated by AssetId; every root's persistent and declared streamed Levels and
their dependency closure are included, even startup=unloaded. Optional editor
selection is structurally validated but is not a package root unless separately
included. Packages cannot travel to undeclared/excluded Worlds.

For technical content, schema 2 also requires a nonempty
LevelStreamingCookSources array of {Key, Source} records for the new profile.
Key matches [a-z][a-z0-9_]{0,63}, is unique after case folding and contains no path
separator. Source is a project-relative Content/Source/*.jetsrc path resolved
inside the same project. Each input keeps the existing JETSCENE1 technical schema
and authored IDs; duplicates across input sets fail. Preserve CookSource and its
three legacy outputs for Legacy/PlayObjects instead of repointing them.

Engine AssetCooker gains an optional --asset-set <Key> selector, independent of
Framework. Its omission preserves existing <Project>/mesh|texture|material.jec and
<Project>.manifest.json/.index.txt outputs byte-for-byte for unchanged inputs.
With the selector, outputs use <Project>/<Key>/mesh|texture|material.jec and
<Project>.<Key>.manifest.json/.index.txt, avoiding cross-input overwrites. The key
is an output namespace, not asset identity or a new input to technical content
hashes. Build tooling invokes each declared input, validates before publication,
then merges technical sets and World/Level definitions by AssetId and dependency
closure. The selected runtime catalog remains <=64 files. Shader recipes dedupe
by shader ContentKey with matching layout/variant/path; compile/stage every recipe,
still <=2 shaders. The host cooker never links SceneFramework.

Generation resolves the game default to a lower-owned immutable boot descriptor
passed through the checked application-source factory. It never reads startup
from the legacy callback in LevelStreaming mode. Source settings remain authored
authority; users edit no C++ to select a file. Normal regeneration/cook/package is
needed to update a shipped selection. Runtime receives catalog AssetIds and binary
documents; it neither executes PowerShell nor imports TOML/INI source files.

## A6 - Explicit type configuration and dependency check

Registration contains persistence key, exact data version, existing ClassInfo and
pure validate/decode/dependency functions plus owner-thread typed-construction
functions used only during admitted activation, never preflight. The registry is
session-owned and bounded by existing 128-type limits. Duplicate keys/versions
with conflicting descriptors reject. One descriptor may decode constructor-only
types through PlayLevel.Create<T>(spawn,config). No member/property discovery,
ClassInfo change, arbitrary dynamic symbols, script execution or code generation.

Preflight has no object/World mutation authority. It decodes owned configuration
before constructors and verifies returned asset dependencies are a subset of the
Level's declared/inferred dependencies. Tools validate structural data and explicit
dependency closure without linking a project; a project-linked content-check seat
uses actual codecs before release acceptance and in runtime preflight. Unknown
type/version/key fails; no best-effort skip/defaulting or automatic source migration.


Decoder allocation contract: SceneFramework supplies a call-borrowed
PlanDecodeContext backed only by the existing charged plan pool; it adds no Core
allocator service. All supported decoder output and temporary allocations reserve
aligned native bytes (including allocator/block overhead) through that context
before allocation. Bounded result/diagnostic metadata remains charged to the
existing Framework metadata allowance; input-sized error strings cannot bypass
the data budget. Uncharged configuration heap allocation, retained input/provider pointers or
escaping decoded configuration are outside the codec contract.

PreparedLevel uniquely owns the allocated configuration blocks and registered
noexcept configuration-destruction callbacks. On decode error/exception, destroy
completed configuration values once and release all partial reservations before
reporting failure. Admission failure returns CapacityExceeded before any gameplay
constructor. Construction borrows the decoded config only for that call: it copies
values into object-owned state and cannot move arena-backed storage into the
object or retain its views. The plan runs its config destructors before releasing
blocks after construction/rollback. Object-owned nested allocations remain the
separately reported game allocation category, not a hidden extension of this pool.

## A7 - Implemented host CLI

WorldLevelTool is the Framework-owned host target built by
Scripts/Build/BuildWorldLevelTool.ps1. Commands below are implemented; source/cook
and real-codec evidence is indexed in the feature's Phase 8 traceability.

| Command | Inputs and result |
|---|---|
| create-starter | --project-root, --mesh-id, --material-id; create default World/Common/RoomA/RoomB + sidecars and config, refuse existing destinations. |
| new-level | --project-root, --path, --name; empty valid Level and new sidecar identity. |
| duplicate | --project-root, --source, --destination; new asset identity, no overwrite. |
| move | --project-root, --source, --destination; preserve sidecar identity, update referring World/config/root paths and refuse overwrite. |
| validate | --project-root; structural schemas/settings/identity/dependency closure, no gameplay construction. |
| canonicalize | --project-root, --path; validate then identity-preserving canonical source replacement only if bytes change. |
| cook | --project-root, --platform Windows/Android, --asset-manifest, --out; deterministic World/Level payloads and mergeable manifest. |

Host failures return nonzero with path/field/type/version provenance and publish
no successful partial package. Outputs stay under Intermediate/DerivedData/Saved;
source creation/save is explicit and stays within project Content/Config. Write
validated temporary siblings, publish sidecar as the new-pair commit marker,
and report incomplete pairs after interruption instead of fabricating IDs. Saving
an existing document keeps its sidecar unchanged and atomically replaces only
validated source bytes. Starter config is published after all its content pairs.
Canonicalization may remove comments/reformat; it promises semantic/identity/order
preservation, not a lossless text editor. Output timestamps stay unchanged when
encoded bytes do not change. Preserve previous successful cook outputs on failure.
