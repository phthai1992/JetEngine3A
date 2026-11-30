# Sandbox Scenes & Levels

Authored levels live under `Projects/Sandbox/Content/Levels/*.jetlevel` and worlds under `Projects/Sandbox/Content/Worlds/*.jetworld` with embedded `assetId` fields and `Content/...` asset paths (zero `.meta` sidecars).
Self-contained 3D assets (`.jetmesh`, `.jetmat`, `.jettex`, `.jetmodel`) are imported via `AssetCooker import` and cooked via `AssetCooker cook-content` + `WorldLevelTool cook`.
