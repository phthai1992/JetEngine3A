# Component compatibility review

Scope: T106, same-source Feature 014 delivery. The
[platform matrix](platform-matrix.md), [named cases](native-cases.md) and
[production observations](production.md) retain their actual selection, artifact
and device bindings. This review does not reinterpret earlier feature acceptance.

| Existing surface | Current behavior and verification |
| --- | --- |
| Legacy / PlayObjects / LevelStreaming | Both projects keep independent factories, package roots and all declared configurations. Complete native/fixture matrices retain the inventory's platform exclusions. componentProbe defaults false; ordinary startup never selects the component scenario. |
| One simulation World and identities | EngineRuntime remains the owner; World entities remain slots. ClassInfo stays four fields, ObjectId stays domain-qualified and EntityId stays 12 bytes. Components are L6 native siblings of PlayObject; World:Object stage 3 remains deferred. Static assertions, access tests and module boundaries execute on both native graphs. |
| Native census | Automatic roots intentionally add native objects and requested bytes. Owner-population and technical Entity counts keep their meanings. Actual component census includes roots and retained records; it is not a renamed old owner count. Default aligned accounting and tiny-limit controls cover that accepted cost. |
| Owner transform and parent links | Owner transform still uses its existing Entity. SetParent/ClearParent keep local placement, including their older pending-destroy behavior. Separate TryReparent supplies checked apply-time KeepWorld with atomic singular/shear rejection; no affine storage or upstream helper leakage. |
| Owner visual / viewpoint | Legacy root visual and owner/lens remain supported. Legacy setters affect only that lane; mesh children do not mirror it. Explicit component cameras translate to the unchanged native ViewpointDesc. Mesh/Camera/PlayVisualStatus and render extraction cases verify no duplicate rendering or automatic fallback. |
| Renderer and resources | Services receive extracted technical values, never a component graph or native Level pointer. Legacy visuals and mesh components share tuples, claims, packet pins and real fence retirement. Logical removal does not free an in-use resource or force steady-state WaitIdle. |
| Level semantic v1/v2 | Original meanings and golden vectors remain supported. V3 is a separate semantic version with explicit component codecs/dependencies and saved camera owner/key; it does not reinterpret old bytes. Source schema, envelope, wire/cooker and preflight controls cover all three versions. |
| Cooked format and project selection | JETCOOK2 definitions, JETCOOK1 technical assets, AssetKind, project schema 3, counted catalogs and semantic-qualified ContentKeys remain. ComponentsEntry is an additional root in each project; old defaults and World migration source inputs remain authored and unchanged. |
| Authoring defaults | new-level/create-starter without --schema 3 still produce schema 2. Explicit v3 authoring and migration operate on isolated fixture copies during validation, never production source automatically. |
| Migration isolation | New in-place LevelUpgradeV3 uses schema-2 plans/receipts/journals, preserving Level/owner identities and materializing old visual dependencies. Old schema-1 World-to-Level migration still requires new destination identities. Cross-operation replay, stale preimages and user edits reject; rollback/resume preserve their original rules. |
| Diagnostics | Existing PlayObjectEvidence/LevelStreamingEvidence controls still execute unchanged. Component diagnostics add a separate bounded correlated protocol without enlarging Core buffers. Incomplete/mixed/conflicting parts, serial reuse/exhaustion and explicit loss never become Passed. |
| Release | Release native cases/compile contracts remain in the matrix. Native host probe selection is disabled there; the component production runners correctly report Release Inconclusive instead of treating a launch as observed component acceptance. |

The resource profile's descriptive text now reflects implemented component
admission. Its original ten-row L3 table remains byte-identical and retains the
frozen normative hash `45e91dd3bc7de8a9db3de7a2983c51bed69139286dd13f1fb56d34957e087baa`.
The eleven-row accepted component table also remains identical, hash
`a25829d9ed8e7d905c0d14ce4a50b74ffc5a1d2a2681f2280de2082df3c4ac15`.
The profile checker now verifies both tables independently. Rebuilding and
source/profile binding account for the changed descriptive-file hash; no budget
was raised or original receipt relabeled.

All source/public boundaries remain under accepted ADR-0027 and Constitution
I–VII. No dependency, public Forge capability, GC/reflection mechanism or module
was added. New virtual/source contracts require co-rebuilt Windows/Android
binaries; mixed old/new component binaries are unsupported.

The original T093–T096 Windows smoke remains Failed. The lagged-GPU regression
and superseded matrix attempt retain their failures and hashes in the
[platform record](platform-matrix.md). A fixed close watermark prevents waiting
forever for a continuously advancing newest submission; actual packet/resource
drain and subsequent certified shutdown are still required.

Windows plus the selected MuMu satisfies the explicitly agreed Feature 014
scope. It does not discharge historical physical ARM64, OS TERM/INIT, thermal,
battery, TSan or performance obligations in [the history register](../../README.md).
Root replacement, cross-owner attachment, material sections/slots, model import,
editor tooling, networking and World:Object stage 3 remain separate work.
