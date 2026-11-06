# US1 startup checkpoint

T021-T040 are implemented and verified. Both registered platform fixture runs passed. This is the startup-only MVP;
manager, full replacement, dynamic admission and production migration are later
increments. No production project configuration/content was migrated.

## Observed native/compiler results

All three selections ran through `Tests/Validation/run-validation.ps1` using
BuildFingerprint `2EF3096E68317C89A604263B2E3E81BFC9B641C12D0A0C48BCD16593C93FED0B`.

| Selection | Aggregate cases | Report SHA-256 |
|---|---:|---|
| Windows Debug / LevelStreaming / Sandbox selection, both real project suites | 727/727 | `5879ECC1B619499FAC675CF1980049051F76C8EEA631D23919B9AA0A81F2DBD3` |
| Android Debug / LevelStreaming / Sandbox / selected MuMu | 662/662 | `1561366796D0B7A1D6657C383BE46072C432B1BE5AB01F779735122C6BC94BBF` |
| Android Debug / LevelStreaming / ContentValidation / selected MuMu | 662/662 | `995B39F13605AD18D8627918E3B7500E4243C216707BAED843C276E62B9E97A7` |

Reports: [Windows](../../../Saved/V013/c03w/Windows-Debug/report.json),
[Android Sandbox](../../../Saved/V013/c03a/Android-Debug/report.json),
[Android ContentValidation](../../../Saved/V013/c03c/Android-Debug/report.json).
Counts include overlapping lower/combined suites, not unique cases or coverage
percentages. Public-header contracts and actual compiler include checks passed on
both graphs; both Android selections inspected the actual production APKs.

MuMu remains `127.0.0.1:16768`, ADB server 5061, ASUS_AI2201_A/native bridge;
these are emulator observations. The new Level-root cases use isolated cooked
fixtures through the actual project factories/codecs. Shipping APK content is
still the old World-root profile until the later explicit migration tasks.

## Changes and behavior

- Strict Level v1/v2 body/source decoding, local finite/invertible viewpoint and
  at most three distinct initial references; v1 extensions reject.
- Separate technical population dependencies and opening references, exact typed
  DEPS union/key validation and generic Asset kind5-to-kind5 validation without
  gameplay parsing. Codec dependencies cannot be covered by opening references.
- Strict Levels/Worlds INI and project schema-3/schema-2 dispatch, independent
  editor validation, portable sidecars, self/cycle rejection and no fallback.
- Deterministic transactional Level-root cooking, schema-2 StartupLevel/LevelRoots
  and actual semantic-version key component; unchanged technical/v1 behavior.
- Standalone Main starter/new-level and identity-preserving v2/reference/root/INI
  moves, with separate old World-mode regression fixtures.
- Named tagged generated boot assignments and unchanged eager factory/CookSource
  independence; isolated metadata fixtures resolve twelve project/profile/platform
  combinations using schema 3.
- Production provider builds a bounded in-memory opening descriptor and prepares
  every required plan before construction. The existing native driver supplies
  persistent slot zero, one BeginPlay, atomic publication and safe worldless
  failure. Existing charged PreparedLevel/registry and downstream staging seats
  are reused; no cooked World wrapper or new native apply owner was introduced.

Native cases cover an empty population with zero native entities and a fault in a
required initial population. Both real games intentionally create their own
nonvisual player during setup: their empty saved-root tests therefore observe
that one project-owned object, zero draws and no fabricated camera. The provider
empty-plan test independently observes zero gameplay constructors.

Four explicit runs of the real project content checkers against the new normal
and empty-root packages passed with `worlds=0` and `gameplayConstructors=0`;
logs are under `Saved/V013/p34-red/*-LevelRoot*-check.log`.

## Test-first and historical attempts

`Saved/V013/p34-red/` preserves the host 8/10 and semantic 8/9 behavior-red
results, and generic-edge 26/27 failure before the corresponding implementations.
Current owning suites pass. The first integrated attempt `p34-us1-debug` failed
because the real-game empty-root test omitted the explicitly authored player;
the test was corrected to match project behavior and the isolated zero-constructor
provider/native cases remain separate. That attempt is not an acceptance receipt.

`Saved/V013/p3-cook-final/report.json` records both project deterministic packages,
independent wire/key/closure checks, schema-3 graph resolution and named generated
boot assignments. Missing/default/editor conflicts, self references and cycles
preserve the previous accepted package. Generated sources/configurations remain
under ignored output roots. Final whole-feature/profile/production acceptance is
still T103-T109.

## Final platform fixture checkpoint

- [Windows-Debug fixtures](../../../Saved/V013/c03f/Windows-Debug/report.json): 16/16 registered checks Passed; report SHA-256 `B28BEC13F1C306080A72A22DB627B6CF88CE94650C2ACF2068AB8BDE598257B8`.
- [Android-Debug fixtures](../../../Saved/V013/c03g/Android-Debug/report.json): 17/17 registered checks Passed; report SHA-256 `8404E3F6C18D4A0490823072597D25A5DA1E7569A00E3B6363D4D46734AE5E81`.

The Android Level-root cooker fixture also builds stored ZIP assessor fixtures,
checks both zero-kind-4 packages and rejects a missing additional root. These are
archive-inspector fixtures, distinct from the actual production APK checks above.
The source/package fixture inventory includes old World-root, eager selection,
ordinary-header, parser/Private/foundation and both project composition regressions.
The complete 30-selection shipping matrix and production GPU/lifecycle workload
remain later final-acceptance tasks, not claims of this startup checkpoint.

## Final Phase 3-4 revalidation

[The final manager checkpoint](us2-manager.md) re-executes direct-root startup,
source/cooker/authoring and old-mode regressions on the final changed source across
all supported configurations on Windows and the selected MuMu, plus both platform
fixture inventories. Its source-bound index supersedes the earlier startup-only
source snapshot for final Phase 3-4 contribution validation; the original receipts
above remain historical evidence of the Phase 3 exit gate.
