# Game project layout

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-07.

Status: maintained under the [accepted decisions](Decisions/README.md).

Each `Projects/<Name>` owns Project.psd1, Source, Content, Config and Tests.
Public/Private source boundaries apply inside its game module. Content is authored
input with versioned identity sidecars; Config stores portable versioned defaults.
Binaries, Intermediate, DerivedData and Saved remain generated/ignored, including
cooked payloads, shaders, receipts and migration journals.

Sandbox and ContentValidation independently exercise Legacy, PlayObjects and
LevelStreaming. Both production LevelStreaming descriptors use schema 3 and direct
Level roots. Concrete type/codec registration and behavior remain project-owned.
Shared code moves only after two implemented consumers prove independence.

Game source consumes public Framework/Engine contracts, never FilamentBackend or
native headers. Logical content paths are project-relative, never machine paths.
Source World/Common/leaf identities remain preserved when new entry Levels are
created. Project removal must not delete another project's inputs.

See [authoring and migration](../Guides/level-authoring-and-migration.md),
[Windows](../Build/Windows.md), [Android](../Build/Android.md) and the
[project index](../../Projects/README.md) for operating procedures.
