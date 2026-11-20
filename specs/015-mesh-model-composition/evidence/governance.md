# Feature 015 Governance, Boundaries, & Self-Tests (`T092`, `T104`)

Scope: Architectural boundaries, Forge isolation, gameplay vocabulary, module DAG, compile-contract isolation, generated-output hygiene, and Feature 015 assessor/runner adversarial self-tests.

## 1. Evidence Protocol & Adversarial Self-Tests (`T086`, `T092`)

Executed via [MeshModelEvidence.ps1](../../../Tests/Integration/MeshModelEvidence.ps1), [mesh-model-production-windows.ps1](../../../Tests/Integration/mesh-model-production-windows.ps1), and [mesh-model-production-android.ps1](../../../Tests/Integration/mesh-model-production-android.ps1), both standalone and inside `Saved/Validation/015/us6/t092-win-fixtures`:

| Check / Step | Result | Duration / Scope |
| --- | --- | --- |
| `MeshModelWindowsEvidence` (`mesh-model-production-windows.ps1 -RunSelfTests`) | `Passed` (`exit=0`) | `1012 ms`; covers assessor + Windows runner self-tests (wrong/missing/duplicate section, wrong origin, cross-instance leak, geometry multiplication, stale token, unexplained holds, GPU lag, critical/ordinary log drop & conflict, provenance mismatch, uncertified shutdown, wrong constructor/validation-stage claim, Release probe inconclusive guard) |
| `MeshModelAndroidEvidence` (`mesh-model-production-android.ps1 -RunSelfTests`) | `Passed` (`exit=0`) | `1000 ms`; offline assessor + Android runner self-tests (never touches ADB/device) |
| Ordinary-mode C++ compile negative contracts (`gameplay-invalid-mesh-model-native.cpp`, `gameplay-invalid-mesh-model-provider.cpp`, `gameplay-invalid-mesh-slot-access.cpp`) | `Passed` | MSVC Release `t091-win-rel` (`exit=2` expected fail) and Android Clang `t093-and-ls-debug` (`exit=1` expected fail) |

## 2. Repository Architecture, Governance, & Hygiene (`T092`, `T094`)

All observed in `Saved/Validation/015/us6/t092-win-fixtures`:

| Check Id | Script / Verifier | Result | Observed Output Summary |
| --- | --- | --- | --- |
| `Foundation` | [verify-foundation-boundary.ps1](../../../Tests/Architecture/verify-foundation-boundary.ps1) | `Passed` (`45,497 ms`) | All valid/invalid foundation-boundary fixtures + repository scan passed; no Forge headers leaked outside `ForgeBackend`/`Launcher` |
| `Vocabulary` | `Tests/Architecture/verify-world-vocabulary.ps1` | `Passed` (`6,545 ms`) | `71` files across `4` module roots passed; no UObject/Actor/GC leaks |
| `Governance` | `Tests/Architecture/verify-forge-math-governance.ps1` | `Passed` (`346 ms`) | Constitution `4.0.0`, preserved ADR-0006 math gateway + cooked-byte amendment, and synchronized boundary docs agreed |
| `GeneratedOutput` | [verify-generated-output.ps1](../../../Tests/Architecture/verify-generated-output.ps1) | `Passed` (`54,888 ms`) | `Saved/`, `Intermediate/`, `Binaries/`, `Build/`, `Captures/`, `DerivedData/` ignored; Windows & Android `Sandbox`/`ContentValidation` profiles deterministic & isolated |
| `ModuleDependencies` | [verify-module-dependencies.ps1](../../../Tests/Architecture/verify-module-dependencies.ps1) | `Passed` (`35,966 ms`) | Zero disallowed edges (`GameFramework -> SceneFramework`, `Asset -> Framework`, or host tool Forge usage) |
| `ModuleDocumentation` | `Tests/Documentation/verify-documentation.py` (fixture wrapper) | `Passed` (`988 ms`) | `18` module documentation contracts + negative controls passed |
| `EvidenceProtocol` | Feature 014 & shared evidence self-tests | `Passed` (`3,880 ms`) | Feature 014 `ComponentEvidence` labels/contracts untouched |
| `MeshModelCooker` & `MeshModelCookerAndroid` | [mesh-model-cooker.ps1](../../../Tests/Integration/mesh-model-cooker.ps1) | `Passed` | Windows (`45,040 ms` in `t092-win-fixtures`) & Android (`45,350 ms` in `t092-and-fixtures`): freeze of `Legacy`/`PlayObjects`/`Level-v1..v3`, two-pass codec receipts (`0` constructors), conflicts, caps & atomic failure preservation |

## 3. Post-Doc Closure Re-Verification (`T104`)

Re-executed `-Fresh` after all Phase 9 guide, contract, module README, and `Docs/Validation/resource-budgets.md` edits in `Saved/Validation/015/closure/t104-fixtures` (`Status = Passed`, `204,896 ms`):
- `MeshModelCooker` (`43,981 ms`), `MeshModelWindowsEvidence` (`1,041 ms`), `MeshModelAndroidEvidence` (`1,057 ms`), `ModuleDocumentation` (`890 ms`), `Foundation` (`46,603 ms`), `Vocabulary` (`6,735 ms`), `Governance` (`340 ms`), `GeneratedOutput` (`63,057 ms`), `ModuleDependencies` (`36,253 ms`), `EvidenceProtocol` (`4,349 ms`) — all `Exit=0`.
