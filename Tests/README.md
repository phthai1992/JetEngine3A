# Verification

Scope: area navigation. Owner: repository maintainer. Reviewed: 2026-11-07.

Use the maintained validation guide for architecture, fixtures, native and selected-device execution. Native compilation is separate from device observation. CoreMathTests exercise radians/TRS/parent-first/tolerant math on both graphs; do not infer native silicon from cross-compilation or MuMu execution.

Read the [documentation index](../Docs/README.md) for contracts, build and validation commands.

The exact `Engine/Source/Runtime/Core/Public/Math.h` gateway includes only
`Common_3/Utilities/Math/MathTypes.h` and exposes `JetEngine::Math` aliases
`Vec2`, `Vec3`, `Vec4`, `Quaternion`, `Mat3`, `Mat4`, `MatrixTransform` and
`Transform`. Graphics, renderer, resource, command, swapchain, window,
Android-native and application-host types remain forbidden from general public
contracts. This is an alias-only exception, not a directory-wide Forge allowance.

## Module ownership

TestSupport owns test framework, headless hosts and fake graphics evidence; these are never shipping hosts.

## Module contract

The owning [contract source](../Engine/Tests/TestFramework.h) defines the callable surface and lifetime.
Ownership and allowed dependencies come from the authored module catalog; these
sections describe implemented behavior, not blanket feature acceptance.

## Module errors

Failed assertions or missing suites fail acceptance. Unsupported fake capabilities stay Unsupported; a mock is not actual GPU/device evidence.

## Module compatibility

Inventory distinguishes configurations and source/artifact hashes. MuMu is identified as translated ARM64 ELF execution, never physical ARM64 hardware. Authority: [accepted decision](../Docs/Architecture/Decisions/0017-declare-module-and-validation-catalogs.md).
