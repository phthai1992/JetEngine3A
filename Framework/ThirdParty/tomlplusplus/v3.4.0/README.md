# toml++ v3.4.0 host-only pin

Upstream: [toml++ v3.4.0](https://github.com/marzer/tomlplusplus/releases/tag/v3.4.0).
Pinned commit: `30172438cee64926dc41fdd9c11fb3ba5b2ba9de`.
License: MIT; retain [LICENSE](LICENSE) and the notices embedded in the header.

The unchanged upstream root [toml.hpp](https://github.com/marzer/tomlplusplus/blob/30172438cee64926dc41fdd9c11fb3ba5b2ba9de/toml.hpp)
single-header distribution is stored at `include/toml++/toml.hpp`. This avoids
vendoring unused build systems/tests or requiring runtime dependency discovery.
No local modifications to upstream header/license bytes are permitted. The two
exact-file `.gitattributes` entries preserve their bytes under Windows autocrlf.

| Input | SHA-256 |
|---|---|
| include/toml++/toml.hpp (485931 bytes) | 6B5172AD4DD6519AEC67B919181FA7A38A2234131E5B2AFA232DFE444819783E |
| LICENSE (1094 bytes) | 529BC3900A9571E49DB285B0DF432397E70B881CC3BF48DE6667AE74FF4B06D8 |

`JetEngineModules.psd1` declares the finite TomlPlusPlus host capability. The
resolver validates the version, commit, paths, hashes and feature configuration.
Pin bytes are checked when an active target claims the capability; an unused
host capability does not require parser files in an Android/native-only graph.
Only explicitly granted Windows HostTool applications under project Tools or
Framework/Source/Programs receive the include root and definitions:

- `TOML_ENABLE_UNRELEASED_FEATURES=0`: TOML 1.0, no unreleased syntax.
- `TOML_EXCEPTIONS=0`: parsing returns checked results.
- `TOML_HEADER_ONLY=1`: no parser runtime library or extra binary ABI.

The grant does not inherit a project's shipping dependencies, propagate through
public roots, permit linking the host application into another target, or reach
Android/Runtime/ordinary gameplay headers. Pure parser smoke covers valid TOML,
duplicate/invalid UTF-8 and newer-syntax rejection. Domain schema validation,
limits, canonical saving and saved-population prototypes remain later tasks.

[ADR-0025](../../../../Docs/Architecture/Decisions/0025-authored-worlds-and-additive-levels.md)
and the [authoring contract](../../../../specs/012-world-level-streaming/contracts/authoring-format.md)
define placement and compatibility. Upgrading requires a reviewed pin/config
change and rerunning host syntax, positive/negative ownership fixtures and both
native graph checks; never silently replace these files from a moving branch.
