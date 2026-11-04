# WorldLevelTool

Build with `Scripts/Build/BuildWorldLevelTool.ps1`; the result is `Binaries/HostTools/WorldLevelTool.exe`. Commands are create-starter, new-level, duplicate, move, validate, canonicalize and cook; exact options are in the [authoring contract](../../../../specs/012-world-level-streaming/contracts/authoring-format.md). Source operations are explicit. Existing destinations are refused; incomplete source/sidecar pairs are errors.

## Module ownership

WorldLevelTool owns host-only strict TOML/INI/sidecar parsing, identity-preserving source edits and deterministic World/Level cooking. It consumes public SceneFramework and Asset contracts and never owns runtime gameplay, GPU resources or a project registry. Pinned toml++ v3.4.0 and MIT notices remain a private Windows host capability.

## Module contract

The [CLI](Private/Main.cpp) accepts checked project/output roots and returns nonzero failures with source/field provenance. WorldLevelTool validates the complete dependency closure before staged package publication. [Wire semantics](../../../../specs/012-world-level-streaming/contracts/cooked-content.md) specify canonical DVAL, exact direct DEPS and length-prefixed SHA-256 components, including DEPS bytes. Repeated identical cook outputs preserve bytes and timestamps. Source pairs publish their sidecar last; canonical save preserves identity and array order, and move updates World/config/root referencers.

## Module errors

Unknown/duplicate keys, invalid UTF-8, unsupported source versions, malformed identity/path, case collisions, invalid defaults, wrong dependency kinds and incomplete pairs reject without fallback. A failed cook preserves the previous successful package. Interrupted temporary/backup directories require inspection. Structural host checks do not replace project-linked codec preflight or actual GPU/device evidence.

## Module compatibility

[Accepted ADR-0025](../../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md) authorizes this Framework host program after the two project proofs. Engine AssetCooker remains independent; optional technical namespaces do not change v1 keys or bytes. No parser/library types enter Runtime or ordinary gameplay headers.
