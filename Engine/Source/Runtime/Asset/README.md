# Asset

- Status: planned
- Layer: Engine
- Owns: asset identity, registry, loading/caching contracts, import metadata, and cooked-data access
- Allowed dependencies: `Core`, `Platform`
- Forbidden dependencies: gameplay components and renderer policy

The module may use private resource-loading adapters, but consumers interact through JetEngine asset identifiers and handles.
