# Engine Source Structure

Status: planned; no source implementation.

- `Runtime` contains libraries used by shipped game runtimes.
- `Programs` contains standalone tools that consume Runtime libraries.

Runtime code must never depend on Programs. Every future compiled module will contain `Public`, `Private`, `Tests`, and a module `README.md` as described in the [Module Map](../../Docs/Architecture/02-module-map.md).
