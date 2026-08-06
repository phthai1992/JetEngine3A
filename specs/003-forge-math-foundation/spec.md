# Feature Specification: Forge Math Foundation

**Feature Branch**: `N/A - no before_specify branch hook configured`

**Created**: 2026-08-05

**Status**: Draft

**Input**: User description: "Implement Core Engine Roadmap Sequence 1 and update the rules governing JetEngine's use of The Forge so the engine reuses the pinned foundation's existing math capabilities."

## User Scenarios & Testing *(mandatory)*

### User Story 1 - Approve a controlled Forge math boundary (Priority: P1)

As a JetEngine maintainer, I can review one authoritative decision and a consistent set of governance rules that permit the pinned foundation's math types while continuing to reject its graphics and platform-native types from general engine, framework, and project contracts.

**Why this priority**: The current constitution and dependency rules prohibit every Forge type in public contracts. Implementation cannot begin safely until the requested exception is explicit, narrow, reviewable, and consistent across all authoritative documents.

**Independent Test**: Review the accepted decision, constitution, dependency rules, module ownership documents, and automated boundary policy; confirm that each names the same permitted math surface and the same continuing prohibitions.

**Acceptance Scenarios**:

1. **Given** the current absolute prohibition on public Forge types, **When** the feature's governance changes are reviewed, **Then** one approved exception permits only the agreed math surface through one public gateway.
2. **Given** a public contract attempts to expose a Forge graphics, command, renderer, window, Android-native, or other non-math type, **When** architecture validation runs, **Then** the contract remains rejected.
3. **Given** authoritative documents have different levels of authority, **When** the change is accepted, **Then** the constitution, ADR, dependency rules, module map, and module documentation state compatible rules with no unresolved contradiction.

---

### User Story 2 - Use existing Forge math without duplicate engine types (Priority: P2)

As an engine or framework developer, I can consume vectors, quaternions, matrices, and transforms from one JetEngine math contract while operating on the same underlying values supplied by the pinned foundation, avoiding parallel storage types and routine conversion code.

**Why this priority**: Reusing the established math foundation reduces duplicated code and prevents divergent conventions, but it depends on the governance boundary from User Story 1.

**Independent Test**: Compile a public-contract consumer that obtains every approved math category from the JetEngine gateway, constructs explicitly initialized values, and passes them directly to the pinned foundation's corresponding math operations without copying or conversion.

**Acceptance Scenarios**:

1. **Given** a consumer of a public JetEngine contract, **When** it requests an approved vector, quaternion, matrix, or transform type, **Then** the type is available through the single documented math gateway.
2. **Given** a value obtained through that gateway, **When** it is used by a corresponding foundation math operation, **Then** no adapter object, duplicate storage object, or value conversion is required.
3. **Given** an unsupported Forge type, **When** a consumer attempts to obtain it through the math gateway, **Then** the type is not part of the supported public surface.

---

### User Story 3 - Receive consistent math behavior on both target platforms (Priority: P3)

As a cross-platform engine developer, I can rely on the same documented math conventions and observable results on Windows and Android despite their platform-specific optimized implementations.

**Why this priority**: World transforms and rendering will depend on these conventions in later features; cross-platform differences must be found before those systems are built.

**Independent Test**: Run the defined convention checks on both supported target platforms and compare identity, translation, rotation, composition, inverse, and hierarchy results within the documented tolerance.

**Acceptance Scenarios**:

1. **Given** equivalent explicitly initialized inputs and one shared table of expected scalar results on Windows and Android, **When** the required math operations run, **Then** each platform's scalar output differs from the same expected scalar by no more than the documented floating-point tolerance; a direct platform-to-platform output comparison is not a separate acceptance rule.
2. **Given** translation, rotation, and scale inputs, **When** they are composed, **Then** every consumer observes the documented composition order and angle unit.
3. **Given** SIMD-aligned math values, **When** their size, initialization, or persistence behavior is documented and validated, **Then** consumers are not required to assume a compact memory size or initialized default constructor.

### Edge Cases

- The pinned foundation selects a different optimized math implementation on Windows and Android.
- A foundation update changes type alignment, size, available aliases, or default-construction behavior.
- A consumer includes the foundation math header directly instead of using the approved gateway.
- A consumer includes the approved gateway but exposes a raw or non-allowlisted upstream math spelling instead of a `JetEngine::Math` alias.
- A public header exposes a permitted math type alongside a forbidden graphics or platform-native type.
- A calculation compares floating-point outputs for exact equality rather than using the documented tolerance.
- A default-constructed math value is read before explicit initialization.
- A persistence path attempts to write or read the raw memory of an aligned math value.
- A build configuration can compile the gateway on one platform but not another.
- Existing architecture fixtures encode the old absolute prohibition and would reject the newly approved gateway.

