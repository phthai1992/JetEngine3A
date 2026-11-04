# Concrete project prototype proof — T007/T008/T009

Verified 2026-11-04 before shared World/Framework/Asset foundation changes.
Both project-owned Windows host tools read their authored TOML fixture and emit
separate bounded little-endian scalar population binaries, with distinct magic,
IDs, configuration and population size. These are prototype protocols, not the
shared JETCOOK2 format. Runtime receives decoded values; no TOML/native IO enters
an Engine module.

Each native prototype source owns a fresh wrapper around its actual existing
project game factory (`CreateSandboxGameInstance` or
`CreateContentValidationGameInstance`). It forwards real startup, update,
viewpoint and checked cleanup and adds saved populations through existing public
World entity/transform/deferred-destroy calls. It owns no other World and retains
only identities between callbacks. Test-only headless graphics supply no game
behavior. The common population keeps its configured motion, World identity/time
and the actual game's selected viewpoint while room A/B are loaded, unloaded and
reloaded (five admissions, three selective removal batches). Stale removed entity
handles reject and replacements receive fresh identities. Invalid/truncated bytes
leave output unchanged.

| Independent project | Saved records | Host checks | Windows native | MuMu native |
|---|---:|---:|---:|---:|
| Sandbox | 4 (Common 1, A 2, B 1) | 7/7 | 3/3 | 3/3 |
| ContentValidation | 5 (Common 1, A 2, B 2) | 7/7 | 3/3 | 3/3 |

MuMu instance 12 / Android 15, serial `127.0.0.1:16768`, ADB server 5061 was
explicitly selected under the user's emulator instruction. This is emulator
execution, not physical ARM64 or graphical/GPU-fence acceptance. The complete
Android Native inventory and package/header checks passed at this source.

- [MuMu report](../../Saved/Validation/012-phase2/prototypes-android-final/Android-Debug/report.json).
- [Sandbox Windows execution](../../Saved/Validation/012-phase2/Sandbox-prototype-windows.log).
- [ContentValidation Windows execution](../../Saved/Validation/012-phase2/ContentValidation-prototype-windows.log).
- [Cook/build transcript](../../Saved/Validation/012-phase2/prototype-build.log).

The first device run had successful 3/3 summaries but lacked named case lines;
the evidence collector correctly refused them. Named outputs were added and a
fresh full source-bound run passed. No failed report was overwritten.

## Shared needs demonstrated

Both concrete implementations need bounded immutable records/configuration,
independent population membership, persistent survivors, generation-qualified
reload and deferred selective native release. They independently duplicate
validation/admission bookkeeping. The accepted foundation can now supply native
Level groups, counted Asset catalogs and explicit lifetime/provider/resource
seams. Generic scene schema/codecs/tool extraction still belongs to T031 onward.

These prototypes use existing public technical gameplay APIs and real Legacy game
paths. They do not prove managed PlayLevel hook atomicity, codecs, asynchronous
preparation or GPU reclamation; later tasks retain those separate obligations.
Neither shipping project references a prototype/test target.
