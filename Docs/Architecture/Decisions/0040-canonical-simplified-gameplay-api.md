# ADR-0040: Canonical Simplified Gameplay API
- Status: Proposed
- Date: 2026-12-05
- Owners: GameFramework, SceneFramework, Sandbox
- Supersedes: none

## Context
Game developers authoring gameplay code on `GameFramework` and `SceneFramework` currently encounter repetitive setup boilerplate (manually registering built-in components), split entry points for level loading and camera activation, verbose multi-line borrow guards around `PlayObject`/`PlayComponent` handles, and ad-hoc input polling. These ergonomics gaps increase friction without being required by JetEngine's deterministic handle/epoch architecture.

## Decision
Standardize the user-facing gameplay API around the "Simplified Unreal — Max 1–2 Canonical Ways" principles documented in `Docs/Architecture/USER-API-PRINCIPLES.md`, preserving handle/epoch safety and zero GC/reflection:

1. **Automatic Built-in Component Registration**:
   - Automatically register the 7 built-in `GameFramework` components during session initialization.
   - Keep `RegisterComponent<T>` idempotent so existing explicit registration calls remain safe no-ops, while `PlayGame::OnConfigure` is reserved for custom game components.
2. **Unified Level Control and Value-Type Tracking**:
   - Consolidate level loading, unloading, and switching into `Framework/Source/GameFramework/Public/PlayLevelManager.h`, supporting both `AssetId` and string `slotKey` addressing via `GetLevelManager()` / `Levels()` on `PlayGame`, `PlayObject`, and `PlayComponent`.
   - Provide value-type state tracking helpers in `PlayLevelHelpers.h` so multi-phase streaming workflows require zero heap allocations or manual state machines.
3. **Ergonomic Scoped Borrowing, Fluent Hierarchy Building, Unified Camera & Input**:
   - Add 1-line `With` and `WithComponent` borrow helpers accepting both `void` and `RuntimeResult`-returning lambdas under existing epoch/SafePoint checks.
   - Add fluent `ComponentBuilder` operations (`AddRoot`, `AddChild`, `AddToRoot`) for concise scene hierarchy construction.
   - Unify active camera selection through `PlayWorld::SetActiveCamera`.
   - Provide fixed-capacity declarative input action/axis mapping in `PlayInputBindings.h`.

## Consequences & Verification
- **Benefits**: Concise, predictable gameplay code with one canonical idiom per common task; eliminates registration boilerplate and redundant APIs while keeping deterministic handle/epoch guarantees intact.
- **Trade-offs**: Legacy parallel helpers must be deprecated and migrated to the canonical entry points to prevent API drift.
- **Verification**:
  - `GameFramework`, `SceneFramework`, and `Sandbox` unit/integration tests verify idempotent built-in registration, `PlayLevelManager` (`AssetId` and `slotKey`), `With`/`WithComponent` void and `RuntimeResult` overloads, `ComponentBuilder`, `SetActiveCamera`, and `PlayInputBindings.h`.
  - `Tests/Architecture/verify-architecture.ps1` verifies zero new coordinator coupling or `Public/` boundary violations.