## Requirements *(mandatory)*

### Functional Requirements

- **FR-001**: JetEngine MUST designate the pinned foundation's existing math capability as an explicitly approved Core foundation rather than create a second general-purpose math implementation.
- **FR-002**: An accepted architecture decision MUST use the repository ADR structure and describe the motivation, affected owners, permitted surface, dependency direction and lifetime, considered alternatives, consequences, verification strategy, and migration or removal strategy before dependent implementation is merged; its accepted state MUST record approval from the owners of every affected module or product area.
- **FR-003**: The constitution MUST be amended through its governance process to replace the absolute public-type prohibition with a narrow math exception while preserving the containment guarantee for all non-math Forge capabilities; the reviewed amendment MUST state its motivation, affected principles, compatibility impact, migration plan, and required authoritative-architecture updates, update the Sync Impact Report, version, and Last Amended date, and record affected-owner approval before the new constitution becomes authoritative.
- **FR-004**: Dependency rules, architecture overview, module ownership documentation, and automated architecture checks MUST be synchronized with the accepted decision and amended constitution in the same feature.
- **FR-005**: The approved public math surface MUST be reachable through exactly one documented JetEngine-owned gateway.
- **FR-006**: The approved surface MUST cover two-, three-, and four-component floating-point vectors, quaternions, three- and four-dimensional matrices, matrix-form affine transforms, and decomposed translation/rotation/scale transforms supplied by the pinned foundation.
- **FR-007**: Gateway types MUST be the same underlying types as the corresponding pinned foundation math types and MUST NOT introduce duplicate value storage or require routine conversion for foundation math operations.
- **FR-008**: Direct inclusion of Forge headers outside approved integration boundaries MUST remain prohibited, except for the sole public math gateway and any narrowly documented private foundation adapters authorized by a separate decision.
- **FR-009**: Forge graphics, command, renderer, swapchain, resource, operating-system window, Android-native, and application-host types MUST remain absent from general JetEngine public contracts.
- **FR-010**: Core MUST remain independent of every other JetEngine runtime module, Framework, and Projects after adopting the approved math foundation.
- **FR-011**: Public consumers in Engine, Framework, Projects, and headless tests MUST be able to use the approved math gateway without depending on a graphics device, presentation surface, platform host, or game project.
- **FR-012**: The supported Windows and Android build paths MUST both make the approved public math contract available from authored build configuration without manual changes to generated projects.
- **FR-013**: The feature MUST document one angle unit, one matrix/vector multiplication convention, one transform composition order, and one parent-child composition convention for later engine systems.
- **FR-014**: The documented convention set MUST cover identity, translation, quaternion rotation, transform composition, inverse, and parent-child composition behavior.
- **FR-015**: Cross-platform validation MUST use a documented floating-point tolerance and MUST NOT require exact equality for calculated floating-point results.
- **FR-016**: Consumers MUST explicitly initialize math values before reading them; documentation and examples MUST NOT imply that all default constructors produce identity or zero values.
- **FR-017**: Public contracts and tests MUST NOT assume that a three-component vector occupies exactly three scalar storage units or that math types have platform-independent alignment.
- **FR-018**: Persistent formats MUST represent math values through defined scalar fields and MUST NOT define raw in-memory layout dumps of the approved math types as stable scene, save, or network formats.
- **FR-019**: Architecture validation MUST positively recognize the sole approved math gateway and continue to reject direct foundation includes, raw or non-allowlisted upstream math spellings in public consumers, and forbidden non-math type exposure elsewhere.
- **FR-020**: Existing Windows and Android lifecycle, graphics-boundary, generated-output, and project public-contract validations MUST continue to pass after the rule change.
- **FR-021**: The feature MUST provide concise developer documentation showing how to obtain, initialize, compose, and compare approved math values without exposing unrelated foundation capabilities.
- **FR-022**: Generated solutions, projects, binaries, and intermediates MUST remain disposable outputs and MUST NOT become the source of the new dependency rule or math contract.

### Key Entities

