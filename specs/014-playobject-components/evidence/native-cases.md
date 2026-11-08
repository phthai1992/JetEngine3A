# Named component cases

Source declarations below are matched against actual Passed Debug native
logs in the [platform matrix](platform-matrix.md). Host-only authoring
cases are Windows execution, not Android-device acceptance. Each linked
source retains its exact assertions; case names alone are not the oracle.
Android native targets define JETENGINE_ENABLE_RUNTIME_DIAGNOSTICS=0. The three
guarded extraction instrumentation cases below are marked Not built there,
not Passed; ordinary extraction and component cases execute on the device.

## REG: Registration and atomic admission

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components native owned and registered unbound admission cannot publish identity — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L5) | Passed | Passed |
| Components registered admission copies keys and rejects invalid duplicate unregistered inputs before constructors — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L9) | Passed | Passed |
| Components root and aggregate owner admission reject capacity before either constructor — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L20) | Passed | Passed |
| Components per owner root consumes a slot and rejected addition executes no constructor — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L26) | Passed | Passed |
| Components second root admission failure retains the unexposed provisional owner charge until safe reap — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L30) | Passed | Passed |
| Components scene initial graph rejects cycles before owner Prepare — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L41) | Passed | Passed |
| Components ordinary owner Add copies settings without synchronous component hooks or owner restart — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L45) | Passed | Passed |
| Components registration shares type ceiling and rejects wrong family base metadata and conflicting names — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L51) | Passed | Passed |
| Components ordinary Add reserves the shared command allowance before construction — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L59) | Passed | Passed |
| Components and owners reject candidate due boundary overflow before construction — [PlayComponentAdmissionTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAdmissionTests.cpp#L63) | Passed | Passed |

## LOOK: Qualified lookup and startup Ready

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components lookup Pending typed keys creation order root Ending and unchanged insufficient output — [PlayComponentLookupTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp#L8) | Passed | Passed |
| Components initial Start Ready exception requires exact owner or later same owner component and expires borrows — [PlayComponentLookupTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp#L23) | Passed | Passed |
| Components foreign owner ref rejects even if the native component hint and type match — [PlayComponentLookupTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp#L35) | Passed | Passed |
| Components visitor unwinding restores stage and ending issuer cannot regain sibling or owner authority — [PlayComponentLookupTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp#L40) | Passed | Passed |
| Components nested sibling facade retains its receiver as well as the current outer component issuer — [PlayComponentLookupTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLookupTests.cpp#L49) | Passed | Passed |

## ACCESS: Issuer, callback and thread ceilings

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components getters copy exact identity and FindOwner remains Pending during initial component Start — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L14) | Passed | Passed |
| Components Ending issuer cancels saved and reacquired World Level input owner and game manager authority — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L24) | Passed | Passed |
| Components nested owner visitor retains captured peer issuer alongside outer component — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L45) | Passed | Passed |
| Components World and manager derived facades retain a saved peer receiver after its visitor unwinds — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L56) | Passed | Passed |
| Components owner invalidation revokes an otherwise Ready component and forged hints grant no authority — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L70) | Passed | Passed |
| Components copied facades and owner borrows expire and wrong thread checks precede provider access — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L80) | Passed | Passed |
| Components public self removal expires owner and game getters on the same visitor stack — [PlayComponentAccessTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentAccessTests.cpp#L102) | Passed | Passed |

## INIT: Initial composition and hook order

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Component initial hooks precede owner hooks with Ready only in Start and independent update flags — [PlayComponentInitialTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentInitialTests.cpp#L23) | Passed | Passed |
| Component initial Prepare failure pairs Release without Start or Stop — [PlayComponentInitialTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentInitialTests.cpp#L37) | Passed | Passed |
| Component initial forward-parent scene composition prepares starts and closes in graph order — [PlayComponentInitialTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentInitialTests.cpp#L42) | Passed | Passed |

## MUT: Finite cohorts, removal, key reuse and flags

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components dynamic Prepare and Start finish before Frame on a zero delta boundary without owner restart — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L18) | Passed | Passed |
| Components copied census counts roots Prepared Ending Retiring and only tagged shared work — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L35) | Passed | Passed |
| Components created by Prepare Start Frame and Update cannot enter the frozen component cohort — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L54) | Passed | Passed |
| Components runtime rejection runs zero constructors for shared commands count bytes and sequence limits — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L76) | Passed | Passed |
| Components candidate due work keeps its shared command reservation until the permitted boundary — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L90) | Passed | Passed |
| Components ordinary scene additions bind parent first at the next boundary — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L102) | Passed | Passed |
| Components self and peer removal invalidate immediately without cleanup on the visitor stack — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L116) | Passed | Passed |
| Components retain Ending keys until certified reap and stale refs never name the hundred replacements — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L128) | Passed | Passed |
| Components Retiring keys remain reserved while native release is queued and only reaping releases them — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L149) | Passed | Passed |
| Components Stop removal cascades finish every Stop before any Release without changing the first cause — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L163) | Passed | Passed |
| Components Pending removal cancels hooks and uses its existing command reservation — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L174) | Passed | Passed |
| Components removal reserves capacity before Ending and never removes the automatic root — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L185) | Passed | Passed |
| Components scene removal rejects children unchanged and atomically cascades current and Pending descendants — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L200) | Passed | Passed |
| Components Cascade includes unprepared descendants without ending independent peers or owner — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L222) | Passed | Passed |
| Components flags apply next boundary and removed peers are skipped in frozen creation order — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L237) | Passed | Passed |
| Components self removal from Prepare Start or Update preserves once only hook pairing — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L254) | Passed | Passed |
| Components constructor exceptions and rejected native binder restore bytes key and command reservations — [PlayComponentMutationTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentMutationTests.cpp#L266) | Passed | Passed |

## LIFE: Failure containment and candidate boundaries

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components initial Start exception is same owner only while native BeginPlay precedes Start — [PlayComponentLifecycleTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp#L42) | Passed | Passed |
| Components dynamic Prepare and Start failure contain the new member and preserve independent updates — [PlayComponentLifecycleTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp#L57) | Passed | Passed |
| Components scene Update failure ends its pending descendants while an independent branch continues — [PlayComponentLifecycleTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp#L70) | Passed | Passed |
| Components root failure containment closes its owner and every owned component with first cause — [PlayComponentLifecycleTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp#L84) | Passed | Passed |
| Components candidate Start inherits own Level ceiling and intent commits later or cancels on rollback — [PlayComponentLifecycleTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp#L94) | Passed | Passed |
| Components safe Stop error survives retained provider close without replay or premature lease release — [PlayComponentLifecycleTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLifecycleTests.cpp#L113) | Passed | Passed |

## CLOSE: Global close order and certified retry

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components every returned and throwing hook failure pairs only entered successful lifecycle steps — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L17) | Passed | Passed |
| Components complete population Stops precede all Releases with child first root last and owner last — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L33) | Passed | Passed |
| Components unsafe native close retains identities and backing World then retries without hook replay — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L48) | Passed | Passed |
| Components active visitor close retains native members until the outer borrow unwinds — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L63) | Passed | Passed |
| Components root wrapper leaves borrowed Entity alive through owner Release until native safe point — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L76) | Passed | Passed |
| Components normal epoch exhaustion spends prepaid teardown on every component and owner once — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L87) | Passed | Passed |
| Components low root Prepare ceiling rolls back unpublished owner without invented hooks — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L95) | Passed | Passed |
| Components owner removal inside component Prepare or Start skips later owner hooks — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L102) | Passed | Passed |
| Components all owners finish their Stop pass before any owner's component Release — [PlayComponentCloseFailureTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentCloseFailureTests.cpp#L111) | Passed | Passed |

