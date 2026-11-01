# Accepted amendment for read only cooked content adaptation

- Status: Accepted on 2026-10-31; incorporated in authoritative Constitution 4.0.0.
- Date: 2026-10-31.
- Owner and approver: Repository owner / task requester, acting for every affected scope.
- Scope: Constitution principle II, the existing Launcher private FoundationHost boundary, and ADR-0016.
- Version: Constitution 4.0.0. MAJOR follows the existing versioning rule because a lifecycle-only capability guarantee is broadened; the provisional 3.1.0 label did not set the final governance version.

## Motivation

Asset runtime must read packaged cooked bytes on Windows and from Android APK assets without depending on Forge, Android native APIs or Programs. Standard filesystem paths do not provide an APK asset reader. The existing FoundationHost already uses public IFileSystem for host tasks, but principle II restricts its responsibility to application/lifecycle adaptation; content IO is not silently authorized by that existing include.

## Accepted change

The authoritative Constitution now includes this narrowly scoped authorization to principle II after the FoundationHost clause:

> Inside `Engine/Source/Programs/Launcher/Private/FoundationHost/**`, a private cooked-content byte-source adapter MAY use The Forge public `Common_3/Utilities/Interfaces/IFileSystem.h` interface to read read-only, platform-packaged cooked content. It implements an engine-owned Asset public byte-source contract supplied by the composition root. Native file objects, mounts, paths, errors and callbacks remain private. The adapter MUST NOT own asset identity, decode/import/cook policy, residency, gameplay or GPU resource creation. This permission does not authorize another Forge include directory, general public IO APIs, source-content writes or runtime-to-Programs dependencies.

The exact upstream public IFileSystem path must be verified against the selected foundation pin before any later pin migration; the header path was verified in the current checkout at acceptance. No change to the Core math gateway, alias set or other containment rule is proposed.

## Affected owner approvals

| Scope | Approver | Recorded status |
|---|---|---|
| Constitution and architecture policy | Repository owner | Accepted 2026-10-31; explicit chat approval |
| Launcher/FoundationHost and foundation containment | Repository owner for host/integration scope | Accepted 2026-10-31; explicit chat approval |
| Asset runtime public byte source and cancellation | Repository owner for runtime scope | Accepted 2026-10-31; explicit chat approval |
| Windows and Android packaged-content flow | Repository owner for both build scopes | Accepted 2026-10-31; explicit chat approval |
| Project consumers and verification | Repository owner for consumer/test scope | Accepted 2026-10-31; explicit chat approval |

Approval evidence: `Tôi chấp nhận ADR 0012–0018 và đề xuất sửa Constitution II.` The same requester explicitly instructed synchronization according to that approval. This actual amendment is recorded before ADR0016 takes effect. Architecture/documentation synchronization is part of this change; executable fixture and adapter implementation gates remain pending. No repeat approval is required for the accepted scope.

## Compatibility and migration

No existing public native type becomes legal. No runtime or Foundation source is changed by this proposal. Constitution version/history, ADR lineage/index, dependency rules, module map and Foundation/Launcher/Asset contracts are synchronized in the documentation checkpoint. New adapter-specific executable fixtures remain a prerequisite task before adapter implementation; no runtime change is claimed here. The adapter owns only IO requests/bytes and drains/cancels them before host teardown; Asset owns completion acceptance and generation validation.

The stable input remains project-authored source assets; cooked bundles and imported caches remain generated. AssetCooker can use ordinary host filesystem APIs and receives no new foundation capability.

## Verification and removal

Negative fixtures must reject IFileSystem includes in Asset, Framework, Project and general public headers; accept only the exact private host role. Windows and Android must load equivalent cooked test content through their respective packaged byte source and survive cancellation/shutdown. Rollback migrates consumers to a replacement engine-owned source first, removes the adapter/capability, then supersedes the ADR and amendment. No direct native fallback outside the approved boundary is allowed.

## Alternatives

Keeping all bundle bytes permanently in executable memory avoids IO but cannot satisfy scalable content loading. A new Platform/IO adapter boundary would also require governance and is larger than this initial read-only scope. Depending on Forge from Asset violates the existing constitution.

## References

- [Constitution](../constitution.md)
- [ADR-0016](../../../Docs/Architecture/Decisions/0016-versioned-cooked-assets-and-async-residency.md)
- [Remediation plan](../../../specs/010-architecture-remediation/plan.md)
