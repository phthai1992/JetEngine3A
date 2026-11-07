# Sandbox

Scope: authored project inputs. Owner: repository maintainer. Reviewed: 2026-11-07.

Sandbox owns concrete game/session behavior, class/codec registrations and input interpretation. See the project README and current GameFramework contract for checked Level management. Renderer owns drawing; no private native dependency belongs here.

## Component consumer scope

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
assigns SandboxHealthComponent reused by SandboxPlayer/SandboxDestructible to this
project, through public GameFramework registration and explicit SceneFramework
codecs. No engine type switch recognizes them. The runtime sample below is
implemented; codecs and real production evidence remain later story work.
Legacy profiles/content retain their existing meaning.

## Initial component sample (T023)

SandboxComponents.h/.cpp now provide SandboxHealthComponent and the default
health compositions of SandboxPlayer (100) and SandboxDestructible (250).
Maximum health is an integer 1..10000 validated during Prepare; current begins
at maximum and damage clamps at zero. Explicit registration uses the public
GameFramework registry. These types are available to project code; default
production scenes are unchanged. Tests use checked public borrows on both owners.
Authored codecs, runtime mutation and production probes remain later tasks.
