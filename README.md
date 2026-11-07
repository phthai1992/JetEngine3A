# JetEngine

Scope: repository entry. Owner: repository maintainer. Reviewed: 2026-11-07.

A native C++ engine with Windows/Android builds, engine-owned simulation and
explicit lifetime contracts over the pinned The Forge foundation.

Implemented: typed object/entity identity, hierarchy/extraction, native input,
reverse-Z rendering, bounded async content, real packet/fence retirement, checked
PlayObject lifecycle, direct Level roots and dynamic stream/preload management.
Sandbox and ContentValidation independently exercise all three compositions.

Start with [documentation](Docs/README.md), [Windows build](Docs/Build/Windows.md)
or [Android build](Docs/Build/Android.md). Read [agent rules](AGENTS.md) for changes.
Architecture decisions and the constitution govern boundaries; Unreal supplies
layering/vocabulary only. Generated output is ignored and disposable.

[Validation](Docs/Validation/README.md) separates current engineering checks from
[historical delivery/evidence](specs/README.md). Physical-device, thermal and race
limits are preserved. Planned modules are listed in the module map.
