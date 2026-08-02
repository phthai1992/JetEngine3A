# Engine Programs

Status: planned; no tools are implemented.

Standalone engine tools live here. Programs may depend on Runtime modules; Runtime modules must never depend on Programs.

- `ProjectTool`: create, discover, and validate projects.
- `AssetCooker`: convert source content into runtime data.
- `ShaderCompiler`: coordinate Forge Shading Language compilation.
- `Launcher`: initialize EngineRuntime for a selected project.
