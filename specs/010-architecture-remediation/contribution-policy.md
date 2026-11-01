# Atomic contributions and documentation gates

Status: execution policy for Constitution VI, resolving analysis U2. Task IDs are work items, not independently mergeable promises. No source contract may merge before its matching tests and documentation; later audit tasks do not postpone the first contract update.

| Contribution | Source/task scope | Must co-land before merge |
|---|---|---|
| Governance synchronization | Approval metadata, Constitution II, lineage and checker version | Accepted decision/amendment evidence, authority docs and governance tests; no production implementation |
| Catalog migration | T010 resolver/checker compatibility; T011 Windows; T012 Android; T013/T014 enforcement | Consumer inventory, graph/test fixtures, tool contract/README and the applicable part of T017; no raw-manifest readers left behind |
| GPU repair | T019/T020 | Ordering/failure regressions and EngineRuntime/Renderer lifecycle docs; T021 device evidence before sequence closure |
| Numeric API | T024–T028 | NV1/EO1 references, public headers, all callers and relevant T029 documentation |
| Object authority | T032–T036 | Positive/negative consumers, all callback/access migrations and relevant T041 lifetime docs |
| Object identity | T037–T040 | Equality/hash/diagnostic migration, both native compilers and relevant T041 identity docs |
| Input API/producer | T046–T052 in buildable cutovers | Source proof, public/host/session/consumer changes, test inventory and the applicable T056 contract docs |
| Typed content/IO | T060–T064 | Schema/byte-source/worker ownership docs, fixtures, platform staging and approved boundary tests |
| RHI/resource cutovers | T065–T068 | Core generic result mapping, device/binding docs, tests and explicit temporary compatibility scope |
| Asset/session integration | T069–T072 | Lifecycle/EO1/budget contracts, real Runtime scope tests and owning READMEs |
| Final content cutover | T073–T076 | Both real consumers, renderer/backend/World extraction contracts, package checks and removal tests |
| P2 | Each accepted design and its implementation slice | Owning access/thread/retention contract, regressions and performance/device evidence |

T017/T029/T041/T056/T081/T100 are cross-artifact audits and guide completion; they cannot be the first documentation update after an already-merged behavior change. If implementation is split into more PRs, every PR repeats this rule. Dormant future-API fixtures are not acceptance evidence until registered and exercised during their API cutover.
