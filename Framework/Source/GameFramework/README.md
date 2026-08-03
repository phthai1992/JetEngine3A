# GameFramework

- Status: implemented for the entry/lifecycle milestone
- Layer: Framework
- Owns: game instance, World, entity/Actor facade, components, GameMode, Pawn, and Controller contracts
- Allowed dependencies: public Engine contracts
- Forbidden dependencies: The Forge, ForgeBackend, and project-specific gameplay

`World` is project-owned state identified by an engine-independent `WorldId`. It
is created once per runtime session, stays alive across render-surface reloads,
and ends play before the engine releases the final presentation surface.
