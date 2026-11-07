# Implementation sequencing

Scope: repository architecture. Owner: repository maintainer. Reviewed: 2026-11-07.

Status: maintained under the [accepted decisions](Decisions/README.md).

This document defines ordering rules. Active work belongs in its scoped feature;
completed work/evidence is routed through [history](../../specs/README.md).

- Each task is independently reviewable and leaves Windows buildable.
- Public/foundation changes also require Android native compilation.
- Add no generic system until at least two implemented consumers require it.
  ADR-0027 supersedes only ADR-0008's L6 component deferral based on the explicit
  user-extension product requirement; component implementation/evidence remain
  Feature 014 work. Other shared extraction still requires two implemented consumers.
- Prefer headless contract tests before graphics/device validation.
- Separate World storage, extraction and GPU changes into distinct contributions.
- Accept cross-module decisions before dependent implementation; synchronize docs
  and proportional tests with the source change.
- Keep generated artifacts disposable and ignored.

Reuse foundation capabilities only through the exact approved boundaries in
[dependency rules](03-dependency-rules.md) and Constitution II. Do not turn this
page into a roadmap or load completed task sets for routine implementation.
