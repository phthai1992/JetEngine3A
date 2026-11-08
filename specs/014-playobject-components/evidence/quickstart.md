# Executed component quickstart

Scope: T104, 2026-11-08. The [quickstart](../quickstart.md) was executed from
the repository root with fresh ignored output directories and a separate fresh
validation cache. Native build tools may still build incrementally; this is
clean fixture/cache preparation, not a claim of deleting every compiler output.

| Step | Outcome | Original log SHA-256 |
| --- | --- | --- |
| gameplay-fresh | Passed | `76D58BCAF4C08868732A49D8A418248DF486BA2319A2E5E2DDC06E8B5EECBD19` |
| world | Passed | `28677B01A96057F6EA433EF68A226A3F2F4E043D2DFA77DE57A9C283A8295BEE` |
| ordinary-headers | Passed | `B4B69AE118E82E19EED65A3EDD204596009FAC65AA17831695EAA887F576116F` |
| component-cooker | Passed | `F92E82BB91C72F3C624C02B48CFC9D3FFC6D38C5F346C4DDDDE40E40672B12A4` |
| sandbox-checker | Passed | `D3268AB6A488B47D14E3AF4C6D128EF7A33F0E4744452641F44F5894A8AE4503` |
| validation-checker | Passed | `B2ADA3BEF90EC739E8437AF2EE87B63AEEBED9B99367F8AD0CB594C01104FBF0` |
| android-build | Passed | `D27E4FDBF4BFD31705E1D2DD63B4BCB422DD5120F483F4F9EC36F5E8CF2E5C76` |
| android-native | Passed | `200D4BB7390798848588B1A4F7A3CA2D4482D314F0C9A3FD0262FEF8293B8C60` |

Original command arguments, tools, durations and log paths are recorded in
`Saved/Validation/014/completion/quickstart-a1/report.json`, SHA-256
`D8E24464685CAEC1F0CBC7DE5E7BA65E9A15F89F83BF952CFC9E93FE99A06F54`.

The first selection used -Fresh and an independent cache, rebuilding/rechecking
the LevelStreaming Debug composition and dependent-consumer suites. World tests
and ordinary gameplay header contracts ran separately. The component cooker
created isolated source/cooked copies with real codecs and guarded migration
controls; original project sources were not migrated or manually repackaged.

Both project checkers executed against their own fresh Sandbox-cooked and
ContentValidation-cooked directories and reported gameplayConstructors=0.
The guide now names these distinct paths instead of passing one project catalog
to both checkers. Android APK build and complete selected native execution used
explicit MuMu serial/kind/server port. They remain distinct from host checking.

The full Windows Debug/Release/Automation and Android Debug/Release selections
in quickstart step 6 are the original [32-cell matrix](platform-matrix.md); the
Debug production commands are the original [four application observations](production.md).
Their exact fresh attempt directories differ from the guide examples. They were
executed under the same compiled source/content/profile bytes; post-matrix
assessor-only deltas and supplementary checks retain their separate bindings.

No device/OS-window/performance result is inferred from successful compilation.
