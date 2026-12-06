# ADR-0038: Embedded Code Property Graph and Header Documentation Governance
- Status: Accepted
- Date: 2026-12-05
- Owners: Tools, Tests/Architecture, Tests/Documentation
- Supersedes: none

## Context
JetEngine maintains a tiered Markdown documentation hierarchy (Constitution, Contracts, ADRs, Capability Map) for architectural intent and invariants. As the codebase grows, agents and engineers need fast structural queries (include graphs, inheritance implementations, call sites, bounded N-hop context packs, and IDE/clangd compilation databases) without introducing an external graph database server or duplicating architectural prose. In parallel, `Tests/Architecture/verify-architecture.ps1` performs repeated per-file disk scans, sequential hashing, and sequential negative-compile checks that slow down the inner verification loop.

## Decision
1. **Markdown remains the single source of truth for intent**: Progressive-disclosure Markdown under `Docs/` continues to own rules, contracts, and ADRs. No standalone Graph DB daemon is introduced.
2. **Embedded Code Property Graph in `Tools/Agent/je-query.py` (Schema v2)**:
   - Extend the local disposable SQLite index (`DerivedData/AgentIndex/index.sqlite`) with tables `file_includes`, `symbol_edges` (`INHERITS`, `CALLS`, `USES_TYPE`), `doc_links`, and `symbols_fts` (`FTS5`).
   - Add CLI commands `deps`, `impls`, `callers`, `pack` (bounded N-hop context packing with a strict character budget), and `emit-compdb` (generating `compile_commands.json` directly from `Scripts/Build/JetEngineModules.psd1`).
3. **Header-to-Doc Governance Annotations**:
   - Standardize top-of-file annotations of the form `// @je-contract: <path> | @je-adr: <NNNN>` on critical `Public/` headers.
   - Extend `Tests/Documentation/verify-documentation.py` to validate that every `@je-contract` target path and `@je-adr` number resolves to an existing document and matches active governance metadata.
4. **Parallelized Architecture Gates**:
   - Optimize `Tests/Architecture/verify-architecture.ps1` using in-memory `HashSet` lookups for include-DAG validation, multi-threaded SHA-256 hashing, and parallel compilation of `ObjectRuntime` negative fixtures while preserving 100% of existing enforcement strictness.

## Consequences & Verification
- **Benefits**: Sub-second structural queries and token-bounded context packs via `Tools/Agent/je-query.py` and `Tools/Agent/ask-flash.ps1`; verifiable bidirectional traceability between `Public/` headers and contracts/ADRs; faster PR verification without weakening any gate.
- **Trade-offs**: Schema v2 adds index rebuild work on first run after clean, mitigated by incremental mtime/hash updates in `DerivedData/AgentIndex/index.sqlite`.
- **Verification**:
  - `python Tests/Documentation/test_adr_status.py` and `python Tests/Documentation/verify-documentation.py` pass with zero broken links or invalid annotations.
  - `python -m unittest Tests/Tools/test_je_query.py` validates Schema v2 tables and CLI commands.
  - `Tests/Architecture/verify-architecture.ps1` passes with identical gate coverage and lower wall-clock time.