## BOUNDS: Aligned accounting and aggregate ceilings

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Components copied keys reject invalid ASCII and retain output on failure — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L33) | Passed | Passed |
| Components keys remain reserved through Ending and Retiring for the exact owner generation — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L48) | Passed | Passed |
| Components tagged work shares one command allowance and cohort counters never wrap — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L58) | Passed | Passed |
| Components aligned accounting includes all arrays and saturates arithmetic overflow — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L70) | Passed | Passed |
| Components terminal reserve prepays all Level cleanup without overflow or double charge — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L85) | Passed | Passed |
| Components provider metadata and lease reservation reject before invoking a content factory — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L98) | Passed | Passed |
| Components invalid captured and current issuers cannot recover authority through game keys — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L108) | Passed | Passed |
| Components count and terminal ceilings reject configuration before publishing an application — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L124) | Passed | Passed |
| Components factory and arena agree at the exact terminal reserve boundary — [PlayComponentLimitsTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentLimitsTests.cpp#L132) | Passed | Passed |

## DIAG: Copied diagnostics, UTF-8 groups and loss

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Component diagnostics copied query covers every category Ending reaped and wrong thread without sink writes — [PlayComponentDiagnosticTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentDiagnosticTests.cpp#L49) | Passed | Passed |
| Component diagnostics UTF8 chunks are complete bounded correlated and every loss invalidates observation — [PlayComponentDiagnosticTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentDiagnosticTests.cpp#L63) | Passed | Passed |
| Component diagnostic group serial survives World travel and cannot wrap across registry domains — [PlayComponentDiagnosticTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayComponentDiagnosticTests.cpp#L82) | Passed | Passed |
| Component critical sink default forwards to existing Record implementations — [ComponentDiagnosticBridgeTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/ComponentDiagnosticBridgeTests.cpp#L23) | Passed | Passed |
| Component critical bridge retains every required part under Release sampling with unchanged Core capacities — [ComponentDiagnosticBridgeTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/ComponentDiagnosticBridgeTests.cpp#L26) | Passed | Passed |

## SCENE: Scene ownership, current transforms and topology outcomes

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Scene root borrows the owner Entity while ordinary siblings own distinct same-Level Entities — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L25) | Passed | Passed |
| Scene initial Pending forward graph binds parent first and validates before any Prepare — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L41) | Passed | Passed |
| Scene admission rejects foreign-owner behavior and Ending parents before constructors — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L65) | Passed | Passed |
| Scene RejectChildren is atomic and Cascade includes Pending descendants but leaves siblings and owner — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L85) | Passed | Passed |
| Scene public parent copies preserve immutable owner and reject root foreign self and descendant attachment — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L119) | Passed | Passed |
| Scene topology is queued conflicts reject and terminal results evict only on new acceptance — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L140) | Passed | Passed |
| Scene apply-time shear failure retains the original parent and copied Failed outcome — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L158) | Passed | Passed |
| Scene parent close cancels queued attachment and target removal retains an owner-readable outcome until reap — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L169) | Passed | Passed |
| Scene copied transforms are current within the callback and root writes share owner placement — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L188) | Passed | Passed |
| Scene queued KeepWorld uses both poses after request and before apply — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L209) | Passed | Passed |
| Scene owner close cancels topology before Stop and cleanup reads preserve final placement — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L224) | Passed | Passed |
| Scene topology shares command capacity and sequence exhaustion preserves the last outcome — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L242) | Passed | Passed |
| Scene queued reciprocal attachments revalidate the graph at apply without a cycle — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L259) | Passed | Passed |
| Scene removed issuer cannot read transforms or use owner operation inspection — [SceneComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/SceneComponentTests.cpp#L268) | Passed | Passed |

## TRS: Atomic checked reparent numerics

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Checked reparent KeepLocal preserves exact TRS and dirties the moved subtree — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L49) | Passed | Passed |
| Checked reparent KeepWorld uses current placement and preserves descendants through detach — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L60) | Passed | Passed |
| Checked reparent rejects rotated nonuniform shear without changing placement or parent — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L74) | Passed | Passed |
| Checked reparent rcond is strict at 2^-17 and excludes translation and uniform magnitude — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L83) | Passed | Passed |
| Checked reparent reflection sign selects largest scale with X then Y then Z ties — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L99) | Passed | Passed |
| Checked reparent completes each exact-zero axis pattern deterministically and preserves tiny nonzero axes — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L109) | Passed | Passed |
| Checked reparent tests tiny nonzero columns for shear before completing missing axes — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L124) | Passed | Passed |
| Checked reparent missing-axis completion uses the least-aligned coordinate with XYZ ties — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L132) | Passed | Passed |
| Checked reparent canonicalizes half-turn quaternion sign — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L143) | Passed | Passed |
| Checked reparent rejects singular nonfinite overflow and unrepresentable local values atomically — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L149) | Passed | Passed |
| Checked reparent rejects cycles foreign Levels stale and closing participants while legacy pending parenting survives — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L164) | Passed | Passed |
| Checked reparent rejects outstanding settlement and resumes after fenced apply — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L180) | Passed | Passed |
| Checked reparent capture budget exhaustion preserves the complete logical placement — [EntityReparentTests.cpp](../../../Engine/Source/Runtime/World/Tests/EntityReparentTests.cpp#L187) | Passed | Passed |

## MESH: Mesh tuples, visibility and legacy compatibility

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Mesh pair selection is atomic and conveniences require the opposite selection — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L18) | Passed | Passed |
| Mesh local and owner visibility restore content independently of parent visibility and legacy root visual — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L31) | Passed | Passed |
| Mesh components and legacy visuals share the exact aggregate tuple cap including hidden selections — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L45) | Passed | Passed |
| Mesh aggregate admits exactly 64 shared tuples across root and 63 mesh components — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L57) | Passed | Passed |
| Mesh constructor settings apply before author Prepare and wrong thread or removed issuers leave outputs unchanged — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L70) | Passed | Passed |
| Mesh incomplete constructor selection fails before owner Prepare — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L84) | Passed | Passed |
| Four managed mesh parts and one camera extract once and Ending parts cannot be restored by owner visibility — [MeshComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/MeshComponentTests.cpp#L89) | Passed | Passed |

## CAM: Explicit camera and empty view

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Camera lens rejects nonfinite and invalid intervals unchanged and selection validates the current pose — [CameraComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/CameraComponentTests.cpp#L15) | Passed | Passed |
| Camera never takes over implicitly and explicit legacy component replacement and active removal yield an empty view — [CameraComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/CameraComponentTests.cpp#L27) | Passed | Passed |
| Camera public selection rejects Pending candidate cleanup and wrong-thread ceilings preserving the selected view — [CameraComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/CameraComponentTests.cpp#L37) | Passed | Passed |
| Camera invalidated by a singular ancestor clears permanently and surface reload preserves identity — [CameraComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/CameraComponentTests.cpp#L47) | Passed | Passed |
| Camera invalid constructor lens fails before owner Prepare and never publishes a view — [CameraComponentTests.cpp](../../../Framework/Source/GameFramework/Tests/CameraComponentTests.cpp#L56) | Passed | Passed |

## DATA: Pure v3 preflight and equivalent composition

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Level v3 strict keys graph and saved camera targets reject before constructors — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L71) | Passed | Passed |
| Component codecs keep runtime metadata distinct and reject versions dependencies and pool expansion purely — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L79) | Passed | Passed |
| Authored forward graph matches code composition and source camera binds after Start — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L120) | Passed | Passed |
| Lying component constructors reject invalid root foreign wrong type preexisting extra and failure admissions atomically — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L127) | Passed | Passed |
| Declared components and mandatory roots reject aggregate native or count overflow before owner construction — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L132) | Passed | Passed |
| Component preload Loaded holds charged plans with zero constructors and activation consumes retained decode — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L136) | Passed | Passed |
| V3 owner plus component custom data and block depth stay bounded before codec construction — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L144) | Passed | Passed |
| Component config destructors and multiple preparation owners share one charged pool without leaks — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L154) | Passed | Passed |
| V3 aggregate owner and component custom data cannot exceed the shared 512 KiB Level cap — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L161) | Passed | Passed |
| Component preload cancellation releases validated plans without constructing gameplay — [ComponentCompositionTests.cpp](../../../Framework/Source/SceneFramework/Tests/ComponentCompositionTests.cpp#L166) | Passed | Passed |

## AUTHOR: Source schema and guarded explicit migration

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Source schema accepts empty Level and rejects unknown fields before publication — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L6) | Passed | Host-only |
| Level v2 resolves zero through three initial Levels and rejects v1 extensions and duplicate identities — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L16) | Passed | Host-only |
| Level startup INI has exact separate keys and rejects mixed modes without changing output — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L27) | Passed | Host-only |
| Startup INI rejects duplicate unknown missing and nonportable selections — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L32) | Passed | Host-only |
| Sidecars require exact canonical nonzero identity and matching kind — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L42) | Passed | Host-only |
| World schema caps declared slots and four required initial populations — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L49) | Passed | Host-only |
| Host rejects nonfinite values date/time invalid UTF-8 and oversized custom tables — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L62) | Passed | Host-only |
| Packaging roots are data-only top-level literals with comments quoted keys and deliberate path identity — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L68) | Passed | Host-only |
| Project schema 3 roots reject mode conflicts and preserve independent editor selection — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L75) | Passed | Host-only |
| Level local viewpoint rejects cross-Level unknown missing nonfinite and singular placements — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L81) | Passed | Host-only |
| Level v3 normalizes nested scene and camera floats while preserving custom numeric values — [SourceSchemaTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/SourceSchemaTests.cpp#L92) | Passed | Host-only |
| Authoring pairs preserve save and move identity and duplicate with new identity — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L10) | Passed | Host-only |
| Standalone starter moves update Level startup selections without changing sidecar identity — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L26) | Passed | Host-only |
| Level moves update v2 initial references INI and literal package roots preserving identities and reject cycles — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L34) | Passed | Host-only |
| Legacy World moves still update World roots and old startup keys — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L47) | Passed | Host-only |
| Standalone starter rejects old project root metadata before writing any new source — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L55) | Passed | Host-only |
| Migration structural plan preserves shared Common leaf identities and creates distinct entry identities without source writes — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L80) | Passed | Host-only |
| Migration apply rejects missing stale plan input checker codec receipt and existing destinations before authored writes — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L84) | Passed | Host-only |
| Migration interrupted resume completes the guarded plan while rollback preserves concurrent edits and never overwrites committed source — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L90) | Passed | Host-only |
| Migration rejects unsupported cross Level viewpoints and ambiguous mapping before planning outputs — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L94) | Passed | Host-only |
| Migration rejects authored journals resume conflicts altered backups and overlapping active transactions — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L97) | Passed | Host-only |
| Migrated Level moves preserve identity and update manual roots local opening references and new startup selection — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L101) | Passed | Host-only |
| Migration resumes a recorded partial sibling temporary and preserves foreign temporary bytes — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L104) | Passed | Host-only |
| Explicit schema three authoring preserves default schema two and creates declared mesh camera composition — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L122) | Passed | Host-only |
| LevelUpgradeV3 dry run preserves preimages IDs owner data and ordered materialized visual dependencies — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L129) | Passed | Host-only |
| LevelUpgradeV3 rejects cross operation plans receipts journals and tampered after images — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L137) | Passed | Host-only |
| LevelUpgradeV3 resume rollback and preimage conflicts preserve user work — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L143) | Passed | Host-only |
| LevelUpgradeV3 rejects reserved conversion key conflicts before publication — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L149) | Passed | Host-only |
| LevelUpgradeV3 preserves explicit dependency order custom owner data and opening references while deduplicating inferred visuals — [AuthoringOperationsTests.cpp](../../../Framework/Source/Programs/WorldLevelTool/Tests/AuthoringOperationsTests.cpp#L153) | Passed | Host-only |

## PROJECT: Independent health/lifetime consumers and surface scope

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Sandbox health is reused by two owners with public checked borrows and clamped damage — [SandboxComponentTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp#L85) | Passed | Passed |
| Sandbox health maximum validates integer boundaries during Prepare — [SandboxComponentTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp#L89) | Passed | Passed |
| Sandbox component identity and state survive surface reload and owner close expires only that owner — [SandboxComponentTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp#L93) | Passed | Passed |
| Sandbox health events removal and key reuse run one hundred cycles on both default owner classes — [SandboxComponentTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp#L104) | Passed | Passed |
| Sandbox per owner and World component limits include both default health members and roots — [SandboxComponentTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentTests.cpp#L114) | Passed | Passed |
| Validation lifetime reuses public authoring on two owners and updates independently of owner flags — [ContentValidationComponentTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentTests.cpp#L68) | Passed | Passed |
| Validation lifetime rejects nonfinite zero negative and above sixty settings — [ContentValidationComponentTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentTests.cpp#L73) | Passed | Passed |
| Validation components survive a surface gap while World and session replacement expire native identities — [ContentValidationComponentTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentTests.cpp#L78) | Passed | Passed |
| Validation lifetime self removal zero delta key reuse and owner close use both real owner classes — [ContentValidationComponentTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentTests.cpp#L94) | Passed | Passed |
| Sandbox real component codec validates pure bounded configuration and matching metadata — [SandboxComponentCodecTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentCodecTests.cpp#L8) | Passed | Passed |
| ContentValidation real component codec validates pure bounded configuration and matching metadata — [ContentValidationComponentCodecTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentCodecTests.cpp#L8) | Passed | Passed |

## PROBE: Production-shaped scenarios with lagged completion

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Sandbox opt in component probe completes real codecs hundred cycles camera surface and Level cleanup headlessly — [SandboxComponentProbeTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentProbeTests.cpp#L36) | Passed | Passed |
| Sandbox factory rejects conflicting opt in probes before borrowing the catalog — [SandboxComponentProbeTests.cpp](../../../Projects/Sandbox/Source/Sandbox/Tests/SandboxComponentProbeTests.cpp#L69) | Passed | Passed |
| ContentValidation opt in component probe completes real codecs hundred cycles camera surface and Level cleanup headlessly — [ContentValidationComponentProbeTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentProbeTests.cpp#L36) | Passed | Passed |
| ContentValidation factory rejects conflicting opt in probes before borrowing the catalog — [ContentValidationComponentProbeTests.cpp](../../../Projects/ContentValidation/Source/ContentValidation/Tests/ContentValidationComponentProbeTests.cpp#L69) | Passed | Passed |

## GPU: Claim, packet and fence lifetime

| Case / source | Windows | MuMu |
| --- | --- | --- |
| Scoped GPU claims share typed mesh material and texture resources across distinct draw tuples — [LevelResidencyTests.cpp](../../../Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp#L14) | Passed | Passed |
| Exact packet pins preserve shared Level resources through claim close and incomplete submitted fence — [LevelResidencyTests.cpp](../../../Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp#L20) | Passed | Passed |
| One hundred distinct combination visits reuse at most 64 tuples and final trim keeps the exact Common set — [LevelResidencyTests.cpp](../../../Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp#L24) | Passed | Passed |
| Frame reconciliation expires absent claims without closing a live peer scope or pin — [LevelResidencyTests.cpp](../../../Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp#L30) | Passed | Passed |
| Four mesh part instances share Level claims and held packet resources survive the final incomplete fence — [LevelResidencyTests.cpp](../../../Engine/Source/Runtime/RenderCore/Tests/LevelResidencyTests.cpp#L33) | Passed | Passed |
| US3 empty visuals remain logical None without a display or lifecycle restart — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L10) | Passed | Passed |
| US3 qualified synthetic visual loading Ready failure and unavailable states do not alter lifetime — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L19) | Passed | Passed |
| US3 hidden unobserved content and clear visual do not request residency or restart gameplay — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L42) | Passed | Passed |
| US3 selected viewpoint placement and parameters reject invalid changes atomically — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L58) | Passed | Passed |
| US3 finite unit quaternion and composed matrix checks preserve accepted placement — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L75) | Passed | Passed |
| US3 headless selected visuals are unavailable without allocating per-object demands — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L90) | Passed | Passed |
| US3 wrong visual kinds and mismatched observation identity leave accepted values unchanged — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L101) | Passed | Passed |
| US3 visibility restores native content and removal of the selected viewpoint produces an empty view — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L119) | Passed | Passed |
| US3 visual tuple capacity rejects before the gameplay constructor — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L144) | Passed | Passed |
| Mesh visual observations reuse the Level scope and qualify display readiness independently of component Ready — [PlayVisualStatusTests.cpp](../../../Framework/Source/GameFramework/Tests/PlayVisualStatusTests.cpp#L150) | Passed | Passed |
| The extraction pass and CurrentViewpoint run exactly once per frame, only in Extract — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L239) | Passed | Not built: runtime diagnostics disabled |
| Neither the pass nor the viewpoint question runs when no world is playing — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L262) | Passed | Not built: runtime diagnostics disabled |
| The builder's drop count is emitted on the engine diagnostic channel after the pass — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L299) | Passed | Not built: runtime diagnostics disabled |
| 1,000 frames over an unchanged world produce identical contents and order — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L332) | Passed | Passed |
| An invalid viewpoint entity yields a frame that draws nothing, not an undefined view — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L369) | Passed | Passed |
| An entity marked drawable during OnTick appears in that same frame's snapshot — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L398) | Passed | Passed |
| Four part snapshots retain entity placement and content while foreign or absent camera scope produces empty frames — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L420) | Passed | Passed |
| Invalid numeric viewpoints skip extraction and recover on the next valid frame — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L436) | Passed | Passed |
| Frame publication preserves three leases and recovers after release — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L468) | Passed | Passed |
| Packet shutdown waits for leases and owner collection releases residency scope pins — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L482) | Passed | Passed |
| Oversized frame publication rejects atomically with a capacity outcome — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L496) | Passed | Passed |
| Measured publication round trips preserve every packet value within the storage bound — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L504) | Passed | Passed |
| Slow concurrent packet consumer preserves all values and returns every lease — [RenderExtractionTests.cpp](../../../Engine/Source/Runtime/EngineRuntime/Tests/RenderExtractionTests.cpp#L514) | Passed | Passed |
