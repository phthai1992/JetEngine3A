# Sandbox

Scope: authored project inputs. Owner: repository maintainer. Reviewed: 2026-11-07.

Sandbox owns concrete game/session behavior, class/codec registrations and input interpretation. See the project README and current GameFramework contract for checked Level management. Renderer owns drawing; no private native dependency belongs here.

## Accepted component consumer target (implementation pending)

[ADR-0027](../../../../Docs/Architecture/Decisions/0027-extensible-playobject-components.md)
assigns SandboxHealthComponent reused by SandboxPlayer/SandboxDestructible to this
project, through public GameFramework registration and explicit SceneFramework
codecs. No engine type switch recognizes them. These are planned consumers, not
already implemented proofs. Legacy profiles/content remain; new component fixtures
and real production evidence must be recorded separately.
