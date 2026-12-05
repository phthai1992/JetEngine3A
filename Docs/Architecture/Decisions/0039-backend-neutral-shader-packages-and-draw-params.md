# ADR-0039: Backend-Neutral Shader Packages and Zero-Alloc Draw Material Parameters
- Status: Proposed
- Date: 2026-12-05
- Owners: Asset, AssetCooker, RenderBackend, RenderCore, FilamentBackend
- Supersedes: none

## Context
`Engine/Source/Runtime/RenderBackend/Public/RenderBackendTypes.h` currently aggregates handle primitives, surface descriptors, resource descriptors, material types, and draw submission payloads in a single large header, inflating compile dependencies across rendering and framework modules. Meanwhile, shader loading across `Asset` and `Engine/Source/Runtime/RenderBackend/Public/IRenderResourceService.h` is coupled to Filament's `.filamat` extension, preventing clean multi-backend shader packaging. Finally, per-draw custom material overrides need a zero-heap-allocation transport path on `RenderDrawItem` to uphold hot-path memory discipline.

## Decision
1. **Modular `RenderBackend` Public Headers**:
   - Split `Engine/Source/Runtime/RenderBackend/Public/RenderBackendTypes.h` into five focused sub-headers: `RenderHandle.h`, `RenderSurfaceTypes.h`, `RenderResourceTypes.h`, `RenderMaterialTypes.h`, and `RenderSubmissionTypes.h`.
   - Keep `Engine/Source/Runtime/RenderBackend/Public/RenderBackendTypes.h` as a thin umbrella header with `<= 5` `#include` directives re-exporting all five sub-headers for source compatibility.
2. **Backend-Neutral Shader Packages (`.jetshd`)**:
   - Remove hardcoded `.filamat` assumptions from `Asset` and `Engine/Source/Runtime/RenderBackend/Public/IRenderResourceService.h`.
   - Introduce `ShaderBackendTag` FourCC identifiers (`'FILA'`, `'SPV1'`, `'DXIL'`, `'NOOP'`), `ShaderPackageDesc`, and `preferredShaderBackend` on `RenderCapabilities`.
   - Define the multi-backend `.jetshd` (`'JSHD'`) container format (in `ShaderPackageContainer.h`) while preserving backward-compatible fallback loading of legacy `.filamat` payloads during transition.
3. **Zero-Allocation Per-Draw Material Parameters**:
   - Introduce a fixed-capacity, zero-heap-allocation `MaterialParameterBlock` for bounded shader parameter overrides.
   - Add a borrowed 16-byte slice (`customParams`, `customParamCount`) on `RenderDrawItem` backed by `RenderCore`'s per-frame linear arena, guaranteeing deterministic frame-scoped lifetime with zero per-frame heap churn.

## Consequences & Verification
- **Benefits**: Smaller compile blast radius for `RenderBackend` consumers; backend-agnostic shader cooking and runtime selection across Filament, Vulkan/SPIR-V, DXIL, and NoOp backends; deterministic, allocation-free per-draw parameter overrides.
- **Trade-offs**: Cook pipeline must support emitting `.jetshd` alongside legacy `.filamat` until all sample assets are migrated; parameter counts per draw are explicitly bounded by fixed capacity.
- **Verification**:
  - `Tests/Architecture/verify-architecture.ps1` confirms zero Filament/Vulkan header leaks and `Public/*.h` include count budgets remain within limits.
  - Unit tests cover `.jetshd` serialization/deserialization, backend tag selection, `.filamat` fallback, and `MaterialParameterBlock` capacity/arena lifetime invariants.