- **Approved math surface**: The finite set of vector, quaternion, matrix, and affine-transform capabilities that JetEngine intentionally reuses from the pinned foundation.
- **Public math gateway**: The single JetEngine-owned contract through which public consumers obtain the approved math surface.
- **Math convention set**: The authoritative angle, multiplication, composition, initialization, comparison, and persistence rules shared by all target platforms.
- **Forbidden foundation surface**: Every Forge capability outside the approved math allowlist, including native graphics, application-host, platform, and resource ownership types.
- **Architecture decision**: The reviewed record that authorizes the exception, documents consequences, and governs future foundation updates.

### Scope Boundaries

- Included: architecture decision, constitution amendment, dependency-rule updates, module-documentation updates, architecture validation changes, one public math gateway, Windows and Android authored build access, public-contract compilation, cross-platform convention validation, and concise developer guidance.
- Excluded: World entity storage, `TransformComponent`, transform hierarchy, scene extraction, RenderCore, Renderer, assets, physics, audio, scripting, editor tooling, a general serialization system, a job system, changes to native graphics ownership, and authorization of additional public Forge subsystems.

### Dependencies

- The repository's pinned The Forge revision must continue to provide the approved math categories on both Windows and Android.
- Project governance requires recorded affected-owner approval, the constitution amendment, and the accepted ADR to authorize this feature before implementation that exposes the math surface can be merged.
- Existing build generators and architecture checks remain the authored sources for platform projects and boundary enforcement.
- Existing GraphicsRHI, ForgeBackend, FoundationHost, runtime lifecycle, and generated-output contracts remain authoritative except for the explicitly superseded absolute math prohibition.

## Success Criteria *(mandatory)*

### Measurable Outcomes

- **SC-001**: One accepted architecture decision with recorded affected-owner approval and 100% of affected authoritative governance and architecture documents describe the same sole math gateway, approved math categories, and continuing non-math prohibitions, with zero unresolved contradictions reported by a repeatable cross-document audit.
- **SC-002**: Public-contract compilation succeeds for every approved math category on both supported target platforms without requiring a graphics device, native window, or project-specific runtime.
- **SC-003**: All six required behavior groups—identity, translation, quaternion rotation, transform composition, inverse, and parent-child composition—pass on Windows and Android by comparing each platform's scalar outputs with the same expected scalar table using the documented tolerance.
- **SC-004**: Architecture validation accepts the one approved math gateway and reports zero forbidden non-math Forge types in public contracts; representative direct-include, graphics-type, and platform-type violations are each rejected.
- **SC-005**: Approved math values interoperate directly with their corresponding foundation operations in 100% of public-contract verification cases, with zero duplicate storage objects or conversion steps.
- **SC-006**: The complete pre-existing Windows validation matrix, including the Android-prerequisite-isolated Windows wrapper, and all Android architecture/build validation applicable without a physical device—including prerequisite fixtures, package-validator self-tests, real Debug/Release builds, generated-output checks, and package-only inspection—pass after the governance and dependency change.
- **SC-007**: A developer following the feature documentation can construct an identity transform, compose translation/rotation/scale, and perform a tolerant comparison in under five minutes, measured from opening the quickstart consumer section until the provided consumer target reports success, without consulting The Forge graphics or platform APIs.
- **SC-008**: Source-control validation reports zero generated project files, binaries, or intermediates introduced as authored inputs by this feature.

## Assumptions

- "Use what The Forge already provides" means JetEngine intentionally accepts a source-level dependency on the pinned foundation for the approved math surface and does not promise an ABI that survives an arbitrary foundation revision change.
- The approved decomposed transform corresponds to the foundation value containing translation, quaternion rotation, and scale; the matrix-form transform remains available for affine operations.
- The public gateway may use JetEngine-facing names for readability, but those names refer to the same underlying foundation types rather than wrappers.
- Windows and Android may select different optimized implementations internally as long as their documented observable behavior agrees within tolerance.
- Cross-platform agreement means both implementations are evaluated against the same expected scalar table with absolute epsilon `1e-5f`; acceptance does not require a second direct comparison between captured Windows and Android outputs.
- The constitution change is a major governance revision from 2.0.0 to 3.0.0 because it incompatibly narrows the existing guarantee that no Forge type may appear in a public contract, while preserving containment for graphics and platform integration.
- Foundation updates that alter the approved math surface must re-run the same public-contract, convention, and architecture validation before acceptance.
- This feature documents persistence safety but does not introduce a scene, save, network, or general serialization format.
