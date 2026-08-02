# Game Project Layout

## Status

- Maturity: required initial convention
- Scope: directories under `Projects`
- Last reviewed: 2026-08-02

## Standard layout

```text
Projects/<ProjectName>/
├─ README.md
├─ Source/
│  └─ <ProjectName>/
│     ├─ Public/
│     ├─ Private/
│     └─ Tests/
├─ Content/
│  ├─ Scenes/
│  ├─ Models/
│  ├─ Materials/
│  ├─ Textures/
│  ├─ Animations/
│  ├─ Audio/
│  ├─ Shaders/
│  └─ Scripts/
├─ Config/
├─ Tests/
├─ Binaries/       Generated and ignored
├─ Intermediate/   Generated and ignored
├─ DerivedData/    Generated and ignored
└─ Saved/          Generated and ignored
```

## Directory ownership

- `Source` contains game-owned native source only.
- `Content` contains source assets and authored scene data.
- `Config` contains versioned defaults, not machine-local settings.
- module-local `Tests` target source-level behavior.
- root project `Tests` target content validation, launch, packaging, and integration.
- `Binaries`, `Intermediate`, `DerivedData`, and `Saved` are generated and disposable.

## Game source rules

- Start with one primary game module.
- Game source may depend on Framework and approved Engine public contracts.
- Game source must not include The Forge or `ForgeBackend`.
- Reusable code moves to Framework only after it is proven independent of the game.
- Project-specific abstractions must remain in the project even if their names sound generic.
- Content paths use project-relative logical identifiers rather than absolute filesystem paths.

## Content rules

- `Content` stores authoring inputs, not cooked platform output.
- Imported metadata must be deterministic and versioned when it affects runtime results.
- Generated textures, meshes, shaders, and caches belong in `DerivedData`.
- Engine-shared content belongs in `Engine`, and framework-shared content belongs in `Framework`.
- A project must be removable without deleting data required by another project.

## Sandbox

`Projects/Sandbox` is the first integration project. It exists to exercise public Engine and Framework APIs as a real consumer. It is not a dumping ground for engine implementation or isolated graphics experiments.

Graphics-only experiments should remain associated with The Forge samples or a dedicated engine test program. Reusable gameplay experiments belong in Framework tests.
