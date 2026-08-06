# Contract: Foundation Boundary with Public Math Exception

## Allowed direct includes

JetEngine code may directly include The Forge headers only at these boundaries:

1. The exact Core public math gateway may include only the pinned
   `Common_3/Utilities/Math/MathTypes.h`.
2. `Engine/Source/Runtime/ForgeBackend/Private/**` may include graphics and
   platform implementation headers required for backend translation.
3. `Engine/Source/Programs/Launcher/Private/FoundationHost/**` may include
   application-host headers required for entry and lifecycle adaptation.

The math gateway is an exact-file exception, not a Core-directory exception.
Every other Core file, Engine module, Framework module, Project, program, and
test consumes math through the gateway.

## Public contract policy

Public contracts may expose the aliases defined by the Forge Math Public Gateway.
They may not expose:

- raw/non-allowlisted upstream math spellings;
- renderer, render target, command, swapchain, descriptor, resource, or native
  graphics types;
- application host, OS window, Android-native, or foundation lifetime types;
- a new direct Forge include.

## Automated gate behavior

The repository boundary gate must:

- canonicalize scanned and allowed paths;
- detect includes containing `TheForge`, any `Common_3/**` path, or bare
  `MathTypes.h`;
- accept the exact math header only in the exact gateway file;
- retain the existing private directory allowances;
- positively verify the gateway exposes exactly the approved alias mappings;
- reject representative direct-math, raw/non-allowlisted public-consumer,
  graphics, platform, and Android-native fixtures;
- retain exactly-one-production-entry validation.

A separate repeatable governance audit must confirm that Constitution 3.0.0,
ADR-0006, dependency rules, module map, and affected module documentation name
the same exact gateway, approved header, alias allowlist, and continuing
non-math prohibitions. It runs once before gateway implementation and again after
the final documentation change.

## Governance

The complete proposed ADR and Constitution 3.0.0 diff must exist before affected
owners approve either document. Neither proposal is authoritative or mergeable
until that approval is recorded.

ADR-0006 with recorded affected-owner approval and constitution 3.0.0 authorize
this exception. They do not authorize future public or private foundation
adapters. Each additional adapter or public surface requires a separate accepted
ADR and proportional verification.
