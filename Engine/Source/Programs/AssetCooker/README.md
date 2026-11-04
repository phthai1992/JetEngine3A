# AssetCooker

The standalone C++17 host tool reads each project's Content/Source/Scene.jetsrc
scalar source and emits deterministic mesh, texture and material cooked v1 files,
an index, and a manifest with shader-key/layout recipes. It depends on Core and
Asset; runtime modules do not depend on this program and it receives no Forge API.

Run Scripts/Build/CookProjectContent.ps1 -Platform Windows (or Android). The
metadata-driven BuildAssetCooker.ps1 builds Binaries/HostTools/AssetCooker.exe.
Generated outputs stay under Intermediate, DerivedData or Saved. Files whose
bytes are unchanged retain their timestamp. Stable AssetIds are authored; keys
include typed data, settings and relevant dependency keys. Material keys include
the target platform and common shader ABI/source inputs. Unrelated mesh/texture
changes do not invalidate independent outputs.

The admitted JETSCENE1 source includes finite position/normal/UV vertices,
triangle indices, bounded RGBA8 pixels and material variant 1 or 2. Counts,
indices, duplicate IDs and trailing fields fail before publication. Encoding is
explicit little endian scalars, never native structs or SIMD bytes. Produced
bytes are validated through Asset before writing.

Generated composition selects a project factory, cooked identities/digests and
shader recipes. Windows staging and Android stored APK assets consume native
cooker outputs; deterministic fixture generation is test-only. Runtime has no
source importer or shader compiler. Tests/Integration/asset-cooker.ps1 verifies
repeat cooking, timestamps, dependency changes, platforms and invalid input.
<!-- module-contract-v1 -->
## Module ownership

AssetCooker owns offline deterministic cooking and dependency-key generation; runtime never imports source content.

## Module contract

The owning [contract source](Private/Main.cpp) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Invalid source/schema/platform selections fail the CLI and do not publish a successful partial package. Host-tool errors are separate from Runtime residency.

## Module compatibility

Cooked scalar wire encoding, content hashes and platform shader variants remain v1. No Forge dependency or runtime importer/compiler is added. Authority: [accepted decision](../../../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md).


Optional `--asset-set <key>` namespaces payload paths as `<Project>/<key>/...` and manifest/index names as `<Project>.<key>.*`. Keys match `[a-z][a-z0-9_]{0,63}`. The namespace does not participate in AssetId, ContentKey, digest or payload bytes. Omitting it preserves the original three-file paths/encoding. Framework/build tooling merges schema-2 technical sets and World/Level definitions; this tool never links SceneFramework.
