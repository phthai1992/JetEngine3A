# EngineRuntime

- Status: planned
- Layer: Engine
- Owns: startup, shutdown, subsystem ordering, project context, and runtime orchestration
- Allowed dependencies: public Engine modules
- Forbidden dependencies: Framework implementations and project modules

EngineRuntime hosts a game-facing client contract. Framework adapts its game lifecycle to that contract.
